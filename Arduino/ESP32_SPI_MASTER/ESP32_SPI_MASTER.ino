#include "src/config.h"
#include "src/protocol.h"
#include "src/master_fsm.h"
#include "src/scheduler.h"
#include "src/simulation.h"
#include "esp32_io.h"
#include "activity_rmt.h"
#include "onboard_gpio.h"

constexpr bool SIMULATED = OBC_MODE == MODE_A || OBC_MODE == MODE_D;
constexpr bool CAPTURE = OBC_MODE == MODE_C || OBC_MODE == MODE_D;
constexpr uint8_t ACTIVE = SIMULATED ? 4 : (OBC_MODE == MODE_B ? 1 : OBC_SLAVES);
constexpr char PROFILE = 'A' + OBC_MODE - 1;
enum Fault : uint8_t { NO_FAULT, ALLOCATION, BUS_INIT, TASK_INIT, STATUS_FAULT,
                       SPACE_TIMEOUT, READ_FAULT, UART_FAULT, VERIFY_FAULT };
static Fault fault;
static bool started, stopped, reported;
static uint32_t waits;
static uint64_t records, payload;
static uint64_t positions[4][4];
static uint8_t checkSlave, checkChannel;
static uint32_t checkIndex;

static void markUartFault() {
#if OBC_ONBOARD_LED
    onboard::fault();
#elif OBC_LEDS
    // UART failure concerns the entire active capture.
    for (uint8_t s = 0; s < ACTIVE; ++s)
        for (uint8_t c = 0; c < CHANNELS_PER_SLAVE; ++c)
            activity::post(s, c, activity::Phase::Failed);
#endif
}

static void fail(Fault reason) {
    if (!fault) {
        fault = reason;
#if OBC_ONBOARD_LED
        onboard::fault();
#else
        if (reason == UART_FAULT) markUartFault();
#endif
    }
    if (!CAPTURE || !started) Serial.printf("OBC FAULT %u\n", fault);
}

static bool readStatus(uint8_t s, uint8_t c, uint32_t &value) {
    if (SIMULATED) return simulatedStatusRequest(s, c, value);
    for (unsigned attempt = 1; attempt <= MAX_ATTEMPTS; ++attempt) {
        if (workerFault.load()) return false;
        uint8_t h[3] = {};
        const bool ok = spiReadStatus(s, c, value, h);
        if (OBC_MODE == MODE_B)
            Serial.printf("STATUS S%u CH%u try=%u reply=%02x %02x %02x %s occupancy=%lu\n",
                          s, c, attempt, h[0], h[1], h[2], ok ? "OK" : "INVALID", (unsigned long)value);
        if (ok) return true;
    }
    return false;
}

static bool reserveSpace(uint32_t n) {
    const uint32_t start = millis();
    bool waiting = false;
    while (!workerFault.load()) {
        if (fifo.reserve(n)) return true;
        if (!CAPTURE || millis() - start >= SPACE_WAIT_MS) {
            fail(SPACE_TIMEOUT);
            return false;
        }
        if (!waiting) ++waits;
        waiting = true;
        vTaskDelay(1);
    }
    fail(UART_FAULT);
    return false;
}

static bool collect(uint8_t s, uint8_t c, uint32_t n, uint32_t &received) {
    received = 0;
    if (!n || n > UINT16_MAX || !reserveSpace(n)) return false;
    // Announce a READ only after capacity has actually been reserved.
    const bool ready = !workerFault.load();
    if (ready) activity::post(s, c, activity::Phase::Read);
    // Never retry an ambiguous destructive transfer.
    const bool ok = ready &&
        (SIMULATED ? simulatedDataRequest(fifo, s, c, n) : spiReadPayload(fifo, s, c, n));
    if (!ok) {
        fifo.cancel();
        fail(workerFault.load() ? UART_FAULT : READ_FAULT);
        return false;
    }
    received = n;
    ++records;
    payload += n;
    if (OBC_MODE == MODE_A) Serial.printf("S%u CH%u received=%u SUCCESS\n", s, c, unsigned(n));
    return true;
}

// Consume the same compact FIFO records in the two text-only modes.
static int checkBytes(const uint8_t *p, uint32_t count) {
    static uint16_t length;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t b = p[i];
        if (!checkIndex) {
            checkSlave = b >> 6;
            checkChannel = (b >> 4) & 3;
        } else if (checkIndex == 1) {
            length = uint16_t(b) << 8;
        } else if (checkIndex == 2) {
            length |= b;
        } else {
            auto &pos = positions[checkSlave][checkChannel];
            const uint8_t expected = testByte(checkSlave, checkChannel, pos);
            if (expected != b) {
                activity::post(checkSlave, checkChannel, activity::Phase::Failed);
                Serial.printf("Mismatch S%u CH%u offset=%llu got=%02x expected=%02x\n",
                              checkSlave, checkChannel, pos, b, expected);
                return -1;
            }
            ++pos;
        }
        if (++checkIndex == 3u + length) checkIndex = 0;
    }
    return int(count);
}

static bool verifyQueued() {
    while (fifo.occupancy())
        if (fifo.pump(checkBytes, millis()) != Pump::Progress) return false;
    return !checkIndex;
}

// Mode B bypasses the scheduler. Observe only the diagnostic requests issued.
static bool diagnosticStatus(uint8_t c, uint32_t &n) {
    activity::post(0, c, activity::Phase::Poll);
    const bool ok = readStatus(0, c, n);
    activity::observed(0, c, ok, ok ? n : 0);
    return ok;
}

static void diagnostic() {
    if (!Serial.available()) { delay(1); return; }
    const int key = Serial.read();
    if (key == 's') {
        for (uint8_t c = 0; c < 4; ++c) {
            uint32_t n;
            if (!diagnosticStatus(c, n)) Serial.println("STATUS retries exhausted");
        }
    } else if (key == 'i') {
        activity::post(0, 2, activity::Phase::Poll);
        const bool rejected = probeWrongAddress();
        if (!rejected) activity::post(0, 2, activity::Phase::Failed);
        Serial.println(rejected ? "Wrong ID ACK_INVALID PASS" : "Wrong ID FAIL");
    } else if (key >= '0' && key <= '3') {
        uint8_t c = key - '0';
        uint32_t n, received, remaining;
        if (!diagnosticStatus(c, n)) { Serial.println("STATUS failed, no READ"); return; }
        if (!n) { Serial.println("Empty, no READ"); return; }
        if (!collect(0, c, n, received)) {
            activity::post(0, c, activity::Phase::Failed);
            return;
        }
        const bool match = verifyQueued();
        const bool status = diagnosticStatus(c, remaining);
        const bool drained = status && (!remaining || (n == UINT16_MAX && remaining == 1));
        Serial.printf("READ=%u pattern=%s post-READ=%s\n", unsigned(received),
                      match ? "PASS" : "FAIL", drained ? "PASS" : "FAIL");
        activity::post(0, c, match && drained ? activity::Phase::Success : activity::Phase::Failed);
        if (!match || !drained) fail(VERIFY_FAULT);
        else if (remaining) activity::observed(0, c, true, remaining);
    }
}

static void showSelections() {
    Serial.printf("Cycle %u\n", unsigned(getCycleNumber()));
    unsigned selected = 0, requested = 0;
    for (auto &row : channels)
        for (auto &ch : row) {
            Serial.printf("S%u CH%u occupancy=%u equal=%u", ch.slaveID, ch.channelID,
                          unsigned(ch.currentOccupancy), ch.unchangedCycles);
            if (ch.readPending) {
                ++selected;
                requested += ch.requestedBytes;
                Serial.printf(" READ=%u %s", unsigned(ch.requestedBytes),
                              ch.requestedBytes < MIN_FLUSH_THRESHOLD ? "RESIDUAL" : "NORMAL");
            }
            Serial.println();
        }
    Serial.printf("Selected=%u requested=%u\n", selected, requested);
}

static void finishSimulationCycle() {
    const bool match = verifyQueued();
    Serial.printf("Successful=%u failed=%u bytes=%u pattern=%s total=%llu heap=%u min_heap=%u peak=%u\n",
                  unsigned(cycleStats.successful), unsigned(cycleStats.failed),
                  unsigned(cycleStats.bytes), match ? "PASS" : "FAIL", payload,
                  unsigned(ESP.getFreeHeap()), unsigned(ESP.getMinFreeHeap()), unsigned(fifo.peak()));
    if (!match || !simulateIncomingData()) fail(VERIFY_FAULT);
#if OBC_ONBOARD_ADDRESS
    if (!fault) onboard::showAddress(getCycleNumber());
#endif
    delay(1000); // Original readable Mode A pacing only.
}

static bool command(const char *expected) {
    static char text[16];
    static unsigned n;
    while (Serial.available()) {
        const int b = Serial.read();
        if (b == '\n') {
            bool match = n == strlen(expected) && !memcmp(text, expected, n);
            n = 0;
            if (match) return true;
        } else if (n < sizeof(text)) text[n++] = char(b);
    }
    return false;
}

static void handshake() {
    static uint32_t last = millis() - 500;
    if (millis() - last >= 500) {
        Serial.printf("OBC READY %c %u\n", PROFILE, ACTIVE);
        last = millis();
    }
    if (command(SIMULATED ? "START D" : "START C")) {
        Serial.printf("OBC BINARY %c %u\n", PROFILE, ACTIVE);
        Serial.flush();
        started = true;
    }
    delay(1);
}

// Text is available only on explicit request after the binary session ends.
static void afterCapture() {
    if (reported || (fifo.occupancy() && !workerFault.load())) { delay(1); return; }
    if (!command("STATS")) { delay(1); return; }
    if (uart_wait_tx_done(UART_NUM_0, pdMS_TO_TICKS(1000)) != ESP_OK || workerFault.load()) {
        fault = UART_FAULT;
        markUartFault();
    }
    reported = true;
    Serial.printf("OBC DONE %c records=%llu payload=%llu heap=%u min_heap=%u peak=%u waits=%u stack=%u fault=%u\n",
                  PROFILE, records, payload, unsigned(ESP.getFreeHeap()), unsigned(ESP.getMinFreeHeap()),
                  unsigned(fifo.peak()), unsigned(waits), unsigned(uxTaskGetStackHighWaterMark(workerHandle)), fault);
}

void setup() {
    Serial.setTxBufferSize(0);
    Serial.begin(UART_BAUD, SERIAL_8N1);
    Serial.setDebugOutput(false);
#if OBC_ONBOARD_LED
    const bool indicator = onboard::start();
#endif
    delay(350);
#if OBC_ONBOARD_LED
    if (!indicator) Serial.println("Onboard LED unavailable");
#endif
    Serial.printf("OBC %c ESP32 cores=%u heap_before=%u\n", PROFILE, ESP.getChipCores(), unsigned(ESP.getFreeHeap()));
    auto *memory = static_cast<uint8_t *>(malloc(FIFO_CAPACITY));
    if (!memory) { fail(ALLOCATION); return; }
    fifo.begin(memory, FIFO_CAPACITY);
    if (SIMULATED) initializeSimulation(OBC_MODE == MODE_D);
    else if (!initializeSPIBus()) { fail(BUS_INIT); return; }
    initializeScheduler(ACTIVE, readStatus, collect);
    initializeMasterFSM();
    if (CAPTURE && xTaskCreatePinnedToCore(hostWorker, "uart", 4096, nullptr, 1,
                                         &workerHandle, 0) != pdPASS) {
        fail(TASK_INIT);
        return;
    }
#if OBC_LEDS
    // Allocate the FIFO and transport first. A display fault must not stop them.
    if (!startDisplay()) Serial.println("LED display unavailable");
#endif
    Serial.printf("fifo=%u heap=%u min_heap=%u\n", unsigned(FIFO_CAPACITY), unsigned(ESP.getFreeHeap()), unsigned(ESP.getMinFreeHeap()));
    if (OBC_MODE == MODE_B) Serial.println("s STATUS all, i wrong ID, 0..3 single READ and verify");
#if OBC_ONBOARD_LED
    onboard::ready();
#endif
}

void loop() {
    if (fault && !started) { delay(100); return; }
    if (OBC_MODE == MODE_B) { diagnostic(); return; }
    if (CAPTURE) {
        if (!started) { handshake(); return; }
        if (workerFault.load()) fail(UART_FAULT);
        if (!stopped && OBC_MODE == MODE_C && command("STOP")) stopped = true;
        if (stopped || fault) { afterCapture(); return; }
    }
#if OBC_ONBOARD_ADDRESS
    onboard::command();
#endif
    runMasterFSM();
    switch (getMasterState()) {
        case MasterState::TRANSFER:
            if (OBC_MODE == MODE_A) showSelections();
            break;
        case MasterState::CYCLE_COMPLETE:
            if (OBC_MODE == MODE_A) finishSimulationCycle();
            if (OBC_MODE == MODE_D && getCycleNumber() >= 4) stopped = true;
            break;
        case MasterState::ERROR:
            if (OBC_MODE == MODE_A) finishSimulationCycle();
            if (!fault) fail(cycleStats.failed ? READ_FAULT : STATUS_FAULT);
            break;
        default:
            break;
    }
}

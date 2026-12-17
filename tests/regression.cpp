// Native regression against the production modules. Only the pins and UART are stand-ins.
#include "master_fsm.h"
#include "protocol.h"
#include "scheduler.h"
#include "simulation.h"
#include "spi_transaction.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <thread>
#include <cstring>
#include <vector>

#ifdef NDEBUG
#error This regression requires assertions
#endif

using Bytes = std::vector<uint8_t>;
static MasterBuffer fifo;
static uint8_t storage[FIFO_CAPACITY];
static Bytes wire;

static int partial(const uint8_t *data, uint32_t n) {
    n = std::min(n, 7u);
    wire.insert(wire.end(), data, data + n);
    return int(n);
}
static void drain() {
    while (fifo.occupancy()) assert(fifo.pump(partial, 0) == Pump::Progress);
    assert(fifo.pump(partial, 0) == Pump::Empty);
}

static void testBuffer() {
    fifo.begin(nullptr, FIFO_CAPACITY);
    assert(!fifo.reserve(1));
    fifo.begin(storage, 13);
    assert(!fifo.reserve(0) && !fifo.reserve(11) && !fifo.reserve(65536));
    assert(fifo.reserve(6) && !fifo.reserve(1));
    assert(!fifo.advance(7) && !fifo.publish(0));
    fifo.cancel();
    assert(fifo.reserve(6));
    for (int i = 0; i < 6; ++i) fifo.nextSpan().data[i] = uint8_t(i);
    assert(fifo.advance(6) && !fifo.publish(1));
    assert(fifo.pump(partial, 0) == Pump::Empty); // still unpublished
    assert(fifo.publish(0x10));
    assert(fifo.reserve(1));
    *fifo.nextSpan().data = 6;
    assert(fifo.advance(1) && fifo.publish(0x20));
    assert(fifo.pump(partial, 1) == Pump::Progress);
    assert(wire.size() == 7 && fifo.occupancy() == 13 && !fifo.reserve(1));
    auto stall = [](const uint8_t *, uint32_t) { return 0; };
    uint32_t now = UINT32_MAX - 10;
    assert(fifo.pump(stall, now) == Pump::Blocked);
    assert(fifo.pump(stall, now + SPACE_WAIT_MS - 1) == Pump::Blocked);
    assert(fifo.pump(stall, now + SPACE_WAIT_MS) == Pump::Fault);
    assert(fifo.pump([](const uint8_t *, uint32_t) { return -1; }, 0) == Pump::Fault);
    assert(fifo.pump([](const uint8_t *, uint32_t n) { return int(n+1); }, 0) == Pump::Fault);
    assert(fifo.occupancy() == 13 && fifo.peak() == 13);
    drain();
    assert(wire == Bytes({0x10,0,6,0,1,2,3,4,5,0x20,0,1,6}));
    fifo.begin(storage, 5);
    wire.clear();
    for (uint8_t i : {8,9}) { // Second header crosses the end of the ring.
        assert(fifo.reserve(1));
        *fifo.nextSpan().data = i;
        assert(fifo.advance(1) && fifo.publish(0x30));
        drain();
    }
    assert(wire == Bytes({0x30,0,1,8,0x30,0,1,9}));
    std::puts("PASS  FIFO capacity, cancellation, partial writes, stall, timer wrap and faults");
}

// Force overlap between a slow consumer and the producer across many wraps.
static Bytes expected;
static size_t sent;
static unsigned calls;
static int writeSome(const uint8_t *data, uint32_t n) {
    if (++calls % 16 == 0) return 0;
    n = std::min(n, calls % 128u + 1);
    assert(sent + n <= expected.size());
    assert(!std::memcmp(data, expected.data() + sent, n));
    sent += n;
    return int(n);
}
static void testConcurrency() {
    fifo.begin(storage, sizeof storage);
    for (uint32_t i = 0; i < 20000; ++i) {
        uint32_t n = i % 97 == 0 ? 65535 : (i * 719) % 1000 + 1;
        expected.push_back((i & 15) << 4);
        expected.push_back(n >> 8);
        expected.push_back(n);
        for (uint32_t j = 0; j < n; ++j) expected.push_back(j ^ i ^ (j >> 8));
    }
    std::thread worker([] {
        while (sent < expected.size()) {
            Pump p = fifo.pump(writeSome, 0);
            assert(p != Pump::Fault);
            if (p != Pump::Progress) std::this_thread::yield();
        }
    });
    size_t off = 0;
    while (off < expected.size()) {
        uint8_t h = expected[off++];
        uint32_t n = (expected[off] << 8) | expected[off+1];
        off += 2;
        while (!fifo.reserve(n)) std::this_thread::yield();
        for (auto left = n; left;) {
            auto span = fifo.nextSpan();
            assert(span.size && span.size <= left);
            std::memcpy(span.data, expected.data() + off, span.size);
            off += span.size;
            left -= span.size;
            assert(fifo.advance(span.size));
        }
        assert(fifo.publish(h));
    }
    worker.join();
    assert(!fifo.occupancy() && sent == expected.size() && fifo.peak() <= FIFO_CAPACITY);
    std::printf("PASS  Two threads, 20000 records, %zu wire bytes\n", sent);
}

// Model the bus at the same interface as the sketch, checking both CS boundaries.
static struct {
    uint8_t slave;
    Bytes command, response;
    unsigned phase = 0;
    uint32_t received = 0;
    bool asserted = false;
} bus;

void beginSlaveTransaction(uint8_t s) {
    assert(!bus.asserted && bus.phase < 2 && bus.slave == s);
    bus.asserted = true;
}
void spiTransferBytes(const uint8_t *tx, uint8_t *rx, uint32_t n) {
    assert(bus.asserted && n);
    if (!bus.phase) {
        assert(tx && !rx && Bytes(tx, tx+n) == bus.command);
        bus.command.clear();
    } else {
        assert(!tx && rx && bus.received + n <= bus.response.size());
        std::copy_n(bus.response.data() + bus.received, n, rx);
        bus.received += n;
    }
}
void endSlaveTransaction(uint8_t s, uint32_t us) {
    assert(bus.asserted && s == bus.slave && bus.command.empty());
    assert(us >= CS_HIGH_US && (bus.phase || us >= RESPONSE_WAIT_US));
    if (bus.phase) assert(bus.received == bus.response.size());
    ++bus.phase;
    bus.asserted = false;
}
static void finished() { assert(bus.phase == 2 && !bus.asserted); }

static void testSPI() {
    uint8_t hdr[3];
    uint32_t used;
    fifo.begin(storage, 65538); // exact fit, nonzero indices force wrap
    assert(!spiReadStatus(4, 0, used, hdr) && !spiReadStatus(0, 4, used, hdr));
    assert(!spiReadPayload(fifo, 0, 0, 1) && fifo.reserve(1));
    assert(!spiReadPayload(fifo, 0, 0, 2) && !bus.phase && !bus.asserted);
    fifo.cancel();
    assert(!encodeStatusResponse(0,0,0,0,65537,hdr));
    assert(!buildDataRequest(0,0,0,hdr) && !buildDataRequest(0,0,65536,hdr));
    for (uint8_t i = 0; i < 16; ++i) {
        const uint8_t s = i / 4, c = i % 4, id = i << 4;
        for (uint32_t n : {0,1,63,127,128,255,256,528,10240,65535,65536}) {
            assert(encodeStatusResponse(s, c, 0, 0, n, hdr));
            const uint32_t count = std::min(n, 65535u);
            const uint8_t hi = count >> 8, lo = uint8_t(count);
            bus = {s, {id}, {id,hi,lo}};
            assert(Bytes(hdr,hdr+3) == bus.response);
            assert(spiReadStatus(s,c,used,hdr) && used == count);
            finished();
            if (!count) continue;
            bus = {s, {uint8_t(id|4),hi,lo}, {id,hi,lo}};
            for (uint32_t j = 0; j < count; ++j) bus.response.push_back(uint8_t(j ^ i));
            assert(fifo.reserve(count) && spiReadPayload(fifo,s,c,count));
            finished();
            wire.clear();
            drain();
            assert(wire == bus.response);
        }
    }
    // Wrong slave/channel, unsupported flags, all negative ACKs, short/long lengths.
    for (uint8_t h : {0x40,0x10,1,4,8,12,0}) {
        if (h) {
            bus = {0, {0}, {h,0,2}};
            assert(!spiReadStatus(0,0,used,hdr) && !used);
            finished();
        }
        for (uint8_t length : {1,2,3}) {
            if (!h && length == 2) continue;
            bus = {0, {4,0,2}, {h,0,length}};
            assert(fifo.reserve(2) && !spiReadPayload(fifo,0,0,2));
            finished();
            assert(!fifo.occupancy());
            fifo.cancel();
        }
    }
    bus = {0, {0x60}, {0x2c,0,0}};
    assert(probeWrongAddress());
    finished();
    std::puts("PASS  SPI phases, 16 addresses, 11 occupancies, ring wrap and malformed replies");
}

static void transition(MasterState expected) {
    runMasterFSM();
    assert(getMasterState() == expected);
}
static void cycle() {
    assert(getMasterState() == MasterState::IDLE);
    transition(MasterState::POLL_STATUS);
    transition(MasterState::EVALUATE);
    transition(MasterState::TRANSFER);
    transition(MasterState::CYCLE_COMPLETE);
    transition(MasterState::IDLE);
}

static uint32_t levels[4], polls;
static Bytes reads;
static bool shortRead;
static bool status(uint8_t s, uint8_t c, uint32_t &n) {
    assert(!s && c == polls % 4 && getMasterState() == MasterState::POLL_STATUS);
    ++polls;
    n = levels[c];
    return true;
}
static bool receive(uint8_t s, uint8_t c, uint32_t n, uint32_t &received) {
    assert(!s && polls == getCycleNumber()*4 && getMasterState() == MasterState::TRANSFER);
    assert(n == levels[c]);
    reads.push_back(c);
    received = n - shortRead;
    return true;
}
static void testScheduler() {
    assert(!initializeScheduler(0,status,receive) && !initializeScheduler(5,status,receive));
    assert(initializeScheduler(1,status,receive));
    initializeMasterFSM();
    for (uint32_t n : {0,63,63,64,64,0,64,64}) {
        levels[1] = n;
        cycle();
        assert(reads.empty());
    }
    levels[0] = 65535;
    levels[2] = 128;
    levels[3] = 528;
    cycle();
    assert(reads == Bytes({0,1,2,3}) && cycleStats.bytes == 66255);
    levels[0] = levels[2] = levels[3] = 0;
    cycle();
    assert(reads.size() == 4 && channels[0][1].unchangedCycles == 1);
    levels[0] = 65536; // invalid wire occupancy, not a saturated STATUS
    transition(MasterState::POLL_STATUS);
    transition(MasterState::ERROR);
    transition(MasterState::ERROR);
    assert(reads.size() == 4);
    initializeMasterFSM();
    assert(initializeScheduler(1,status,receive));
    polls = 0;
    shortRead = true;
    levels[0] = levels[1] = 128;
    transition(MasterState::POLL_STATUS);
    transition(MasterState::EVALUATE);
    transition(MasterState::TRANSFER);
    transition(MasterState::ERROR);
    transition(MasterState::ERROR);
    assert(cycleStats.failed == 1 && !cycleStats.successful && reads.size() == 5);
    std::puts("PASS  FSM, full polling, ordered reads, residual resets and latched errors");
}

static unsigned waits;
static bool simulate(uint8_t s, uint8_t c, uint32_t n, uint32_t &received) {
    while (!fifo.reserve(n)) {
        ++waits;
        assert(fifo.pump(partial, 0) == Pump::Progress);
    }
    received = n;
    return simulatedDataRequest(fifo,s,c,n);
}
static void testSimulation(bool finite) {
    wire.clear();
    waits = 0;
    fifo.begin(storage,FIFO_CAPACITY);
    initializeSimulation(finite);
    initializeMasterFSM();
    assert(initializeScheduler(4,simulatedStatusRequest,simulate));
    cycle();
    if (!finite) {
        assert(cycleStats.successful == 7 && cycleStats.bytes == 4906);
        uint32_t count = 0, bytes = 0;
        for (unsigned i = 1; i <= 100; ++i) {
            if (i > 1) cycle();
            if (i == 2) assert(channels[0][0].totalReceivedBytes == 656);
            count += cycleStats.successful;
            bytes += cycleStats.bytes;
            drain();
            assert(simulateIncomingData());
        }
        // GIGA pc_main.cpp baseline at 181d4f8.
        assert(count == 716 && bytes == 158791 && fifo.peak() == 4927);
        assert(wire.size() == bytes + 3 * count);
        uint32_t position[16] = {};
        for (size_t i = 0; i < wire.size();) {
            unsigned id = wire.at(i++) >> 4;
            unsigned n = (wire.at(i) << 8) | wire.at(i+1);
            i += 2;
            for (unsigned j = 0; j < n; ++j)
                assert(wire.at(i++) == testByte(id / 4, id % 4, position[id]++));
        }
        std::puts("PASS  Mode A vs GIGA totals, 100 cycles, 716 records / 158791 payload bytes");
        return;
    }
    assert(cycleStats.successful == 11 && cycleStats.bytes == 147983 && waits);
    cycle();
    assert(!cycleStats.successful);
    cycle();
    assert(cycleStats.successful == 5 && cycleStats.bytes == 262);
    cycle();
    assert(cycleStats.successful == 1 && cycleStats.bytes == 1);
    assert(channels[2][1].totalReceivedBytes == 65536 && getCycleNumber() == 4);
    drain();
    assert(wire.size() == 148246 + 17*3);
    std::puts("PASS  Modes A and D simulation, backpressure, 17 records / 148246 payload bytes");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    testBuffer();
    testConcurrency();
    testSPI();
    testScheduler();
    testSimulation(false);
    testSimulation(true);
    std::ofstream out(argv[1], std::ios::binary);
    out.write(reinterpret_cast<const char *>(wire.data()), wire.size());
    out.close();
    assert(out);
}

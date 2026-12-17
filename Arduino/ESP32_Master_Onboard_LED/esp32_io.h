#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <driver/uart.h>
#include "src/spi_transaction.h"

#if !defined(CONFIG_IDF_TARGET_ESP32)
#error This pin map is for a classic ESP32.
#endif

constexpr uint8_t SELECT_PIN[] = {25, 26, 27, 32};
static_assert(SCK == 18 && MOSI == 23 && MISO == 19, "Check classic Dev Module variant");

static bool initializeSPIBus() {
    for (uint8_t cs : SELECT_PIN) {
        pinMode(cs, OUTPUT);
        digitalWrite(cs, HIGH);
    }
    return SPI.begin(18, 19, 23, -1);
}

void beginSlaveTransaction(uint8_t slave) {
    SPI.beginTransaction(SPISettings(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0));
    digitalWrite(SELECT_PIN[slave], LOW);
    delayMicroseconds(CS_SETUP_US);
}

void endSlaveTransaction(uint8_t slave, uint32_t highUs) {
    digitalWrite(SELECT_PIN[slave], HIGH);
    SPI.endTransaction();
    delayMicroseconds(highUs);
}

void spiTransferBytes(const uint8_t *tx, uint8_t *rx, uint32_t count) {
    // The ESP32 HAL reads words, and null TX clocks FF. Supply aligned zeros.
    while (count) {
        alignas(4) uint8_t block[64] = {};
        uint32_t size = count < sizeof(block) ? count : sizeof(block);
        if (tx) {
            memcpy(block, tx, size);
            tx += size;
        }
        SPI.transferBytes(block, block, size);
        if (rx) {
            memcpy(rx, block, size);
            rx += size;
        }
        count -= size;
    }
}

static MasterBuffer fifo;
static std::atomic<bool> workerFault{false};
static TaskHandle_t workerHandle;

static int writeUart(const uint8_t *p, uint32_t n) {
    // Arduino HardwareSerial::write returns the requested size unconditionally.
    // UART0 has no software TX ring. Keep the driver's signed accepted count.
    return uart_tx_chars(UART_NUM_0, reinterpret_cast<const char *>(p), n);
}

static void hostWorker(void *) {
    for (;;) {
        const Pump result = fifo.pump(writeUart, millis());
        if (result == Pump::Fault) {
            workerFault.store(true);
            vTaskSuspend(nullptr);
        }
        if (result != Pump::Progress) vTaskDelay(1);
    }
}

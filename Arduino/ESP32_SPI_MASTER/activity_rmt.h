#pragma once
#include "src/activity.h"
#if OBC_LEDS
#include <esp32-hal-rmt.h>
#include "src/ws2812.h"

#if (OBC_MODE == MODE_C || OBC_MODE == MODE_D) && CORE_DEBUG_LEVEL != 0
#error Use Core Debug Level None during binary capture.
#endif

constexpr uint8_t LED_DATA_PIN = 33;
static_assert(LED_DATA_PIN != TX && LED_DATA_PIN != RX && LED_DATA_PIN != SCK &&
              LED_DATA_PIN != MOSI && LED_DATA_PIN != MISO &&
              LED_DATA_PIN != SELECT_PIN[0] && LED_DATA_PIN != SELECT_PIN[1] &&
              LED_DATA_PIN != SELECT_PIN[2] && LED_DATA_PIN != SELECT_PIN[3],
              "LED pin is already in use");

static void displayWorker(void *) {
    // The RMT driver retains this memory until completion. Never write a busy buffer.
    static rmt_data_t symbols[ws2812::symbolsPerFrame];
    uint8_t grb[activity::count * 3];
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        if (rmtTransmitCompleted(LED_DATA_PIN)) {
            activity::render(millis(), grb);
            ws2812::encode(grb, symbols);
            if (!rmtWriteAsync(LED_DATA_PIN, symbols, ws2812::symbolsPerFrame)) {
                // Stop only the optional display. Never log to the UART worker's port.
                vTaskSuspend(nullptr);
            }
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(LED_FRAME_MS));
    }
}

static bool startDisplay() {
    // The entire frame plus end marker fits in seven classic ESP32 RMT blocks.
    static_assert(ws2812::symbolsPerFrame + 1 <= 7 * 64);
    if (!rmtInit(LED_DATA_PIN, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_7, ws2812::tickHz)) return false;
    if (rmtSetEOT(LED_DATA_PIN, 0) &&
        xTaskCreatePinnedToCore(displayWorker, "activity", 3072, nullptr,
                                tskIDLE_PRIORITY, nullptr, 0) == pdPASS) return true;
    rmtDeinit(LED_DATA_PIN);
    return false;
}
#endif

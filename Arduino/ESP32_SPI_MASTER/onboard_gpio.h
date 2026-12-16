#pragma once
#include "src/onboard.h"
#if OBC_ONBOARD_LED
#include <esp_timer.h>

#ifndef OBC_ONBOARD_PIN
#ifdef LED_BUILTIN
#define OBC_ONBOARD_PIN LED_BUILTIN
#else
#error Confirm the carrier LED GPIO and define OBC_ONBOARD_PIN. The generic ESP32 has no LED assignment.
#endif
#endif

namespace onboard {
constexpr int pin = OBC_ONBOARD_PIN;
// Classic ESP32 only. Exclude input-only, nonexistent, SPI flash and project pins.
static_assert((pin >= 0 && pin <= 5) || (pin >= 12 && pin <= 19) ||
              (pin >= 21 && pin <= 23) || (pin >= 25 && pin <= 27) ||
              pin == 32 || pin == 33, "Choose a valid output GPIO outside the flash bus");
static_assert(pin != TX && pin != RX && pin != SCK && pin != MOSI && pin != MISO &&
              pin != SELECT_PIN[0] && pin != SELECT_PIN[1] &&
              pin != SELECT_PIN[2] && pin != SELECT_PIN[3],
              "Onboard LED conflicts with UART or FPGA pins");

static void drive(bool lit) {
    digitalWrite(pin, (lit != bool(OBC_ONBOARD_ACTIVE_LOW)) ? HIGH : LOW);
}

static void tick(void *) {
    static bool previous = true;
    const bool next = sample(millis());
    if (previous != next) {
        drive(next);
        previous = next;
    }
}

static bool start() {
    pinMode(pin, OUTPUT);
    drive(true); // setup in progress
    esp_timer_create_args_t args{};
    args.callback = tick;
    args.dispatch_method = ESP_TIMER_TASK;
    args.name = "obc-led";
    esp_timer_handle_t timer = nullptr;
    if (esp_timer_create(&args, &timer) == ESP_OK) {
        if (esp_timer_start_periodic(timer, 10000) == ESP_OK) return true;
        esp_timer_delete(timer);
    }
    drive(false);
    return false;
}

#if OBC_ONBOARD_ADDRESS
// Only the Mode A text profile can compile these commands.
static int target = -1;
static void command() {
    if (!Serial.available()) return;
    const int key = Serial.read();
    if (key == '-') target = -1;
    else if (key >= '0' && key <= '9') target = key - '0';
    else if (key >= 'A' && key <= 'F') target = key - 'A' + 10;
    else if (key >= 'a' && key <= 'f') target = key - 'a' + 10;
}

static void showAddress(uint32_t cycle) {
    if (target >= 0 && announce(uint8_t(target))) {
        Serial.printf("LED cycle=%u S%d CH%d long=%d short=%d\n", unsigned(cycle),
                      target / 4, target % 4, target / 4 + 1, target % 4 + 1);
        target = -1;
    }
}
#endif
} // namespace onboard
#endif

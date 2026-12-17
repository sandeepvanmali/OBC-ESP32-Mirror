#pragma once
#include <stdint.h>

// ====================================
// 1. OPERATING MODE
// ====================================

#define MODE_A 1
#define MODE_B 2
#define MODE_C 3
#define MODE_D 4

#ifndef OBC_MODE
#define OBC_MODE MODE_A
#endif

#ifndef OBC_SLAVES
#define OBC_SLAVES 1
#endif

#ifndef OBC_MISO_ISOLATED
#define OBC_MISO_ISOLATED 0
#endif

static_assert(OBC_MODE >= MODE_A && OBC_MODE <= MODE_D,
              "Unknown mode");

static_assert(OBC_SLAVES >= 1 && OBC_SLAVES <= 4,
              "Use 1 to 4 slaves");

static_assert(
    OBC_MODE != MODE_C ||
    OBC_SLAVES == 1 ||
    OBC_MISO_ISOLATED == 1,
    "First qualify single-board operation and isolate all MISO outputs"
);

// ====================================
// 2. SYSTEM CONFIGURATION
// ====================================

constexpr uint8_t NUM_SLAVES = 4;
constexpr uint8_t CHANNELS_PER_SLAVE = 4;

constexpr uint32_t CHANNEL_BUFFER_SIZE = 65536;
constexpr uint32_t MIN_FLUSH_THRESHOLD = 128;
constexpr uint8_t STALE_CYCLE_LIMIT = 3;

// ====================================
// 3. SPI AND UART CONFIGURATION
// ====================================

constexpr uint32_t SPI_CLOCK_HZ = 1000000;
constexpr uint32_t RESPONSE_WAIT_US = 50;
constexpr uint32_t CS_SETUP_US = 50; // Qualify both CS guards on hardware.
constexpr uint32_t CS_HIGH_US = 50;

constexpr uint8_t MAX_ATTEMPTS = 3;
constexpr uint32_t UART_BAUD = 115200;

// ====================================
// 4. MASTER FIFO CONFIGURATION
// ====================================

constexpr uint32_t FIFO_CAPACITY = 72u * 1024;

static_assert(FIFO_CAPACITY >= 65535u + 3);

constexpr uint32_t FIFO_WIRE_MS =
    (FIFO_CAPACITY * 10000u + UART_BAUD - 1)
    / UART_BAUD;

constexpr uint32_t SPACE_WAIT_MS =
    FIFO_WIRE_MS * 2 + 1000;

// ====================================
// 5. EXTERNAL RGB LED CONFIGURATION
// ====================================

#ifndef OBC_LEDS
#define OBC_LEDS 0
#endif

#ifndef OBC_LED_DEMO
#define OBC_LED_DEMO 0
#endif

#ifndef OBC_LED_SERPENTINE
#define OBC_LED_SERPENTINE 0
#endif

#ifndef OBC_LED_BRIGHTNESS
#define OBC_LED_BRIGHTNESS 32
#endif

#ifndef OBC_LED_HZ
#define OBC_LED_HZ 50
#endif

#ifndef OBC_LED_EVENT_MS
#define OBC_LED_EVENT_MS 160
#endif

static_assert(OBC_LEDS == 0 || OBC_LEDS == 1);

static_assert(
    OBC_LED_SERPENTINE == 0 ||
    OBC_LED_SERPENTINE == 1
);

static_assert(
    OBC_LED_DEMO == 0 ||
    (OBC_LED_DEMO == 1 &&
     OBC_LEDS &&
     OBC_MODE == MODE_A),
    "Paced LED trace requires Mode A with LEDs enabled"
);

static_assert(
    OBC_LED_BRIGHTNESS >= 0 &&
    OBC_LED_BRIGHTNESS <= 255
);

static_assert(
    OBC_LED_HZ >= 10 &&
    OBC_LED_HZ <= 100
);

constexpr uint32_t LED_FRAME_MS =
    (1000 + OBC_LED_HZ - 1) / OBC_LED_HZ;

static_assert(
    OBC_LED_EVENT_MS >= 4 * LED_FRAME_MS &&
    OBC_LED_EVENT_MS <= 2000,
    "Choose at least four display frames per event, up to 2000 ms"
);

// ====================================
// 6. ONBOARD ESP32 LED CONFIGURATION
// ====================================

#ifndef OBC_ONBOARD_LED
#define OBC_ONBOARD_LED 1
#endif

#ifndef OBC_ONBOARD_PIN
#define OBC_ONBOARD_PIN 2
#endif

#ifndef OBC_ONBOARD_ACTIVE_LOW
#define OBC_ONBOARD_ACTIVE_LOW 0
#endif

#ifndef OBC_ONBOARD_ADDRESS
// Keep address commands out of Mode B diagnostics and C/D binary capture.
#if OBC_MODE == MODE_A && OBC_ONBOARD_LED
#define OBC_ONBOARD_ADDRESS 1
#else
#define OBC_ONBOARD_ADDRESS 0
#endif
#endif

static_assert(
    OBC_ONBOARD_LED == 0 ||
    OBC_ONBOARD_LED == 1
);

static_assert(
    OBC_ONBOARD_ACTIVE_LOW == 0 ||
    OBC_ONBOARD_ACTIVE_LOW == 1
);

static_assert(
    !(OBC_ONBOARD_LED && OBC_LEDS),
    "Choose only one indication device"
);

static_assert(
    OBC_ONBOARD_ADDRESS == 0 ||
    (OBC_ONBOARD_ADDRESS == 1 &&
     OBC_ONBOARD_LED &&
     OBC_MODE == MODE_A),
    "Serial address demonstration requires the onboard LED in Mode A"
);

static_assert(!OBC_LEDS, "Use the ESP32_Master_RGB_LED sketch for the matrix");

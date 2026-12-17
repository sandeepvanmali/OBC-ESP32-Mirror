#pragma once
#include "config.h"

namespace activity {
enum class Phase : uint8_t { Off, Poll, Waiting, Normal, Residual, Read, Success, Failed };
constexpr unsigned count = NUM_SLAVES * CHANNELS_PER_SLAVE;

constexpr uint8_t pixel(uint8_t s, uint8_t c, bool snake = OBC_LED_SERPENTINE) {
    return 4 * s + (snake && (s & 1) ? 3 - c : c);
}

#if OBC_LEDS || OBC_ONBOARD_LED
// The Arduino loop is the only event producer.
void beginCycle();
void post(uint8_t s, uint8_t c, Phase phase);
#if OBC_LEDS
void render(uint32_t now, uint8_t (&grb)[count * 3]);
#endif
#else
inline void beginCycle() {}
inline void post(uint8_t, uint8_t, Phase) {}
#endif

inline void observed(uint8_t s, uint8_t c, bool valid, uint32_t n) {
    if (!valid) post(s, c, Phase::Failed);
    else if (n == 0) post(s, c, Phase::Off);
    else if (n < MIN_FLUSH_THRESHOLD) post(s, c, Phase::Waiting);
#if !OBC_LED_DEMO
    // Clear stale yellow, including in B where there is no evaluation pass.
    // Only the scheduler can announce a normal selection.
    else post(s, c, Phase::Off);
#endif
}
} // namespace activity

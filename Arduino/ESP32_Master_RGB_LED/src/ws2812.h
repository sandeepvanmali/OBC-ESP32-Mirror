#pragma once
#include "activity.h"

// Pure encoder shared by the RMT worker and the desktop pulse tests.
namespace ws2812 {
constexpr uint32_t tickHz = 20000000;
constexpr unsigned symbolsPerFrame = activity::count * 24 + 1;

template<class Symbol>
void encode(const uint8_t (&grb)[activity::count * 3], Symbol (&symbols)[symbolsPerFrame]) {
    unsigned pos = 0;
    for (uint8_t byte : grb) {
        for (uint8_t mask = 0x80; mask; mask >>= 1) {
            const bool one = byte & mask;
            auto &pulse = symbols[pos++];
            pulse.level0 = 1;
            pulse.duration0 = one ? 13 : 6; // 50 ns ticks
            pulse.level1 = 0;
            pulse.duration1 = one ? 12 : 19;
        }
    }
    auto &reset = symbols[pos];
    reset.level0 = reset.level1 = 0;
    reset.duration0 = reset.duration1 = 3000; // 300 us low
}
} // namespace ws2812

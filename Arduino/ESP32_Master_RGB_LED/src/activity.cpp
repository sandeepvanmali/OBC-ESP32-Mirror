#include "activity.h"
#if OBC_LEDS
#include <atomic>

namespace activity {
namespace {
using Word = std::atomic<uint32_t>;
// Single-writer words. Use only aligned loads/stores, no read-modify-write loops.
struct Indicator {
    Phase phase = Phase::Off;
    uint32_t since = 0;
};
Indicator lights[count]; // private to renderer
Word errors{0};          // faults remain visible even if the demo queue fills

#if OBC_LED_DEMO
// SPSC trace. One cycle has at most poll, result, selection, READ and result
// for each channel. Reserve the worst case before accepting a whole new cycle.
constexpr uint32_t capacity = 256;
static_assert(capacity >= 3 * 5 * count);
struct Event { uint8_t id; Phase phase; };
Event trace[capacity];
Word written{0}, consumed{0};
bool recording;
uint32_t lastStep;
bool playing;
#else
// Latest settled state + generation counters for short polls and successes.
// Neither task has to clear or overwrite a word owned by the other task.
constexpr uint32_t pollMask = 0x0000fff0, successMask = 0xffff0000;
Word snapshot[count]{};
uint32_t seen[count]{};
#endif

void colour(Indicator &light, uint32_t now, uint8_t *out) {
    const uint32_t age = now - light.since;
    if ((light.phase == Phase::Success || light.phase == Phase::Poll) && age >= OBC_LED_EVENT_MS)
        light.phase = Phase::Off;
    constexpr uint8_t b = OBC_LED_BRIGHTNESS;
    uint8_t r = 0, g = 0, blue = 0;
    switch (light.phase) {
        case Phase::Poll: blue = b; break;
        case Phase::Waiting: r = g = b; break;
        case Phase::Normal: g = b; break;
        case Phase::Residual: r = (b + 1) / 2; blue = b; break;
        case Phase::Read: g = blue = b; break;
        case Phase::Success:
            if (((age * 4 / OBC_LED_EVENT_MS) & 1u) == 0) g = b;
            break;
        case Phase::Failed: r = b; break;
        case Phase::Off: break;
    }
    out[0] = g;
    out[1] = r;
    out[2] = blue;
}
} // namespace

void beginCycle() {
#if OBC_LED_DEMO
    recording = written.load(std::memory_order_relaxed) - consumed.load(std::memory_order_acquire)
                <= capacity - 5 * count;
#endif
}

void post(uint8_t s, uint8_t c, Phase phase) {
    if (s >= NUM_SLAVES || c >= CHANNELS_PER_SLAVE) return;
    const uint8_t id = s * 4 + c;
    if (phase == Phase::Failed) {
        errors.store(errors.load(std::memory_order_relaxed) | (1u << id), std::memory_order_relaxed);
        return;
    }
#if OBC_LED_DEMO
    if (!recording) return;
    const uint32_t n = written.load(std::memory_order_relaxed);
    if (n - consumed.load(std::memory_order_acquire) == capacity) return;
    trace[n % capacity] = {id, phase};
    written.store(n + 1, std::memory_order_release);
#else
    const uint32_t old = snapshot[id].load(std::memory_order_relaxed);
    uint32_t next = (old & ~15u) | unsigned(phase);
    if (phase == Phase::Poll)
        next = (old & ~pollMask) | ((old + 16) & pollMask);
    if (phase == Phase::Success)
        next = (old & ~15u) + 0x10000u; // Success settles to Off.
    snapshot[id].store(next, std::memory_order_release);
#endif
}

void render(uint32_t now, uint8_t (&grb)[count * 3]) {
#if OBC_LED_DEMO
    const uint32_t n = consumed.load(std::memory_order_relaxed);
    if ((!playing || now - lastStep >= OBC_LED_EVENT_MS) &&
        n != written.load(std::memory_order_acquire)) {
        const auto event = trace[n % capacity];
        consumed.store(n + 1, std::memory_order_release);
        lights[event.id] = {event.phase, now};
        lastStep = now;
        playing = true;
    }
#endif
    const uint32_t failed = errors.load(std::memory_order_relaxed);
    for (uint8_t i = 0; i < count; ++i) {
        auto &light = lights[i];
#if !OBC_LED_DEMO
        const uint32_t word = snapshot[i].load(std::memory_order_acquire);
        const uint32_t changed = word ^ seen[i];
        const uint32_t age = now - light.since;
        Phase p = Phase(word & 15u);
        if (light.phase == Phase::Success && age < OBC_LED_EVENT_MS) {
            p = Phase::Success;
        } else if (changed & successMask) {
            light = {Phase::Success, now};
            p = Phase::Success;
        } else if (p == Phase::Off || p == Phase::Waiting) {
            if (light.phase == Phase::Poll && age < OBC_LED_EVENT_MS)
                p = Phase::Poll;
            else if ((changed & pollMask) && light.phase != Phase::Poll &&
                     (light.phase == Phase::Off || age >= OBC_LED_EVENT_MS))
                p = Phase::Poll;
        }
        seen[i] = word;
        if (p != light.phase) light = {p, now};
#endif
        if (failed & (1u << i)) light.phase = Phase::Failed;
        colour(light, now, grb + 3 * pixel(i / 4, i % 4));
    }
}
} // namespace activity
#endif

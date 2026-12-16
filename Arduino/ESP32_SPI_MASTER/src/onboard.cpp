#include "onboard.h"
#if OBC_ONBOARD_LED
#include <atomic>

namespace {
using Word = std::atomic<uint32_t>;
enum Event : uint8_t { Poll, Normal, Residual, Success, Count };
struct Pattern { uint16_t on, spacing, pulses; };
constexpr Pattern signals[] = {{50, 0, 1}, {150, 0, 1}, {90, 60, 2}, {40, 40, 3}};
constexpr unsigned gap = 90;
static_assert(sizeof signals / sizeof *signals == Count);

// One aligned counter per indication. No allocation or waits in event hooks.
// A burst becomes one visible signal per type, regardless of transfer count.
Word generations[Count]{};
Word initialized{0}, failed{0};
uint8_t published; // producer only, reset on IDLE -> POLL_STATUS
#if OBC_ONBOARD_ADDRESS
uint16_t receipts;
Word request{0}, acknowledged{0};
#endif

void publish(Event event) {
    if (OBC_MODE != MODE_B) {
        const uint8_t bit = 1u << event;
        if (published & bit) return;
        published |= bit;
    }
    auto &counter = generations[event];
    counter.store(counter.load(std::memory_order_relaxed) + 1, std::memory_order_release);
}

// The ESP timer task owns all of the following playback state.
uint32_t seen[Count], since;
uint8_t pending, batch;
Event current = Count;
bool faultVisible, startupGap, running;

#if OBC_ONBOARD_ADDRESS
uint32_t showing;
bool addressLevel(uint32_t elapsed, uint8_t id, bool &done) {
    // Each field is one-based to give ID zero a visible pulse.
    const unsigned slave = id / 4 + 1, channel = id % 4 + 1;
    if (elapsed < 400) return false;
    elapsed -= 400;
    if (elapsed < slave * 440) return elapsed % 440 < 280;
    elapsed -= slave * 440;
    if (elapsed < 400) return false;
    elapsed -= 400;
    if (elapsed < channel * 220) return elapsed % 220 < 90;
    done = elapsed >= channel * 220 + 400;
    return false;
}
#endif
} // namespace

void activity::beginCycle() {
    published = 0;
#if OBC_ONBOARD_ADDRESS
    receipts = 0;
#endif
}

void activity::post(uint8_t s, uint8_t c, Phase phase) {
    if (s >= NUM_SLAVES || c >= CHANNELS_PER_SLAVE) return;
    switch (phase) {
        case Phase::Poll: publish(Poll); break;
        case Phase::Normal: publish(Normal); break;
        case Phase::Residual: publish(Residual); break;
        case Phase::Success:
#if OBC_ONBOARD_ADDRESS
            receipts |= 1u << (s * CHANNELS_PER_SLAVE + c);
#endif
            publish(Success);
            break;
        case Phase::Failed: onboard::fault(); break;
        default: break;
    }
}

namespace onboard {
void ready() { initialized.store(1, std::memory_order_release); }
void fault() { failed.store(1, std::memory_order_release); }

#if OBC_ONBOARD_ADDRESS
bool announce(uint8_t id) {
    if (id >= activity::count || !(receipts & (1u << id)) || failed.load()) return false;
    const uint32_t last = request.load(std::memory_order_relaxed);
    if (last != acknowledged.load(std::memory_order_acquire)) return false;
    // New generation even if the same address is requested twice.
    request.store(((last & ~15u) + 16u) | id, std::memory_order_release);
    return true;
}
#endif

bool sample(uint32_t now) {
    if (failed.load(std::memory_order_acquire)) {
        if (!faultVisible) { faultVisible = true; since = now; }
        return (now - since) % 250 < 125; // latched until reboot
    }
    if (!initialized.load(std::memory_order_acquire)) return true;
    // Ensure the first STATUS flash cannot blend into the solid setup light.
    // Only the display waits. Event counters keep accumulating during this gap.
    if (!running) {
        if (!startupGap) { startupGap = true; since = now; }
        if (now - since < gap) return false;
        running = true;
    }
    for (uint8_t i = 0; i < Count; ++i) {
        const uint32_t n = generations[i].load(std::memory_order_acquire);
        if (seen[i] != n) {
            pending |= 1u << i;
            seen[i] = n;
        }
    }
#if OBC_ONBOARD_ADDRESS
    const uint32_t next = request.load(std::memory_order_acquire);
    if (showing != next) {
        showing = next;
        since = now;
        current = Count;
        batch = 0;
    }
    if (showing != acknowledged.load(std::memory_order_relaxed)) {
        pending = 0; // address overrides ordinary signals, never a failure
        bool done = false;
        const bool on = addressLevel(now - since, showing & 15u, done);
        if (done) acknowledged.store(showing, std::memory_order_release);
        return on;
    }
#endif
    if (current != Count) {
        const auto p = signals[current];
        const unsigned period = p.on + p.spacing;
        const unsigned duration = p.pulses * period - p.spacing;
        const uint32_t elapsed = now - since;
        if (elapsed < duration) return elapsed % period < p.on;
        if (elapsed < duration + gap) return false;
        current = Count;
    }
    // Drain older event types before accepting a new pass, even under heavy polling.
    if (!batch) { batch = pending; pending = 0; }
    for (uint8_t i = 0; i < Count; ++i) {
        if (batch & (1u << i)) {
            batch &= ~(1u << i);
            current = Event(i);
            since = now;
            return true;
        }
    }
    return false; // idle
}
} // namespace onboard
#endif

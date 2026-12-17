// Exercise the production scheduler and LED renderer without Arduino or a strip.
#include "activity.h"
#include "ws2812.h"
#include "master_fsm.h"
#include "scheduler.h"
#include <cassert>
#include <cstdio>

using activity::Phase;
constexpr uint32_t period = OBC_LED_EVENT_MS;
static uint8_t frame[48];
static uint32_t now;
enum Colour { Off, Blue, Red, Purple, Green, Cyan, Yellow };
static void step() { activity::render(now += period, frame); }

static void expect(unsigned id, Colour colour) {
    // Independent physical LED positions, in logical slave/channel order.
    constexpr unsigned snake[] = {0,1,2,3,7,6,5,4,8,9,10,11,15,14,13,12};
    const unsigned p = OBC_LED_SERPENTINE ? snake[id] : id;
    assert(activity::pixel(id/4, id%4) == p);
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned b = OBC_LED_BRIGHTNESS;
        const unsigned level = colour == Purple && i == 1 ? (b + 1) / 2 : b;
        assert(frame[3*p+i] == ((colour & (4u >> i)) ? level : 0));
    }
}

static void testEncoding() {
    struct Pulse { uint16_t level0, duration0, level1, duration1; };
    Pulse symbols[385]{};
    uint8_t grb[48];
    for (unsigned i = 0; i < sizeof grb; ++i) grb[i] = uint8_t(37*i + 1);
    ws2812::encode(grb, symbols);
    static_assert(ws2812::tickHz == 20000000);
    for (unsigned i = 0; i < 384; ++i) {
        const auto &p = symbols[i];
        const bool one = (grb[i/8] >> (7 - i%8)) & 1;
        assert(p.level0 == 1 && p.level1 == 0);
        assert(p.duration0 == (one ? 13 : 6) && p.duration0 + p.duration1 == 25);
    }
    assert(!symbols[384].level0 && !symbols[384].level1);
    assert(symbols[384].duration0 + symbols[384].duration1 == 6000);
}

static void testPollExpiry() {
    // A 128-byte STATUS clears a previous residual. Only evaluation can select it.
    activity::beginCycle();
    activity::observed(0, 2, true, 64);
    step(); expect(2, Yellow);
    activity::post(0, 2, Phase::Poll);
    activity::observed(0, 2, true, 128);
    step(); expect(2, Blue);
    step(); expect(2, Off);
}

static bool status(uint8_t s, uint8_t c, uint32_t &n) {
    assert(s == 0);
    n = c == 1 ? 127 : (c == 0 && getCycleNumber() == 1 ? 128 : 0);
    return true;
}
static bool readData(uint8_t s, uint8_t c, uint32_t n, uint32_t &received) {
    activity::post(s, c, Phase::Read); // sketch hook after space is reserved
    received = n;
    return true;
}

static void testScheduler() {
    assert(initializeScheduler(1, status, readData));
    initializeMasterFSM();
    for (unsigned cycle = 1; cycle <= 3; ++cycle) {
        for (int i = 0; i < 5; ++i) runMasterFSM();
        assert(getMasterState() == MasterState::IDLE && getCycleNumber() == cycle);
        assert(cycleStats.bytes == (cycle == 1 ? 128u : cycle == 2 ? 0u : 127u));
#if OBC_LED_DEMO
        for (unsigned c = 0; c < 4; ++c) {
            step(); expect(c, Blue);
            if (!c && cycle == 1) continue; // 128 is selected during evaluation
            step(); expect(c, c == 1 ? Yellow : Off);
        }
        if (cycle != 2) {
            const unsigned c = cycle == 1 ? 0 : 1;
            step(); expect(c, c == 0 ? Green : Purple);
            step(); expect(c, Cyan);
            step(); expect(c, Green);
        }
#else
        step(); // rapid events coalesce, completed results win
        if (cycle != 2) expect(cycle == 1 ? 0 : 1, Green);
#endif
        step();
        expect(0, Off);
        expect(1, cycle == 3 ? Off : Yellow);
        for (unsigned i = 2; i < 16; ++i) expect(i, Off);
    }
}

static void testPixels() {
    activity::beginCycle();
    activity::post(4, 0, Phase::Read);
    activity::post(0, 4, Phase::Read);
    for (unsigned i = 0; i < 16; ++i) {
        activity::post(i/4, i%4, Phase::Read);
        step();
        for (unsigned j = 0; j < 16; ++j) expect(j, i == j ? Cyan : Off);
        activity::post(i/4, i%4, Phase::Off);
        step();
    }
    const Phase phases[] = {Phase::Poll, Phase::Waiting, Phase::Normal, Phase::Residual};
    const Colour colours[] = {Blue, Yellow, Green, Purple};
    for (int i = 0; i < 4; ++i) {
        activity::post(0, 0, phases[i]);
        step(); expect(0, colours[i]);
    }

    // Place the second pulse across the uint32_t millisecond rollover.
    now = UINT32_MAX - period / 2;
    activity::post(0, 0, Phase::Success);
    const uint32_t q1 = (period+3)/4, q2 = (period+1)/2, q3 = (3*period+3)/4;
    for (uint32_t t = 0; t <= period; ++t) {
        activity::render(now+t, frame);
        expect(0, t < q1 || (t >= q2 && t < q3) ? Green : Off);
    }
    now += period;
}

#if OBC_LED_DEMO
static void testSaturation() {
    // Three worst-case cycles fit. The fourth is skipped in full, except for faults.
    for (unsigned cycle = 0; cycle < 3; ++cycle) {
        activity::beginCycle();
        for (unsigned i = 0; i < 80; ++i)
            activity::post(0, 0, i%2 ? Phase::Read : Phase::Waiting);
    }
    activity::beginCycle();
    activity::post(0, 0, Phase::Normal);
    activity::observed(0, 3, false, 0);
    for (unsigned i = 0; i < 240; ++i) {
        step(); expect(0, i%2 ? Cyan : Yellow); expect(3, Red);
    }
    step(); expect(0, Cyan);
    activity::beginCycle();
    activity::post(0, 0, Phase::Off);
    step(); expect(0, Off);
}
#endif

static void testFault() {
    auto fail = [](uint8_t, uint8_t, uint32_t, uint32_t &) { return false; };
    assert(initializeScheduler(1, status, fail));
    initializeMasterFSM();
    for (int i = 0; i < 4; ++i) runMasterFSM();
    assert(getMasterState() == MasterState::ERROR && cycleStats.failed == 1);
    activity::post(0, 0, Phase::Success);
    for (int i = 0; i < 12; ++i) { step(); expect(0, Red); }
}

int main() {
    testEncoding();
    testScheduler();
    testPollExpiry();
    testPixels();
#if OBC_LED_DEMO
    testSaturation();
#endif
    testFault();
    std::printf("PASS  LED demo=%d serpentine=%d brightness=%d event=%d ms\n",
                OBC_LED_DEMO, OBC_LED_SERPENTINE, OBC_LED_BRIGHTNESS, OBC_LED_EVENT_MS);
}

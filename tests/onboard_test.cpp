// Feed the real master transitions, then sample the timer output at 10 ms.
#include "master_fsm.h"
#include "scheduler.h"
#include "onboard.h"
#include <cassert>
#include <cstdio>

static uint32_t now = UINT32_MAX - 45; // wrap in the startup gap
static bool all, broken;
static bool status(uint8_t s, uint8_t c, uint32_t &n) {
    const int id = 4 * s + c;
    n = all || id == 7 ? 128 : (id == 1 ? 64 : 0);
    return true;
}
static bool readChannel(uint8_t, uint8_t, uint32_t n, uint32_t &received) {
    received = broken ? n - 1 : n;
    return true;
}
static void cycle() {
    assert(getMasterState() == MasterState::IDLE);
    for (int i = 0; i < 5; ++i) runMasterFSM();
    assert(getMasterState() == MasterState::IDLE);
}
static void expect(bool lit, unsigned duration) {
    for (unsigned t = 0; t < duration; t += 10, now += 10)
        assert(onboard::sample(now) == lit);
}
static void signals(bool residual) {
    expect(true, 50); expect(false, 90);
    expect(true, 150); expect(false, 90);
    if (residual) {
        expect(true, 90); expect(false, 60);
        expect(true, 90); expect(false, 90);
    }
    for (int i = 0; i < 3; ++i) {
        expect(true, 40); expect(false, i == 2 ? 90 : 40);
    }
    expect(false, 100);
}
int main() {
    assert(initializeScheduler(4, status, readChannel));
    initializeMasterFSM();
    assert(onboard::sample(now - 100));
    onboard::ready();
    cycle();
    assert(cycleStats.bytes == 128);
    expect(false, 90);
    signals(false);
    cycle();
    assert(cycleStats.bytes == 128);
    signals(false);
    cycle();
    assert(cycleStats.bytes == 192);
    signals(true);

#if OBC_ONBOARD_ADDRESS
    assert(!onboard::announce(16) && !onboard::announce(0));
    all = true;
    for (unsigned id = 0; id < 16; ++id) {
        cycle();
        assert(cycleStats.successful == 16 && onboard::announce(id));
        assert(!onboard::announce(id)); // one address at a time
        expect(false, 400);
        for (unsigned i = 0; i <= id / 4; ++i) {
            expect(true, 280); expect(false, 160);
        }
        expect(false, 400);
        for (unsigned i = 0; i <= id % 4; ++i) {
            expect(true, 90); expect(false, 130);
        }
        expect(false, 410);
    }
    assert(onboard::announce(15)); // repeat, interrupted by a fault
    expect(false, 400);
    expect(true, 10);
#endif
    broken = true;
    for (int i = 0; i < 4; ++i) runMasterFSM();
    assert(cycleStats.failed == 1 && getMasterState() == MasterState::ERROR);
    for (unsigned i = 0; i < 2000; i += 10)
        assert(onboard::sample(now + i) == (i % 250 < 125));
    std::printf("PASS  Onboard FSM pulses, wrap, idle and failure, address demo=%d\n",
                OBC_ONBOARD_ADDRESS);
}

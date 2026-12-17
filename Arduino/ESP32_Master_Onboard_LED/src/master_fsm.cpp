#include "master_fsm.h"
#include "scheduler.h"
#include "activity.h"

static MasterState currentState = MasterState::IDLE;
static uint32_t cycleNumber;

void initializeMasterFSM() {
    currentState = MasterState::IDLE;
    cycleNumber = 0;
}

MasterState getMasterState() { return currentState; }
uint32_t getCycleNumber() { return cycleNumber; }

// One GIGA transition per call. Simulation arrivals and logging live in the sketch.
void runMasterFSM() {
    switch (currentState) {
        case MasterState::IDLE:
            ++cycleNumber;
            activity::beginCycle();
            currentState = MasterState::POLL_STATUS;
            break;
        case MasterState::POLL_STATUS:
            pollAllChannels();
            currentState = schedulerCycleFailed() ? MasterState::ERROR : MasterState::EVALUATE;
            break;
        case MasterState::EVALUATE:
            evaluateScheduler();
            currentState = MasterState::TRANSFER;
            break;
        case MasterState::TRANSFER:
            executeScheduledTransfers();
            currentState = schedulerCycleFailed() ? MasterState::ERROR : MasterState::CYCLE_COMPLETE;
            break;
        case MasterState::CYCLE_COMPLETE:
            currentState = MasterState::IDLE;
            break;
        default:
            currentState = MasterState::ERROR;
    }
}

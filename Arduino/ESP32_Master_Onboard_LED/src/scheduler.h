#pragma once
#include "config.h"

struct ChannelStatus {
    uint8_t slaveID, channelID;
    uint32_t currentOccupancy, previousOccupancy;
    uint8_t unchangedCycles;
    bool statusValid, previousValid, readPending;
    uint32_t requestedBytes;
    uint64_t totalReceivedBytes;
};

struct TransferStats {
    uint32_t successful, failed, bytes;
};

extern ChannelStatus channels[NUM_SLAVES][CHANNELS_PER_SLAVE];
extern TransferStats cycleStats;
using StatusReadFn = bool (*)(uint8_t, uint8_t, uint32_t &);
using PayloadReadFn = bool (*)(uint8_t, uint8_t, uint32_t, uint32_t &);
bool initializeScheduler(uint8_t count, StatusReadFn status, PayloadReadFn payload);
bool schedulerCycleFailed();
void pollAllChannels();
void evaluateScheduler();
void executeScheduledTransfers();

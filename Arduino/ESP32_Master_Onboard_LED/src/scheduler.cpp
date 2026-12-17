// GIGA scheduler. Keep platform I/O outside decisions and state transitions.
#include "scheduler.h"
#include "activity.h"

ChannelStatus channels[NUM_SLAVES][CHANNELS_PER_SLAVE];
TransferStats cycleStats;
static StatusReadFn readStatus;
static PayloadReadFn readPayload;
static uint8_t activeSlaves;
static bool cycleFailed;

bool initializeScheduler(uint8_t count, StatusReadFn status, PayloadReadFn payload) {
    if (!count || count > NUM_SLAVES || !status || !payload) return false;
    activeSlaves = count;
    readStatus = status;
    readPayload = payload;
    cycleFailed = false;
    cycleStats = {};
    for (uint8_t s = 0; s < NUM_SLAVES; ++s) {
        for (uint8_t c = 0; c < CHANNELS_PER_SLAVE; ++c) {
            auto &ch = channels[s][c];
            ch = {};
            ch.slaveID = s;
            ch.channelID = c;
        }
    }
    return true;
}

bool schedulerCycleFailed() { return cycleFailed; }

void pollAllChannels()
{
    cycleFailed = false;
    cycleStats = {};

    for (uint8_t s = 0; s < activeSlaves; s++)
    {
        for (uint8_t c = 0;
             c < CHANNELS_PER_SLAVE; c++)
        {
            ChannelStatus &ch = channels[s][c];

            uint32_t occupancy = 0;

            ch.previousOccupancy =
                ch.currentOccupancy;

            ch.previousValid = ch.statusValid;

            activity::post(s, c, activity::Phase::Poll);
            ch.statusValid =
                readStatus(s, c, occupancy);

            if (ch.statusValid &&
                occupancy <= UINT16_MAX)
            {
                ch.currentOccupancy = occupancy;
            }
            else
            {
                ch.statusValid = false;
                ch.previousValid = false;
                ch.unchangedCycles = 0;
                cycleFailed = true;
            }
            activity::observed(s, c, ch.statusValid, occupancy);
        }
    }
}

void evaluateScheduler()
{
    for (uint8_t s = 0; s < activeSlaves; s++)
    {
        for (uint8_t c = 0;
             c < CHANNELS_PER_SLAVE; c++)
        {
            ChannelStatus &ch = channels[s][c];

            ch.readPending = false;
            ch.requestedBytes = 0;

            // Ignore invalid or empty channels
            if (!ch.statusValid ||
                ch.currentOccupancy == 0)
            {
                ch.unchangedCycles = 0;
                continue;
            }

            // Normal flushing
            if (ch.currentOccupancy >=
                MIN_FLUSH_THRESHOLD)
            {
                ch.readPending = true;

                ch.requestedBytes =
                    ch.currentOccupancy;

                ch.unchangedCycles = 0;
                activity::post(s, c, activity::Phase::Normal);
                continue;
            }

            // Residual data below 128 B
            if (ch.previousValid &&
                ch.currentOccupancy ==
                ch.previousOccupancy)
            {
                if (ch.unchangedCycles <
                    STALE_CYCLE_LIMIT)
                {
                    ch.unchangedCycles++;
                }
            }
            else
            {
                ch.unchangedCycles = 1;
            }

            // Three consecutive equal observations
            if (ch.unchangedCycles >=
                STALE_CYCLE_LIMIT)
            {
                ch.readPending = true;

                ch.requestedBytes =
                    ch.currentOccupancy;
                activity::post(s, c, activity::Phase::Residual);
            }
        }
    }
}

void executeScheduledTransfers() {
    for (uint8_t s = 0; s < activeSlaves; ++s) {
        for (uint8_t c = 0; c < CHANNELS_PER_SLAVE; ++c) {
            auto &ch = channels[s][c];
            if (!ch.readPending) continue;
            uint32_t received = 0;
            bool success = readPayload(s, c, ch.requestedBytes, received)
                           && received == ch.requestedBytes;
            activity::post(s, c, success ? activity::Phase::Success : activity::Phase::Failed);
            ch.unchangedCycles = 0;
            ch.readPending = ch.statusValid = ch.previousValid = false;
            ch.requestedBytes = 0;
            if (!success) {
                ++cycleStats.failed;
                cycleFailed = true;
                return; // A wire-complete READ may already be committed.
            }
            ++cycleStats.successful;
            cycleStats.bytes += received;
            ch.totalReceivedBytes += received;
        }
    }
}

#include "simulation.h"
#include "protocol.h"

// Original GIGA occupancy and per-cycle arrival tables for Mode A.
static const uint32_t initial[4][4] = {
    {528, 64, 1024, 0}, {256, 85, 32, 410},
    {0, 128, 96, 2048}, {512, 16, 0, 120}
};
static const uint32_t arrivals[4][4] = {
    {128, 0, 256, 0}, {64, 32, 0, 128},
    {0, 128, 16, 512}, {256, 0, 0, 32}
};
// Mode D deliberately fills one physical ring and crosses the UART FIFO boundary.
static const uint32_t finiteInput[4][4] = {
    {1, 63, 127, 128}, {255, 256, 528, 10240},
    {65535, 65536, 129, 257}, {1024, 7, 4096, 64}
};
static uint32_t simulatedBuffers[4][4];
static uint64_t readSequence[4][4];

void initializeSimulation(bool finite) {
    for (unsigned s = 0; s < 4; ++s)
        for (unsigned c = 0; c < 4; ++c) {
            simulatedBuffers[s][c] = finite ? finiteInput[s][c] : initial[s][c];
            readSequence[s][c] = 0;
        }
}

bool simulateIncomingData() {
    for (unsigned s = 0; s < 4; ++s)
        for (unsigned c = 0; c < 4; ++c)
            if (arrivals[s][c] > CHANNEL_BUFFER_SIZE - simulatedBuffers[s][c]) return false;
    for (unsigned s = 0; s < 4; ++s)
        for (unsigned c = 0; c < 4; ++c)
            simulatedBuffers[s][c] += arrivals[s][c];
    return true;
}

bool simulatedStatusRequest(uint8_t s, uint8_t c, uint32_t &value) {
    if (s >= 4 || c >= 4) return false;
    const auto cmd = decodeCommand(encodeCommand(s, c, CMD_GET_STATUS, 0));
    uint8_t response[3];
    if (cmd.command != CMD_GET_STATUS ||
        !encodeStatusResponse(cmd.slaveID, cmd.channelID, ACK_OK, 0,
                              simulatedBuffers[s][c], response)) return false;
    const auto status = decodeStatusResponse(response);
    value = status.occupancy;
    return status.header.slaveID == s && status.header.channelID == c &&
           status.header.ack == ACK_OK && !status.header.flags;
}

uint8_t testByte(uint8_t s, uint8_t c, uint64_t p) {
    return uint8_t(p ^ (p >> 8) ^ (p >> 16) ^ (p >> 24) ^ (s * 61 + c * 17));
}

bool simulatedDataRequest(MasterBuffer &fifo, uint8_t s, uint8_t c, uint32_t n) {
    uint8_t request[3];
    if (!fifo.reservedFor(n) || !buildDataRequest(s, c, n, request) || n > simulatedBuffers[s][c]) return false;
    const auto cmd = decodeDataRequest(request);
    if (cmd.header.slaveID != s || cmd.header.channelID != c ||
        cmd.header.command != CMD_READ_DATA || cmd.requestedBytes != n) return false;
    uint64_t pos = readSequence[s][c];
    for (uint32_t left = n; left;) {
        auto span = fifo.nextSpan();
        if (!span.size || span.size > left) return false;
        for (uint32_t i = 0; i < span.size; ++i) span.data[i] = testByte(s, c, pos++);
        if (!fifo.advance(span.size)) return false;
        left -= span.size;
    }
    if (!fifo.publish(encodeResponseHeader(s, c, ACK_OK, 0))) return false;
    simulatedBuffers[s][c] -= n;
    readSequence[s][c] = pos;
    return true;
}

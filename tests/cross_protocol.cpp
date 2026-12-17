// Build once per master, each time linking the slave's real C implementation.
#include "protocol.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace fpga {
extern "C" {
#include "spi_protocol.h"
}
}

static fpga::Channel channels[CHANNEL_COUNT];
static uint8_t bram[CHANNEL_COUNT][CHANNEL_CAPACITY];

static uint8_t sample(uint8_t s, uint8_t c, uint32_t i) {
    return uint8_t((s << 6) ^ (c << 4) ^ i ^ (i >> 8));
}

static void exchange(uint8_t s, uint8_t c, uint32_t n) {
    fpga::Channel &ring = channels[c];
    fpga::channel_init(&ring, bram[c]);
    for (uint32_t i = 0; i < n; ++i)
        fpga::channel_append(&ring, sample(s, c, i));

    uint8_t req[3] = {encodeCommand(s, c, CMD_GET_STATUS, 0), 0, 0};
    uint8_t expected[3];
    fpga::Reply r{};
    fpga::prepare_reply(&r, channels, s, req, 1);
    assert(encodeStatusResponse(s, c, ACK_OK, 0, n, expected));
    assert(r.length == 3 && std::memcmp(r.header, expected, 3) == 0);
    const uint32_t count = decodeStatusResponse(r.header).occupancy;
    assert(count == (n > 65535 ? 65535 : n));
    fpga::finish_reply(&r, 3, true);
    assert(!ring.reserved && fpga::channel_used(&ring) == n);

    assert(buildDataRequest(s, c, count, req) == (count != 0));
    if (count) {
        fpga::prepare_reply(&r, channels, s, req, 3);
        assert(r.length == 3 + count && std::memcmp(r.header, expected, 3) == 0);
        assert(ring.reserved == count && ring.committed == 0);
        for (uint32_t i = 0; i < count; ++i)
            assert(fpga::reply_byte(&r, 3 + i) == sample(s, c, i));
        fpga::finish_reply(&r, count + 3, true);
        assert(ring.committed == count && fpga::channel_used(&ring) == n - count);
    }
    if (n == CHANNEL_CAPACITY)
        assert(fpga::channel_peek(&ring, 0) == sample(s, c, count));
}

static void reject(uint8_t s, uint8_t c, uint8_t command, uint8_t ack) {
    uint8_t req[3] = {command, 0, 1};
    fpga::Reply r{};
    fpga::prepare_reply(&r, channels, s, req, (command & 12) == 4 ? 3 : 1);
    assert(r.length == 3 && !r.source);
    assert(r.header[0] == encodeResponseHeader(s, c, ack, 0));
    assert(r.header[1] == 0 && r.header[2] == 0);
    fpga::finish_reply(&r, 3, true);
}

int main() {
    static_assert(int(ACK_BUSY) == int(fpga::ACK_BUSY));
    const uint32_t sizes[] = {0, 1, 63, 127, 128, 255, 256, 528, 10240, 65535, 65536};
    for (uint8_t s = 0; s < 4; ++s) {
        for (uint8_t c = 0; c < 4; ++c) {
            fpga::channel_init(&channels[c], bram[c]);
            reject(s, c, encodeCommand(s, c, CMD_READ_DATA, 0), ACK_ERROR);
            reject(s, c, encodeCommand(s ^ 1, c, CMD_GET_STATUS, 0), ACK_INVALID);
            reject(s, c, encodeCommand(s, c, CMD_GET_STATUS, 1), ACK_INVALID);
            reject(s, c, encodeCommand(s, c, CMD_WRITE_DATA, 0), ACK_INVALID);
            reject(s, c, encodeCommand(s, c, CMD_CONTROL, 0), ACK_INVALID);
            for (auto n : sizes) exchange(s, c, n);
        }
    }
    std::puts("PASS  16 addresses × 11 occupancies plus 80 rejected requests");
}

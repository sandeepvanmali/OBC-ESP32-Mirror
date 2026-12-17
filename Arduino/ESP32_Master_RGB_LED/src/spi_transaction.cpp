#include "spi_transaction.h"
#include "protocol.h"

static void requestPhase(uint8_t s, const uint8_t *request, uint8_t size) {
    beginSlaveTransaction(s);
    spiTransferBytes(request, nullptr, size);
    endSlaveTransaction(s, RESPONSE_WAIT_US > CS_HIGH_US ? RESPONSE_WAIT_US : CS_HIGH_US);
}

static void statusExchange(uint8_t select, uint8_t command, uint8_t *reply) {
    requestPhase(select, &command, 1);
    beginSlaveTransaction(select);
    spiTransferBytes(nullptr, reply, 3);
    endSlaveTransaction(select, CS_HIGH_US);
}

bool spiReadStatus(uint8_t s, uint8_t c, uint32_t &occupancy, uint8_t header[3]) {
    occupancy = 0;
    if (s >= 4 || c >= 4) return false;
    statusExchange(s, encodeCommand(s, c, CMD_GET_STATUS, 0), header);
    if (header[0] != encodeResponseHeader(s, c, ACK_OK, 0)) return false;
    occupancy = decodeStatusResponse(header).occupancy;
    return true;
}

bool probeWrongAddress() {
    uint8_t header[3];
    statusExchange(0, encodeCommand(1, 2, CMD_GET_STATUS, 0), header);
    return header[0] == encodeResponseHeader(0, 2, ACK_INVALID, 0) && !header[1] && !header[2];
}

bool spiReadPayload(MasterBuffer &fifo, uint8_t s, uint8_t c, uint32_t n) {
    uint8_t request[3], reply[3];
    if (!buildDataRequest(s, c, n, request) || !fifo.reservedFor(n)) return false;
    requestPhase(s, request, 3);
    beginSlaveTransaction(s);
    spiTransferBytes(nullptr, reply, 3);
    bool valid = reply[0] == encodeResponseHeader(s, c, ACK_OK, 0) &&
                 decodeStatusResponse(reply).occupancy == n;
    for (uint32_t left = n; valid && left;) {
        auto span = fifo.nextSpan();
        if (!span.size || span.size > left) {
            valid = false;
            break;
        }
        spiTransferBytes(nullptr, span.data, span.size);
        valid = fifo.advance(span.size);
        left -= span.size;
    }
    endSlaveTransaction(s, CS_HIGH_US);
    return valid && fifo.publish(reply[0]);
}

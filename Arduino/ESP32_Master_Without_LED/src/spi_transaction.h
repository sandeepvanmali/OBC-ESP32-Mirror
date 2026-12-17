#pragma once
#include "master_buffer.h"

// One owner, one CS assertion per phase. Implemented by the sketch or desktop fixture.
void beginSlaveTransaction(uint8_t slave);
void endSlaveTransaction(uint8_t slave, uint32_t highUs);
void spiTransferBytes(const uint8_t *tx, uint8_t *rx, uint32_t count);
bool spiReadStatus(uint8_t s, uint8_t c, uint32_t &occupancy, uint8_t header[3]);
bool probeWrongAddress();
bool spiReadPayload(MasterBuffer &fifo, uint8_t s, uint8_t c, uint32_t n);

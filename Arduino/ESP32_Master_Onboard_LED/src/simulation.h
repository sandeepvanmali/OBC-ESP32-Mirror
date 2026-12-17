#pragma once
#include "master_buffer.h"

void initializeSimulation(bool finite);
bool simulateIncomingData();
bool simulatedStatusRequest(uint8_t s, uint8_t c, uint32_t &value);
uint8_t testByte(uint8_t s, uint8_t c, uint64_t p);
// Caller reserves the complete record first.
bool simulatedDataRequest(MasterBuffer &fifo, uint8_t s, uint8_t c, uint32_t n);

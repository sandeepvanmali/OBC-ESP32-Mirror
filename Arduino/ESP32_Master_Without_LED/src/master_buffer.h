#pragma once
#include <atomic>
#include <stddef.h>
#include "config.h"

struct Span { uint8_t *data; uint32_t size; };
using WriteFn = int (*)(const uint8_t *, uint32_t);
enum class Pump { Empty, Progress, Blocked, Fault };

// Single producer owns head and the unpublished space. Single consumer owns
// tail and sent. Each publishes a whole record with an atomic change of used.
class MasterBuffer {
    uint8_t *bytes = nullptr;
    uint32_t capacity = 0;
    std::atomic<uint32_t> used{0};
    uint32_t head = 0, pending = 0, filled = 0, highWater = 0;
    uint32_t tail = 0, sent = 0, lastProgress = 0;
    bool blocked = false;

public:
    void begin(uint8_t *memory, uint32_t size); // while stopped
    uint32_t occupancy() const { return used.load(std::memory_order_acquire); }
    uint32_t peak() const { return highWater; }
    bool reserve(uint32_t payload);
    bool reservedFor(uint32_t n) const { return n && pending == n && !filled; }
    Span nextSpan();
    bool advance(uint32_t count);
    bool publish(uint8_t header);
    void cancel() { pending = filled = 0; }
    Pump pump(WriteFn write, uint32_t now);
};

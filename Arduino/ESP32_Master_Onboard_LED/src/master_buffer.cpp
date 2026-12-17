#include "master_buffer.h"

void MasterBuffer::begin(uint8_t *memory, uint32_t size) {
    bytes = memory;
    capacity = memory ? size : 0;
    head = tail = sent = lastProgress = highWater = 0;
    blocked = false;
    cancel();
    used.store(0);
}

bool MasterBuffer::reserve(uint32_t payload) {
    if (pending || !payload || payload > UINT16_MAX || payload + 3 > capacity - occupancy())
        return false;
    pending = payload;
    return true;
}

Span MasterBuffer::nextSpan() {
    if (filled >= pending) return {nullptr, 0};
    const uint32_t i = (head + 3 + filled) % capacity;
    const uint32_t left = pending - filled;
    return {bytes + i, left < capacity - i ? left : capacity - i};
}

bool MasterBuffer::advance(uint32_t count) {
    if (!count || count > nextSpan().size) return false;
    filled += count;
    return true;
}

bool MasterBuffer::publish(uint8_t header) {
    if (!pending || filled != pending || (header & 15)) return false;
    bytes[head] = header;
    bytes[(head + 1) % capacity] = uint8_t(pending >> 8);
    bytes[(head + 2) % capacity] = uint8_t(pending);
    const uint32_t size = 3 + pending;
    head = (head + size) % capacity;
    cancel();
    const uint32_t after = used.fetch_add(size, std::memory_order_acq_rel) + size;
    if (after > highWater) highWater = after;
    return true;
}

Pump MasterBuffer::pump(WriteFn write, uint32_t now) {
    const uint32_t available = occupancy();
    if (!available) return Pump::Empty;
    if (!write || available < 4 || (bytes[tail] & 15)) return Pump::Fault;
    const uint32_t size = 3u + (uint32_t(bytes[(tail + 1) % capacity]) << 8)
                            + bytes[(tail + 2) % capacity];
    if (size <= 3 || size > available || sent >= size) return Pump::Fault;
    const uint32_t i = (tail + sent) % capacity;
    uint32_t count = size - sent;
    if (count > capacity - i) count = capacity - i;
    if (count > 128) count = 128; // UART FIFO offer only. No SPI quota.
    const int accepted = write(bytes + i, count);
    if (accepted < 0 || uint32_t(accepted) > count) return Pump::Fault;
    if (!accepted) {
        if (!blocked) lastProgress = now;
        blocked = true;
        return now - lastProgress >= SPACE_WAIT_MS ? Pump::Fault : Pump::Blocked;
    }
    blocked = false;
    sent += uint32_t(accepted);
    if (sent == size) {
        tail = (tail + size) % capacity;
        sent = 0;
        used.fetch_sub(size, std::memory_order_acq_rel);
    }
    return Pump::Progress;
}

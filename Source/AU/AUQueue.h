#pragma once
#include <atomic>
#include <cstdint>

namespace jade::au {
constexpr std::uint32_t maxEvents = 4096;

struct Event {
    std::uint32_t offset, order;
    enum Kind { midi, change, ramp } kind;
    std::uint32_t key, a, b;
    float value, end;
};

// Bounded multiple-producer, single-consumer FIFO. No allocation or blocking
// on the audio thread. A producer owns a slot until it publishes its payload.
class Queue {
    struct Slot {
        std::atomic<std::uint64_t> seq;
        Event event;
    } slots[maxEvents];
    std::atomic<std::uint64_t> head{0};
    std::uint64_t tail = 0;

  public:
    Queue() {
        for (unsigned i = 0; i < maxEvents; ++i)
            slots[i].seq.store(i);
    }
    bool push(Event evt) {
        std::uint64_t pos = head.load(std::memory_order_relaxed);
        for (;;) {
            auto& slot = slots[pos % maxEvents];
            std::uint64_t available = slot.seq.load(std::memory_order_acquire);
            if (available < pos)
                return false;
            if (available > pos) {
                pos = head.load(std::memory_order_relaxed);
                continue;
            }
            if (!head.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed))
                continue;
            slot.event = evt;
            slot.seq.store(pos + 1, std::memory_order_release);
            return true;
        }
    }
    bool pop(Event& evt) {
        auto& slot = slots[tail % maxEvents];
        if (slot.seq.load(std::memory_order_acquire) != tail + 1)
            return false;
        evt = slot.event;
        slot.seq.store(tail + maxEvents, std::memory_order_release);
        ++tail;
        return true;
    }
};
} // namespace jade::au

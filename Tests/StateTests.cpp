// Direct checks on the state shared by note scheduling, MIDI and the AU render callback.
#include "PerformanceState.h"
#include "AUQueue.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <thread>

namespace {
using namespace jade;

void notes() {
    dsp::Notes held;
    assert(held.last() == -1);
    held.push(67, 60);
    held.push(69, 66);
    held.push(67, 72);
    assert(held.n == 2 && held.last() == 67 && held.velocity[67] == 72);
    assert(held.down[67] == 1); // A duplicate in one polyphonic frame.
    held.frame += 64;
    held.push(67, 91);
    assert(held.down[67] == 2 && held.n == 2);
    held.erase(67);
    assert(held.last() == 69);
    held.erase(67);
    held.erase(69);
    assert(held.last() == -1);
    for (int k = 0; k < 128; ++k)
        held.push(k, 64);
    held.push(0, 77);
    assert(held.n == 128 && held.last() == 0 && held.velocity[0] == 77);
}

void controllers() {
    dsp::Controller cc;
    for (int i = 0; i < kParamCount; ++i) {
        assert(cc.positions[i] == -1.);
        int k = mappedCC(i);
        if (k < 0)
            continue;
        assert(paramForCC(k) == i);
        for (int value = 0; value <= 127; ++value) {
            const auto prior = cc.positions[i];
            cc.update(k, value);
            if (validCC(k, value))
                assert(cc.positions[i] == ccValue(i, value));
            else
                assert(cc.positions[i] == prior);
        }
    }
    for (int i = 0; i < detailCount; ++i) {
        cc.update(detailCC[i], i + 24);
        assert(cc.detail.value[i] == i + 24);
    }
    for (int value : {0, 64, 127}) {
        const int expected = value == 64 ? 0 : value ? 1 : -1;
        cc.update(13, value);
        cc.update(82, value);
        cc.update(108, value);
        assert(cc.jetBias == expected && cc.fingerDwell == expected && cc.recital[1] == expected);
    }
    cc.update(12, 0);
    cc.update(kExcitationCC, 127);
    assert(cc.positions[Air] == 0. && cc.excitation == 1.);
    cc = {};
    assert(cc.excitation == -1. && cc.positions[Air] == -1. && !(cc.detail != PlayingDetail{}));
}

void queue() {
    au::Queue events;
    au::Event e{};
    assert(!events.pop(e));
    for (int wrap = 0; wrap < 3; ++wrap) {
        for (unsigned i = 0; i < au::maxEvents; ++i)
            assert(events.push({i, i, au::Event::change, Breath, 0, 0, .7f, 0}));
        assert(!events.push({}));
        for (unsigned i = 0; i < au::maxEvents; ++i) {
            assert(events.pop(e));
            assert(e.offset == i && e.order == i && e.value == .7f);
        }
        assert(!events.pop(e));
    }
    // A full producer batch fits the queue. Each producer must retain its own order.
    constexpr unsigned producers = 4, batch = au::maxEvents / producers;
    std::array<std::thread, producers> writers;
    for (unsigned p = 0; p < producers; ++p)
        writers[p] = std::thread([p, &events] {
            for (unsigned i = 0; i < batch; ++i)
                assert(events.push({0, i, au::Event::midi, p, 0, 0, 0, 0}));
        });
    for (auto& writer : writers)
        writer.join();
    std::array<unsigned, producers> received{};
    while (events.pop(e)) {
        assert(e.key < producers && e.order == received[e.key]);
        ++received[e.key];
    }
    for (auto count : received)
        assert(count == batch);
}
} // namespace

int main() {
    notes();
    controllers();
    queue();
    std::puts("PASS  Held keys, controller ranges, independent wind excitation and AU event queue");
}

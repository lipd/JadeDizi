// Exercise the actual Windows feeder with a deterministic waveOut endpoint.
// Use fixed and irregular completion batches without a sound card.
#include "LiveCore.h"
#include "Audition.h"
#include <windows.h>
#include <mmsystem.h>
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>

namespace driver {
HANDLE wake, idle;
std::deque<WAVEHDR*> pending;
int prepared, writes, missing;
int failPrepare = -1, failWrite = -1;
bool failOpen, timeout;
std::vector<char> pcm;
LONGLONG frame = 48000;
bool silent = true;

void frequency(LARGE_INTEGER* t) { t->QuadPart = 48000; }
void counter(LARGE_INTEGER* t) { t->QuadPart = frame; }
DWORD wait(HANDLE event, DWORD) {
    // Let the test advance the clock only between batches.
    SetEvent(idle);
    auto result = WaitForSingleObject(event, 5000);
    return timeout ? WAIT_TIMEOUT : result;
}
int open(HWAVEOUT* out, UINT, WAVEFORMATEX* format, DWORD_PTR callback, DWORD_PTR, DWORD mode) {
    assert(mode == CALLBACK_EVENT && format->wFormatTag == WAVE_FORMAT_PCM);
    assert(format->nSamplesPerSec == 48000 && format->nChannels == 2 && format->wBitsPerSample == 16);
    if (failOpen)
        return 1;
    wake = reinterpret_cast<HANDLE>(callback);
    *out = reinterpret_cast<HWAVEOUT>(wake);
    return 0;
}
int prepare(HWAVEOUT, WAVEHDR* h, UINT) {
    assert(!h->dwFlags && h->dwBufferLength == 240 * 4);
    if (prepared == failPrepare)
        return 1;
    h->dwFlags = WHDR_PREPARED;
    ++prepared;
    return 0;
}
int write(HWAVEOUT, WAVEHDR* h, UINT) {
    assert((h->dwFlags & WHDR_PREPARED) && !(h->dwFlags & WHDR_INQUEUE));
    assert(pending.size() < 14);
    if (writes == failWrite)
        return 1;
    h->dwFlags = WHDR_PREPARED | WHDR_INQUEUE;
    for (DWORD i = 0; i < h->dwBufferLength; ++i)
        silent &= h->lpData[i] == 0;
    pending.push_back(h);
    ++writes;
    return 0;
}
void release(int count) {
    while (count-- > 0) {
        if (pending.empty()) {
            ++missing;
            continue;
        }
        pending.front()->dwFlags = WHDR_PREPARED | WHDR_DONE;
        auto h = pending.front();
        pcm.insert(pcm.end(), h->lpData, h->lpData + h->dwBufferLength);
        pending.pop_front();
    }
}
int reset(HWAVEOUT) {
    while (!pending.empty()) {
        pending.front()->dwFlags = WHDR_PREPARED | WHDR_DONE;
        pending.pop_front();
    }
    return 0;
}
void unprepare(HWAVEOUT, WAVEHDR* h, UINT) {
    assert(h->dwFlags & WHDR_PREPARED);
    assert(!(h->dwFlags & WHDR_INQUEUE));
    h->dwFlags = 0;
    --prepared;
}
void close(HWAVEOUT) { assert(!prepared && pending.empty()); }
void step(int blocks, int target = 8, bool reset = false) {
    int left = int(pending.size()) - blocks;
    assert(left >= 0);
    int expected = writes + target - (reset ? 0 : left);
    release(blocks);
    frame += 240 * blocks;
    SetEvent(wake);
    assert(WaitForSingleObject(idle, 5000) == WAIT_OBJECT_0);
    assert(writes == expected && int(pending.size()) == target);
}
} // namespace driver

// Redirect only the device calls in this translation unit. Keep Win32 events,
// the feeder thread, input queue, transport, recorder and synthesis intact.
#define QueryPerformanceCounter driver::counter
#define QueryPerformanceFrequency driver::frequency
#define WaitForSingleObject driver::wait
#define waveOutOpen driver::open
#define waveOutPrepareHeader driver::prepare
#define waveOutWrite driver::write
#define waveOutReset driver::reset
#define waveOutUnprepareHeader driver::unprepare
#define waveOutClose driver::close
#include "Devices.h"
#undef WaitForSingleObject

void mixedBatches(jade::LiveCore& core) {
    const auto origin = driver::frame;
    jade::Sequence expected, take;
    auto post = [&](int at, int status, int key, int value) {
        core.packet(origin + at, (status << 16) | (key << 8) | value);
        expected.push_back({at / 48000., status, key, value});
    };
    core.record(true);
    int start = 0, key = 72;
    for (int count : {1, 2, 6, 8, 2, 8, 1, 6}) {
        const int end = start + count * 240;
        // The preceding note-off is already scheduled at this same tick.
        // The new note and CC arrive later and must follow it in order.
        post(start, 0x90, key, 96);
        post(start, 0xb0, 11, 100);
        post(end - 1, 0xb0, 11, 93);
        post(end, 0x80, key, 0);
        driver::step(count);
        driver::step(0);
        core.update(take);
        assert(core.note == key && take.size() == 2 + expected.size() - 1);
        start = end;
        key = key == 72 ? 74 : 72;
    }
    driver::step(1);
    assert(core.note == -1);
    core.record(false);
    driver::step(2);
    core.update(take);
    assert(core.recordDone && !core.error && take.size() == expected.size() + 4);
    for (size_t i = 0; i < expected.size(); ++i) {
        const auto& a = take[i + 2];
        const auto& b = expected[i];
        assert(a.seconds == b.seconds && a.status == b.status && a.data1 == b.data1 && a.data2 == b.data2);
    }
    std::printf("PASS  %zu ordered MIDI events across mixed batches, final release at frame %d\n",
                expected.size(), start);
}

int main() {
    using namespace jade;
    using driver::step;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    driver::idle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    auto core = std::make_unique<LiveCore>();
    {
        win::Devices devices(*core);
        driver::failOpen = true;
        assert(!devices.audio(-1) && !devices.active());
        driver::failOpen = false;
        driver::failPrepare = 10;
        assert(!devices.audio(-1) && !driver::prepared && driver::pending.empty());
        driver::failPrepare = -1;
        driver::failWrite = 5;
        assert(!devices.audio(-1) && !driver::prepared && driver::pending.empty());
        driver::failWrite = -1;
        assert(devices.audio(-1));
        assert(WaitForSingleObject(driver::idle, 5000) == WAIT_OBJECT_0);
        assert(driver::silent);
        step(0); // An open notification must not enqueue another block.
        const auto patch = tonePatch(6);
        const auto tone = testTone(6);
        for (int i = 0; i < kParamCount; ++i)
            core->control(i, patch[i]);
        driver::pcm.clear();
        devices.play(&tone, patch);
        int ticks = 0;
        do {
            step(6, 14);
            ++ticks;
        } while (core->isPlaying && ticks < 300);
        assert(ticks == 133 && !driver::missing && !driver::silent);
        step(6);
        step(8);
        const size_t bytes = (8 * 240 + 192576) * 4;
        assert(driver::pcm.size() >= bytes);
        const std::vector<char> reference(driver::pcm.begin(), driver::pcm.begin() + bytes);
        driver::pcm.clear();
        devices.play(&tone, patch);
        step(6, 14);
        constexpr int jitter[] = {8, 9, 10, 11, 12, 1, 6, 2};
        for (int n = 0; core->isPlaying && n < 300; ++n)
            step(jitter[n % std::size(jitter)], 14);
        assert(!core->isPlaying && !driver::missing);
        step(6);
        step(8);
        assert(driver::pcm.size() >= bytes);
        assert(std::equal(reference.begin(), reference.end(), driver::pcm.begin()));
        std::puts("PASS  C5 192576 frames, identical PCM with 40-60 ms service intervals");
        devices.play(&tone, patch);
        step(1, 14);
        assert(devices.playing());
        core->packet(driver::frame + 37, 0x904c60);
        core->packet(driver::frame + 239, 0xb05b40);
        core->packet(driver::frame + 1440, 0x804c00);
        step(6, 14);
        assert(core->note == 76 && core->externalValues[Room] == float(ccValue(Room, 64)));
        core->control(Room, patch[Room]);
        step(2, 14);
        assert(core->note == 72 && core->externalValues[Room] < 0);
        devices.play(nullptr);
        assert(!devices.playing());
        driver::silent = true;
        step(2, 8, true);
        assert(driver::silent && !core->isPlaying && core->note == -1);
        devices.play(&tone, patch);
        step(6, 14);
        assert(devices.playing());
        devices.play(nullptr);
        core->record(true);
        core->packet(driver::frame + 19, 0x904860);
        core->packet(driver::frame + 1201, 0x804800);
        step(6, 8, true);
        core->record(false);
        step(2);
        Sequence immediate;
        core->update(immediate);
        assert(immediate.size() == 6 && core->recordDone);
        assert(immediate[2].seconds == 19 / 48000. && immediate[3].seconds == 1201 / 48000.);
        assert(!core->isPlaying && core->note == -1);
        devices.play(&tone, patch);
        step(1, 14);
        devices.play(nullptr);
        devices.play(&tone, patch);
        step(6, 14, true);
        assert(devices.playing());
        devices.play(nullptr);
        step(0, 8, true);
        step(2);
        assert(!core->isPlaying && core->note == -1);
        driver::timeout = true;
        step(2); // Buffer flags are ready, but the event was missed.
        driver::timeout = false;
        core->record(true);
        // Two packets in one block, two across a boundary, a packet in the
        // last block, and one due on the next wake.
        const int offsets[] = {37, 239, 240, 713, 1391, 1440};
        for (int n : offsets)
            core->packet(driver::frame + n, 0xb00140);
        step(6);
        Sequence take;
        core->update(take);
        const auto firstBatch = take.size(); // Two initial keyswitches, five CCs.
        step(1);
        core->record(false);
        step(2);
        core->update(take);
        assert(core->recordDone && !core->error && take.size() == 10);
        bool exact = firstBatch == 7;
        for (size_t i = 0; i < std::size(offsets); ++i) {
            const auto& event = take[i + 2];
            const int at = int(std::llround(event.seconds * 48000));
            std::printf("MIDI: expected %d, recorded %d\n", offsets[i], at);
            exact &= event.status == 0xb0 && event.data1 == 1 && at == offsets[i];
        }
        assert(exact);
        assert(std::llround(take.back().seconds * 48000) == 1680);
        core->midi(0x90, 72, 96);
        core->packet(driver::frame + 480, 0x904a60);
        step(1);
        assert(core->note == 72);
        driver::silent = true;
        assert(devices.audio(-1)); // Stop, reset, release and re-prime.
        assert(WaitForSingleObject(driver::idle, 5000) == WAIT_OBJECT_0);
        assert(driver::prepared == 14 && driver::pending.size() == 8);
        for (int n = 0; n < 35; ++n)
            step(6);
        assert(driver::silent && !core->isPlaying && core->note == -1);
        mixedBatches(*core);
        // Switch the simulated endpoint and fail a render-side write.
        assert(devices.audio(1));
        assert(WaitForSingleObject(driver::idle, 5000) == WAIT_OBJECT_0);
        driver::failWrite = driver::writes;
        driver::release(2);
        driver::frame += 480;
        SetEvent(driver::wake);
        for (int i = 0; i < 500 && devices.active(); ++i)
            Sleep(1);
        assert(!devices.active());
        driver::failWrite = -1;
        core->monitorOnly = true;
        driver::silent = true;
        assert(devices.audio(-1));
        assert(WaitForSingleObject(driver::idle, 5000) == WAIT_OBJECT_0);
        devices.play(&tone, patch);
        step(6, 14);
        assert(core->monitored == 1440); // Six returns, twelve new writes.
        for (int n = 0; n < 16; ++n)
            step(12, 14);
        step(2, 14);
        assert(core->monitored == 48000 && core->monitorPeak > .05f && driver::silent);
        driver::timeout = true;
        driver::frame += 24000;
        SetEvent(driver::wake);
        for (int i = 0; i < 500 && devices.active(); ++i)
            Sleep(1);
        assert(!devices.active()); // No progress in 500 ms.
        std::puts("PASS  endpoint recovery, return count, silent peak and reserve exclusion");
    }
    CloseHandle(driver::idle);
    std::puts("PASS  WinMM queue, batched playback, stop, MIDI timing, recording and reopen");
}

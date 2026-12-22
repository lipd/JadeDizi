#pragma once
#include "LiveCore.h"
#include <windows.h>
#include <mmsystem.h>
#include <thread>
#include "OutputTiming.h"

namespace jade::win {
// WinMM event mode. The driver wakes the feeder when a buffer has returned.
// LiveCore::process only sees fixed-size memory and the monotonic input clock.
class Devices {
    // Live input and recording keep the 40 ms queue. Only a requested
    // sequence can use the reserve (70 ms total, 10 ms left after a 60 ms gap).
    static constexpr int frames = 240, live = 8, blocks = 14;
    LiveCore& core;
    HWAVEOUT out = nullptr;
    HMIDIIN input = nullptr;
    HANDLE ready = nullptr;
    std::thread feeder;
    std::atomic<bool> running{false};
    unsigned serial = 0;
    std::atomic<unsigned> requested{0};
    std::atomic<bool> cancel{false};
    std::unique_ptr<OutputTiming> trace;
    int stream = 0;
    WAVEHDR header[blocks]{};
    int16_t data[blocks][frames * 2]{};
    LARGE_INTEGER frequency{};
    static uint64_t now() {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return t.QuadPart;
    }
    static void CALLBACK incoming(HMIDIIN, UINT msg, DWORD_PTR cookie, DWORD_PTR raw, DWORD_PTR) {
        if (msg != MIM_DATA && msg != MIM_MOREDATA)
            return;
        const unsigned status = raw & 255;
        if (status < 128 || status >= 240)
            return;
        const unsigned first = (raw >> 8) & 127, second = (raw >> 16) & 127;
        auto& d = *reinterpret_cast<Devices*>(cookie);
        d.core.packet(now(), (status << 16) | (first << 8) | second);
    }
    bool prime(int count) {
        for (int i = 0; i < count; ++i) {
            std::fill_n(data[i], frames * 2, 0);
            if (waveOutWrite(out, &header[i], sizeof(WAVEHDR)))
                return false;
        }
        return true;
    }
    void feed() {
        AudioPriority priority;
        int head = 0, queued = live;
        unsigned seen = 0;
        const uint64_t period = frequency.QuadPart * frames / 48000;
        auto progress = now();
        while (running) {
            // A completion event may cover multiple buffers. Recheck flags
            // on a bounded wait too, without requesting a system timer change.
            const auto result = WaitForSingleObject(ready, 10);
            if (!running)
                break;
            if (result != WAIT_OBJECT_0 && result != WAIT_TIMEOUT) {
                running = false;
                break;
            }
            const auto end = now();
            const int before = queued;
            int done = 0;
            while (done < queued && (header[(head + done) % blocks].dwFlags & WHDR_DONE))
                ++done;
            // A stop can interrupt a refill with no buffers left in flight.
            // In that case the timeout wake must also re-prime the queue.
            const bool cut = cancel.exchange(false);
            if (!done && !cut) {
                if (end - progress >= uint64_t(frequency.QuadPart) / 2)
                    running = false;
                continue;
            }
            progress = end;
            head = (head + done) % blocks;
            queued -= done;
            // A manual stop cancels the old sequence, including its reserve.
            // Restore only the unconsumed portion of the live queue as silence.
            // This leaves the current input interval for an immediate take.
            if (cut) {
                head = 0;
                queued = std::max(0, live - done);
                if (waveOutReset(out) || !prime(queued)) {
                    running = false;
                    break;
                }
            }
            const int retained = queued;
            const auto request = requested.load();
            const bool playing = request && (request != seen || (core.isPlaying && !core.isPreview));
            seen = request;
            // Natural completion drains the reserve, including the whole tail.
            const int count = std::max(0, (playing ? blocks : live) - queued);
            const auto span = count * period;
            auto stamp = end >= span ? end - span : 0;
            auto first = end;
            for (int i = 0; running && i < count; ++i) {
                if (cancel.load() || (queued >= live && !requested.load()))
                    break;
                const int index = (head + queued) % blocks;
                float left[frames], right[frames];
                core.process(left, right, frames, stamp);
                if (core.monitorOnly) {
                    core.monitorPeak.store(std::max(core.monitorPeak.load(), core.peak.load()));
                    std::fill_n(left, frames, 0.f);
                    std::fill_n(right, frames, 0.f);
                }
                stamp += period;
                for (int k = 0; k < frames; k++) {
                    data[index][2 * k] = int16_t(std::lrintf(std::clamp(left[k], -1.f, 1.f) * 32767));
                    data[index][2 * k + 1] = int16_t(std::lrintf(std::clamp(right[k], -1.f, 1.f) * 32767));
                }
                if (waveOutWrite(out, &header[index], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
                    running = false;
                    break;
                }
                if (trace && !i)
                    first = now();
                ++queued;
            }
            // Count device returns, never the speculative render-ahead.
            if (core.monitorOnly && running)
                core.monitored.fetch_add(done * frames);
            if (trace)
                trace->add({end, first, now(), stream, priority.mode, result == WAIT_TIMEOUT, before,
                            done, queued - retained, int(core.isPlaying.load()), cut});
        }
    }
    void stop() {
        running = false;
        if (ready)
            SetEvent(ready);
        if (feeder.joinable())
            feeder.join();
        if (out) {
            waveOutReset(out);
            for (auto& h : header)
                if (h.dwFlags & WHDR_PREPARED)
                    waveOutUnprepareHeader(out, &h, sizeof(h));
            waveOutClose(out);
            out = nullptr;
        }
        if (ready)
            CloseHandle(ready);
        ready = nullptr;
    }
    void disconnect() {
        if (input) {
            midiInStop(input);
            midiInReset(input);
            midiInClose(input);
            input = nullptr;
            core.disconnect();
        }
    }

  public:
    explicit Devices(LiveCore& live) : core(live) {
        QueryPerformanceFrequency(&frequency);
        core.prepare(48000, 1. / frequency.QuadPart);
    }
    ~Devices() {
        disconnect();
        stop();
    }
    bool active() const { return running; }
    void enableTrace() {
        trace = std::make_unique<OutputTiming>();
        trace->origin = now();
    }
    bool saveTrace() {
        stop();
        return trace && trace->save(frequency.QuadPart);
    }
    void play(const Sequence* notes, const Sound& patch = {}) {
        const bool stopping = !notes && requested.exchange(0) != 0;
        core.start(notes, false, patch);
        if (stopping) {
            core.midi(0xb0, 120, 0);
            cancel = true;
        }
        if (notes) {
            if (!++serial)
                ++serial;
            requested = serial;
        }
    }
    bool playing() const { return core.isPlaying && (core.isPreview || requested.load()); }
    bool midi(int index) {
        disconnect();
        if (index < 0)
            return true;
        if (midiInOpen(&input, index, reinterpret_cast<DWORD_PTR>(&incoming),
                       reinterpret_cast<DWORD_PTR>(this), CALLBACK_FUNCTION) != MMSYSERR_NOERROR) {
            input = nullptr;
            return false;
        }
        if (midiInStart(input) == MMSYSERR_NOERROR)
            return true;
        disconnect();
        return false;
    }
    bool audio(int index) {
        stop();
        play(nullptr);
        cancel = false;
        core.disconnect();
        ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0};
        if (!ready ||
            waveOutOpen(&out, index < 0 ? WAVE_MAPPER : UINT(index), &format,
                        reinterpret_cast<DWORD_PTR>(ready), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            out = nullptr;
            stop();
            return false;
        }
        for (int i = 0; i < blocks; ++i) {
            auto& h = header[i];
            h = {};
            h.lpData = reinterpret_cast<char*>(data[i]);
            h.dwBufferLength = sizeof(data[i]);
            if (waveOutPrepareHeader(out, &h, sizeof(h))) {
                stop();
                return false;
            }
        }
        if (!prime(live)) {
            stop();
            return false;
        }
        ++stream;
        running = true;
        try {
            feeder = std::thread([this] { feed(); });
        } catch (...) {
            stop();
            return false;
        }
        return true;
    }
};
} // namespace jade::win

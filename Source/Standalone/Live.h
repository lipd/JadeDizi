#pragma once
#include "Dizi.h"
#include "Sequence.h"
#include "MidiState.h"
#include "Panel.h"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreMIDI/CoreMIDI.h>
#include <mach/mach_time.h>
#include <array>
#include <atomic>
#include <deque>
#include <cstdint>
#include <memory>
#include <algorithm>

namespace jade {
// A single writer and a single reader per ring. The real-time thread
// consumes UI and MIDI messages through separate queues.
template <class T, unsigned N> class Ring {
    T entries[N];
    std::atomic<unsigned> head{0}, tail{0};

  public:
    bool push(const T& e) {
        unsigned n = head.load(std::memory_order_relaxed);
        if (n - tail.load(std::memory_order_acquire) >= N)
            return false;
        entries[n % N] = e;
        head.store(n + 1, std::memory_order_release);
        return true;
    }
    bool pop(T& e) {
        unsigned n = tail.load(std::memory_order_relaxed);
        if (n == head.load(std::memory_order_acquire))
            return false;
        e = entries[n % N];
        tail.store(n + 1, std::memory_order_release);
        return true;
    }
};
struct Command {
    enum Type { Control, Midi, Start, Stop, Record, EndRecord, Preview } kind;
    int a = 0, b = 0, c = 0;
    float value = 0;
    const Sequence* track = nullptr;
    uint64_t epoch = 0;
};
class Live {
    Dizi d;
    Ring<Command, 4096> panel;
    // A fixed-size min-heap keeps scheduled packets across callbacks. A later
    // arrival with an earlier timestamp must not wait behind a future note.
    struct Packet {
        uint64_t stamp, order;
        UInt32 word, revision;
        bool operator<(const Packet& other) const {
            return stamp != other.stamp ? stamp > other.stamp : order > other.order;
        }
    };
    Ring<Packet, 4096> external;
    Packet scheduled[4096];
    unsigned scheduledCount = 0;
    uint64_t serial = 0;
    std::atomic<UInt32> inputRevision{1};
    UInt32 activeRevision = 1;
    double tickSeconds = 0;
    MidiState state;
#ifdef JADE_LIVE_TEST
    friend struct LiveTest;
#endif
    Ring<Event, 16384> takes;
    std::array<bool, 128> written{};
    std::atomic<bool> panic{false};
    std::atomic<uint64_t> accepted{0};
    std::deque<std::pair<uint64_t, std::unique_ptr<Sequence>>> pending;
    uint64_t generation = 0;
    bool armed = false; // UI thread. Follows record commands in FIFO order.
    // UI owns the score data. It reclaims a track only after an audio-side acknowledgement.
    const Sequence* playing = nullptr;
    size_t cursor = 0;
    int64_t frame = 0, recordPosition = 0;
    bool recording = false, expired = false, audition = false;
    AudioUnit output = nullptr;
    MIDIClientRef client = 0;
    MIDIPortRef port = 0;
    MIDIEndpointRef source = 0;
    static OSStatus audioCallback(void* context, AudioUnitRenderActionFlags*, const AudioTimeStamp* time,
                                  UInt32, UInt32 frames, AudioBufferList* buffers) {
        if (!buffers || buffers->mNumberBuffers != 2)
            return kAudio_ParamError;
        auto* l = static_cast<float*>(buffers->mBuffers[0].mData);
        auto* r = static_cast<float*>(buffers->mBuffers[1].mData);
        if (!l || !r)
            return kAudio_ParamError;
        auto& core = *static_cast<Live*>(context);
        const auto stamp =
            time && (time->mFlags & kAudioTimeStampHostTimeValid) ? time->mHostTime : mach_absolute_time();
        core.renderBlock(l, r, int(frames), stamp);
        if (core.monitorOnly) {
            core.monitorPeak.store(std::max(core.monitorPeak.load(), core.peak.load()));
            core.monitored.fetch_add(frames);
            std::fill_n(l, frames, 0);
            std::fill_n(r, frames, 0);
        }
        return noErr;
    }
    void capture(int a, int b, int c) {
        if (!recording)
            return;
        if ((a & 0xf0) == 0xb0 && b >= 0 && b < 128)
            written[b] = true;
        if (!takes.push({recordPosition / rate, a, b, c}))
            error = true;
    }
    void endExample() {
        if (!audition)
            return;
        // Restore the live keyswitch, including one sent by an external
        // controller. Preview events never enter the recording snapshot.
        if (d.soundingNote() >= 0)
            d.midi(0xb0, 123, 0);
        d.setParameter(Technique, d.getParameter(Technique));
        auto m = state.style;
        if (m.status)
            d.midi(m.status, m.a, m.b);
        playing = nullptr;
        cursor = 0;
        frame = 0;
        expired = audition = false;
    }
    void beginTake() {
        const int technique = d.soundingArt();
        playing = nullptr;
        frame = 0;
        cursor = 0;
        expired = false;
        d.reset();
        recordPosition = 0;
        recording = true;
        written.fill(false);
        using Message = MidiState::Message;
        auto restore = [this](Message m) {
            if (!m.status)
                return;
            d.midi(m.status, m.a, m.b);
            capture(m.status, m.a, m.b);
        };
        // Always encode the current style, even if it is the panel default.
        Message key = state.style.status ? state.style : Message{0x90, 24 + technique, 100};
        restore(key);
        restore({0x80 | (key.status & 15), key.a, 0});
        for (auto m : state.cc)
            restore(m);
        restore(state.pressure);
        restore(state.bend);
    }
    void handle(const Command& cmd) {
        switch (cmd.kind) {
        case Command::Control: {
            if (cmd.a == Technique)
                endExample();
            const int cc = mappedCC(cmd.a);
            float v = cmd.value;
            if (recording && cmd.a == Technique) {
                capture(0x90, 24 + int(v), 100);
                capture(0x80, 24 + int(v), 0);
            } else if (recording && cc >= 0) {
                // Insert the starting position only for knobs actually moved.
                // A negative status is a private queue marker, consumed by
                // update() on the UI thread and never written into MIDI.
                if (!written[cc] && !takes.push({0, -1, cc, ccByte(cmd.a, d.getParameter(cmd.a))}))
                    error = true;
                int b = ccByte(cmd.a, v);
                capture(0xb0, cc, b);
                v = float(ccValue(cmd.a, b));
            }
            d.setParameter(cmd.a, v);
            state.clearOverride(cmd.a);
            break;
        }
        case Command::Midi:
            if ((cmd.a & 240) == 0x90 || ((cmd.a & 240) == 0xb0 && cmd.b >= 120))
                endExample();
            // A new take should not inherit unrelated device controls.
            if ((cmd.a & 0xf0) != 0xb0 || isInstrumentCC(cmd.b))
                state.remember(cmd.a, cmd.b, cmd.c, d.soundingNote());
            d.midi(cmd.a, cmd.b, cmd.c);
            capture(cmd.a, cmd.b, cmd.c);
            break;
        case Command::Preview:
            endExample();
            if (playing)
                break;
            accepted.store(cmd.epoch);
            if (recording || !cmd.track || d.soundingNote() >= 0)
                break;
            audition = true;
            playing = cmd.track;
            cursor = 0;
            frame = 0;
            expired = false;
            break;
        case Command::Start:
        case Command::Stop:
            endExample();
            state = {};
            if (cmd.kind == Command::Start)
                d.reset();
            else {
                d.midi(0xb0, 123, 0);
                d.midi(0xb0, 121, 0);
            }
            playing = cmd.track;
            cursor = 0;
            frame = 0;
            expired = false;
            accepted.store(cmd.epoch);
            break;
        case Command::Record:
            endExample();
            beginTake();
            break;
        case Command::EndRecord:
            if (recording) {
                d.midi(0xb0, 123, 0);
                capture(0xb0, 123, 0);
                // End the file with a reset, but leave the live controller
                // positions intact for the next take.
                capture(0xb0, 121, 0);
                recording = false;
                recordDone.store(true);
            }
            break;
        }
    }
    void send(const Command& e) {
        if (!panel.push(e))
            panic = true;
    }
    void receive(const MIDIEventList* events, UInt32 revision) {
        auto packet = &events->packet[0];
        for (unsigned i = 0; i < events->numPackets; i++) {
            for (unsigned j = 0; j < packet->wordCount;) {
                UInt32 w = packet->words[j];
                constexpr int sizes[] = {1, 1, 1, 2, 2, 4, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4};
                if ((w >> 28) == 2) {
                    if (!external.push({packet->timeStamp, 0, w, revision}))
                        panic = true;
                }
                j += sizes[w >> 28];
            }
            packet = MIDIEventPacketNext(packet);
        }
    }

  public:
    bool monitorOnly = false;
    std::atomic<uint64_t> monitored{0};
    std::atomic<float> monitorPeak{0};
    double rate = 48000;
    Settings params{};
    std::atomic<int> note{-1}, art{0};
    std::atomic<float> peak{0}, finger{-1}, flow{0};
    std::atomic<Playing> player{Playing{}};
    DetailReadout detail{PlayingDetail{}};
    std::atomic<float> externalValues[kParamCount];
    std::atomic<double> seconds{0};
    std::atomic<bool> isPlaying{false}, isPreview{false}, recordDone{false}, error{false};
    Live() {
        mach_timebase_info_data_t clock{};
        mach_timebase_info(&clock);
        tickSeconds = 1.e-9 * double(clock.numer) / clock.denom;
        for (int i = 0; i < kParamCount; i++) {
            params[i] = kParams[i].initial;
            externalValues[i] = -1.f;
        }
    }
    ~Live() { close(); }
    void close() {
        if (port) {
            MIDIPortDispose(port);
            port = 0;
        }
        if (client) {
            MIDIClientDispose(client);
            client = 0;
        }
        if (output) {
            AudioOutputUnitStop(output);
            AudioUnitUninitialize(output);
            AudioComponentInstanceDispose(output);
            output = nullptr;
        }
    }
    OSStatus open(bool muted = false) {
        AudioComponentDescription desc{kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput,
                                       kAudioUnitManufacturer_Apple, 0, 0};
        auto component = AudioComponentFindNext(nullptr, &desc);
        if (!component)
            return kAudio_ParamError;
        OSStatus s = AudioComponentInstanceNew(component, &output);
        if (s)
            return s;
        AudioStreamBasicDescription fmt{};
        UInt32 n = sizeof(fmt);
        s = AudioUnitGetProperty(output, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fmt,
                                 &n);
        if (!s && fmt.mSampleRate >= 22050 && fmt.mSampleRate <= 192000)
            rate = fmt.mSampleRate;
        fmt = {rate,
               kAudioFormatLinearPCM,
               kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved,
               4,
               1,
               4,
               2,
               32,
               0};
        s = AudioUnitSetProperty(output, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &fmt,
                                 sizeof(fmt));
        if (s)
            return s;
        d.prepare(rate);
        AURenderCallbackStruct cb{audioCallback, this};
        s = AudioUnitSetProperty(output, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb,
                                 sizeof(cb));
        if (s)
            return s;
        s = AudioUnitInitialize(output);
        if (s || muted)
            return s;
        return AudioOutputUnitStart(output);
    }
    bool midiInput(MIDIEndpointRef endpoint) {
        if (source) {
            MIDIPortDisconnectSource(port, source);
            source = 0;
            ++inputRevision;
            send({Command::Midi, 0xb0, 120, 0});
        }
        if (!endpoint)
            return true;
        if (!client && MIDIClientCreateWithBlock(CFSTR("Jade Dizi"), &client, nil))
            return false;
        if (!port && MIDIInputPortCreateWithProtocol(client, CFSTR("Dizi In"), kMIDIProtocol_1_0, &port,
                                                     ^(const MIDIEventList* list, void* tag) {
                                                         this->receive(list, UInt32(uintptr_t(tag)));
                                                     }))
            return false;
        if (MIDIPortConnectSource(port, endpoint, reinterpret_cast<void*>(uintptr_t(inputRevision.load()))))
            return false;
        source = endpoint;
        return true;
    }
    MIDIEndpointRef input() const { return source; }
    void control(int k, float v) {
        if (k < 0 || k >= kParamCount)
            return;
        float value = bounded(k, v);
        // During capture the audio thread uses MIDI resolution. Keep the
        // next take's saved patch and the displayed position in lockstep.
        if (armed && mappedCC(k) >= 0)
            value = float(ccValue(k, ccByte(k, value)));
        params[k] = value;
        send({Command::Control, k, 0, 0, params[k]});
    }
    void midi(int s, int a, int b) { send({Command::Midi, s, a, b}); }
    void preset(int n) {
        for (int j = 0; j < kParamCount; j++)
            control(j, presetValue(n, j));
    }
    void start(const Sequence* seq, bool preview = false, const Sound& patch = {}) {
        Command cmd{preview ? Command::Preview : seq ? Command::Start : Command::Stop};
        cmd.epoch = ++generation;
        if (seq && !seq->empty()) {
            pending.emplace_back(generation, std::make_unique<Sequence>(*seq));
            applyWindEdit(*pending.back().second, patch, params[Air]);
            cmd.track = pending.back().second.get();
        }
        send(cmd);
    }
    void record(bool start) {
        armed = start;
        recordDone = false;
        send({start ? Command::Record : Command::EndRecord});
    }
    void update(Sequence& capture) {
        auto epoch = accepted.load();
        while (!pending.empty() && pending.front().first < epoch)
            pending.pop_front();
        Event e;
        while (takes.pop(e)) {
            if (e.status == -1) {
                e.status = 0xb0;
                capture.insert(capture.begin() + std::min<size_t>(2, capture.size()), e);
            } else
                capture.push_back(e);
        }
    }
    void audio(float* l, float* r, int count) { renderBlock(l, r, count, mach_absolute_time()); }

  private:
    void renderSlice(float* l, float* r, int count) {
        int i = 0;
        while (playing && i < count) {
            const double seconds = cursor < playing->size()
                                       ? (*playing)[cursor].seconds
                                       : playing->back().seconds + (expired ? kRenderTail : kReleaseDelay);
            const int64_t at = std::llround(seconds * rate);
            if (at > frame) {
                int n = int(std::min(int64_t(count - i), at - frame));
                d.render(l + i, r + i, n);
                frame += n;
                i += n;
            }
            if (frame >= at) {
                if (cursor < playing->size()) {
                    const auto& m = (*playing)[cursor++];
                    d.midi(m.status, m.data1, m.data2);
                    if (audition && cursor == playing->size())
                        endExample();
                } else if (!expired) {
                    if (d.soundingNote() != -1)
                        d.midi(0xb0, 123, 0);
                    expired = true;
                } else {
                    d.midi(0xb0, 121, 0);
                    state = {};
                    playing = nullptr;
                    frame = 0;
                }
            }
        }
        if (i < count)
            d.render(l + i, r + i, count - i);
        if (recording)
            recordPosition += count;
    }
    void renderBlock(float* l, float* r, int count, uint64_t start) {
        Command cmd;
        for (int n = 0; n < 4096 && panel.pop(cmd); n++)
            handle(cmd);
        const auto revision = inputRevision.load();
        if (revision != activeRevision) {
            scheduledCount = 0;
            activeRevision = revision;
        }
        Packet packet;
        for (int n = 0; n < 4096 && external.pop(packet); n++) {
            if (packet.revision != activeRevision)
                continue;
            if (scheduledCount == 4096) {
                panic = true;
                continue;
            }
            packet.order = serial++;
            scheduled[scheduledCount++] = packet;
            std::push_heap(scheduled, scheduled + scheduledCount);
        }
        if (panic.exchange(false)) {
            scheduledCount = 0;
            endExample();
            state = {};
            d.reset();
            error = true;
        }
        int offset = 0;
        while (scheduledCount) {
            auto next = scheduled[0];
            // CoreMIDI and the output AudioTimeStamp use the same host clock.
            // Timestamp zero and events already due play at the slice start.
            const double elapsed = next.stamp > start ? double(next.stamp - start) * tickSeconds * rate : 0;
            if (elapsed >= count - .5)
                break;
            int at = int(std::llround(elapsed));
            if (at > offset)
                renderSlice(l + offset, r + offset, at - offset);
            offset = at;
            std::pop_heap(scheduled, scheduled + scheduledCount);
            --scheduledCount;
            const auto w = next.word;
            handle({Command::Midi, int(w >> 16 & 255), int(w >> 8 & 127), int(w & 127)});
        }
        if (offset < count)
            renderSlice(l + offset, r + offset, count - offset);
        seconds.store(double(recording ? recordPosition : frame) / rate);
        isPlaying.store(playing != nullptr);
        isPreview.store(audition);
        float pk = 0;
        for (int j = 0; j < count; j++)
            pk = std::max(pk, std::max(std::abs(l[j]), std::abs(r[j])));
        peak.store(std::max(peak.load() * .75f, pk));
        note.store(d.soundingNote());
        art.store(d.soundingArt());
        finger.store(d.fingerPitch());
        flow.store(d.airflow());
        player.store(d.performance(), std::memory_order_relaxed);
        detail.store(d.detail(), std::memory_order_relaxed);
        for (int i = 0; i < kParamCount; i++)
            externalValues[i].store(d.controller(i), std::memory_order_relaxed);
    }
};
class LiveHost final : public JadePanelHost {
    std::shared_ptr<Live> live;

  public:
    explicit LiveHost(std::shared_ptr<Live> core) : live(std::move(core)) {}
    float get(int i) override { return live->params[i]; }
    float controller(int i) override { return live->externalValues[i].load(std::memory_order_relaxed); }
    void set(int i, float v) override { live->control(i, v); }
    void gesture(int, bool) override {}
    void midi(int s, int k, int v) override { live->midi(s, k, v); }
    int note() override { return live->note; }
    int art() override { return live->art; }
    float meter() override { return live->peak; }
    float finger() override { return live->finger; }
    PlayingDetail detail() override { return live->detail.load(std::memory_order_relaxed); }
    Playing performance() override { return live->player.load(std::memory_order_relaxed); }
    float flow() override { return live->flow; }
};
} // namespace jade

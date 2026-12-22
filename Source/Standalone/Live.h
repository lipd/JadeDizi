#pragma once
#include "LiveCore.h"
#import "Panel.h"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreMIDI/CoreMIDI.h>
#include <CoreAudio/CoreAudio.h>
#include <mach/mach_time.h>

namespace jade {
class Live final : public LiveCore {
#ifdef JADE_LIVE_TEST
    friend struct LiveTest;
#endif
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
    Live() {
        mach_timebase_info_data_t clock{};
        mach_timebase_info(&clock);
        tickSeconds = 1.e-9 * double(clock.numer) / clock.denom;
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
        closeOutput();
    }
    void closeOutput() {
        if (output) {
            AudioOutputUnitStop(output);
            AudioUnitUninitialize(output);
            AudioComponentInstanceDispose(output);
            output = nullptr;
        }
    }
    // HALOutput selects only this instance's device. Never modify the system route.
    OSStatus open(bool muted = false, AudioDeviceID device = kAudioObjectUnknown) {
        closeOutput();
        AudioComponentDescription desc{kAudioUnitType_Output,
                                       device ? kAudioUnitSubType_HALOutput : kAudioUnitSubType_DefaultOutput,
                                       kAudioUnitManufacturer_Apple, 0, 0};
        auto component = AudioComponentFindNext(nullptr, &desc);
        if (!component)
            return kAudio_ParamError;
        OSStatus s = AudioComponentInstanceNew(component, &output);
        if (s)
            return s;
        if (device) {
            s = AudioUnitSetProperty(output, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global,
                                     0, &device, sizeof(device));
            if (s)
                return s;
        }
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
    void audio(float* l, float* r, int count) { renderBlock(l, r, count, mach_absolute_time()); }
};
} // namespace jade

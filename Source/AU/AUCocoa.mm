#import <AudioToolbox/AUCocoaUIView.h>
#import "Panel.h"
#include "AUDisplay.h"
#include "Controls.h"

namespace {
using namespace jade;
class Host final : public JadePanelHost {
    AudioUnit au;
    Display display;
    CFAbsoluteTime lastQuery = 0, lastRender = 0;

    AudioUnitParameter param(int i) const { return {au, AudioUnitParameterID(i), kAudioUnitScope_Global, 0}; }
    void poll() {
        const auto now = CFAbsoluteTimeGetCurrent();
        if (now >= lastQuery && now - lastQuery < .002)
            return;
        lastQuery = now;
        Display next;
        UInt32 size = sizeof(next);
        if (AudioUnitGetProperty(au, kDisplayProperty, kAudioUnitScope_Global, 0, &next, &size)) {
            next.art = int(get(Technique));
        }
        if (next.serial != display.serial)
            lastRender = now;
        display = next;
        if (now - lastRender > .25) {
            // Most hosts suspend a track when playback stops.
            display.note = -1;
            display.peak = 0;
            display.finger = -1;
            display.flow = 0;
        }
    }

  public:
    explicit Host(AudioUnit instance) : au(instance) {}
    float get(int i) override {
        if (i < 0 || i >= kParamCount)
            return 0;
        float value = kParams[i].initial;
        AudioUnitGetParameter(au, i, kAudioUnitScope_Global, 0, &value);
        return value;
    }
    float controller(int i) override {
        poll();
        return (display.active & (1u << i)) ? display.cc[i] : -1.f;
    }
    void set(int i, float value) override {
        if (i < 0 || i >= kParamCount)
            return;
        auto p = param(i);
        AUParameterSet(nullptr, nullptr, &p, bounded(i, value), 0);
        lastQuery = 0;
    }
    void gesture(int i, bool begin) override {
        if (i < 0 || i >= kParamCount)
            return;
        AudioUnitEvent event{};
        event.mEventType =
            begin ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
        event.mArgument.mParameter = param(i);
        AUEventListenerNotify(nullptr, nullptr, &event);
    }
    void midi(int status, int a, int b) override { MusicDeviceMIDIEvent(au, status, a, b, 0); }
    int note() override {
        poll();
        return display.note;
    }
    int art() override {
        poll();
        return display.art;
    }
    float meter() override {
        poll();
        return display.peak;
    }
    float finger() override {
        poll();
        return display.finger;
    }
    PlayingDetail detail() override {
        poll();
        return display.detail;
    }
    Playing performance() override {
        poll();
        return display.player;
    }
    float flow() override {
        poll();
        return display.flow;
    }
};
} // namespace

@interface JadeDiziR2AUViewFactory : NSObject <AUCocoaUIBase>
@end
@implementation JadeDiziR2AUViewFactory
- (unsigned)interfaceVersion {
    return 0;
}
- (NSString*)description {
    return @"Jade Dizi";
}
- (NSView*)uiViewForAudioUnit:(AudioUnit)unit withSize:(NSSize)preferred {
    (void)preferred;
    if (!unit)
        return nil;
    // Each view takes ownership of its own host adapter.
    return [[JadeDiziPanel alloc] initWithHost:new Host(unit)];
}
@end

AudioUnitCocoaViewInfo jade::cocoaViewInfo() {
    @autoreleasepool {
        Class factory = JadeDiziR2AUViewFactory.class;
        NSURL* url = [NSBundle bundleForClass:factory].bundleURL;
        return {(__bridge_retained CFURLRef)url, {(__bridge_retained CFStringRef)NSStringFromClass(factory)}};
    }
}

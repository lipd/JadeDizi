// Exercise exactly the bundle and Objective-C class names exposed to a DAW.
// No application window, system audio or installed plug-in is required.
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AUCocoaUIView.h>
#include "AUDisplay.h"
#import "LanguageChecks.h"
#include "Controls.h"
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>

#define REQUIRE(t)                                                                                           \
    do {                                                                                                     \
        if (!(t)) {                                                                                          \
            std::fprintf(stderr, "AU UI test line %d: %s\n", __LINE__, #t);                                  \
            std::exit(1);                                                                                    \
        }                                                                                                    \
    } while (0)

// Check the actual macOS menu labels, tags and actions without showing a modal menu.
@protocol JadeMenuTests
- (NSMenu*)soundMenuKeepingPipe:(BOOL)keep;
- (NSMenu*)pipeMenu;
- (NSRect)targetAtPoint:(NSPoint)p;
- (NSString*)soundName;
@end

void checkMenus(NSView<JadeMenuTests>* panel) {
    using namespace jade;
    auto field = [&](double x, double y) { return [panel targetAtPoint:NSMakePoint(x, y)]; };
    REQUIRE(NSMaxX(field(43, 180)) <= NSMinX(field(135, 180)));
    REQUIRE(NSMinX(field(241, 180)) >= NSMaxX(field(135, 180)));
    REQUIRE(NSMaxX(field(364, 32)) <= NSMinX(field(474, 32)));
    REQUIRE(NSMinX(field(584, 32)) >= NSMaxX(field(474, 32)));
    NSMenu* sounds = [panel soundMenuKeepingPipe:NO];
    REQUIRE(sounds.numberOfItems == kPresetCount);
    for (int i = 0; i < kPresetCount; i++) {
        NSMenuItem* item = [sounds itemAtIndex:i];
        REQUIRE(item.tag == i && item.target == panel);
        REQUIRE([item.attributedTitle.string containsString:@"\t"]);
        [sounds performActionForItemAtIndex:i];
        auto columns = [item.attributedTitle.string componentsSeparatedByString:@"\t"];
        REQUIRE(columns.count == 2 && [columns.lastObject length] > 0);
        REQUIRE([[panel soundName] isEqualToString:columns.firstObject]);
        REQUIRE([[[panel soundMenuKeepingPipe:NO] itemAtIndex:i] state] == NSControlStateValueOn);
    }
    auto menu = [panel pipeMenu];
    int n = 0;
    for (NSMenuItem* item in menu.itemArray) {
        if (item.isSeparatorItem)
            continue;
        REQUIRE(item.tag == kLowestPipe + n && item.target == panel);
        REQUIRE([item.attributedTitle.string containsString:@"\t"]);
        [menu performActionForItemAtIndex:[menu indexOfItem:item]];
        REQUIRE([[[panel pipeMenu] itemWithTag:item.tag] state] == NSControlStateValueOn);
        ++n;
    }
    REQUIRE(n == kPipeCount);
    [[panel soundMenuKeepingPipe:YES] performActionForItemAtIndex:0];
    REQUIRE([[[panel pipeMenu] itemWithTag:kHighestPipe] state] == NSControlStateValueOn);
    std::puts("PASS  menu targets, all 12 preset and 25 pipe menu actions, checkmarks and retained tuning");
}

// Deliver events only to this off-screen view. No system input is posted.
void checkControls(AudioUnit au, NSView* view) {
    auto mouse = [view](NSEventType type, CGFloat x, CGFloat y, NSEventModifierFlags flags = 0) {
        NSPoint p = [view convertPoint:NSMakePoint(x, y) toView:nil];
        return [NSEvent mouseEventWithType:type
                                  location:p
                             modifierFlags:flags
                                 timestamp:0
                              windowNumber:view.window.windowNumber
                                   context:nil
                               eventNumber:0
                                clickCount:1
                                  pressure:1];
    };
    UInt32 observed = 0;
    auto listen = [](void* user, void*, const AudioUnitEvent* event, UInt64, float) {
        *static_cast<UInt32*>(user) |= (1u << event->mEventType);
    };
    AUEventListenerRef listener = nullptr;
    REQUIRE(AUEventListenerCreate(listen, &observed, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode, .001f,
                                  .001f, &listener) == noErr);
    for (auto type : {kAudioUnitEvent_BeginParameterChangeGesture, kAudioUnitEvent_ParameterValueChange,
                      kAudioUnitEvent_EndParameterChangeGesture}) {
        AudioUnitEvent e{};
        e.mEventType = type;
        e.mArgument.mParameter = {au, jade::Breath, kAudioUnitScope_Global, 0};
        REQUIRE(AUEventListenerAddEventType(listener, nullptr, &e) == noErr);
    }
    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 57, 280)];
    [view mouseDragged:mouse(NSEventTypeLeftMouseDragged, 57, 260)];
    [view mouseUp:mouse(NSEventTypeLeftMouseUp, 57, 260)];
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, .05, false);
    REQUIRE(AUListenerDispose(listener) == noErr);
    float value = 0;
    REQUIRE(AudioUnitGetParameter(au, jade::Breath, kAudioUnitScope_Global, 0, &value) == noErr);
    REQUIRE(value > jade::kParams[jade::Breath].initial);
    REQUIRE((observed & 7) == 7);
    // An external CC has moved the dimo control away from the stored
    // program. A drag begins at the audible position without a jump.
    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 112, 280)];
    REQUIRE(AudioUnitGetParameter(au, jade::Dimo, kAudioUnitScope_Global, 0, &value) == noErr);
    REQUIRE(std::abs(value - 102.f / 127) < .0001);
    [view mouseDragged:mouse(NSEventTypeLeftMouseDragged, 112, 295.5)];
    [view mouseUp:mouse(NSEventTypeLeftMouseUp, 112, 295.5)];
    REQUIRE(AudioUnitGetParameter(au, jade::Dimo, kAudioUnitScope_Global, 0, &value) == noErr);
    REQUIRE(std::abs(value - (102.f / 127 - .10)) < .0001);
    std::puts("PASS  live CC visualization, stored parameter retained, continuous takeover");
    REQUIRE(AudioUnitReset(au, kAudioUnitScope_Global, 0) == noErr);
    auto renderNote = [au](int sampleTime) {
        AudioTimeStamp ts{};
        ts.mFlags = kAudioTimeStampSampleTimeValid;
        ts.mSampleTime = sampleTime;
        struct {
            UInt32 count;
            AudioBuffer buffers[2];
        } list{2, {{1, 0, nullptr}, {1, 0, nullptr}}};
        REQUIRE(AudioUnitRender(au, nullptr, &ts, 0, 512, reinterpret_cast<AudioBufferList*>(&list)) ==
                noErr);
        jade::Display display;
        UInt32 n = sizeof(display);
        REQUIRE(AudioUnitGetProperty(au, jade::kDisplayProperty, kAudioUnitScope_Global, 0, &display, &n) ==
                noErr);
        return display.note;
    };
    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 330, 574)];
    REQUIRE(renderNote(0) == 72);
    [view mouseDragged:mouse(NSEventTypeLeftMouseDragged, 371, 574)];
    REQUIRE(renderNote(512) == 74);
    [view mouseUp:mouse(NSEventTypeLeftMouseUp, 371, 574)];
    REQUIRE(renderNote(1024) == -1);
    std::puts("PASS  mouse gesture begin/change/end, piano press, slide, release");
    using namespace jade;
    auto clickAt = [&](int x, int y) {
        [view mouseDown:mouse(NSEventTypeLeftMouseDown, x, y)];
        [view mouseUp:mouse(NSEventTypeLeftMouseUp, x, y)];
    };
    int block = 3;
    auto poseSnapshot = [&]() {
        renderNote(512 * block++);
        Display d{};
        UInt32 count = sizeof(d);
        REQUIRE(AudioUnitGetProperty(au, kDisplayProperty, kAudioUnitScope_Global, 0, &d, &count) == noErr);
        return d.detail;
    };
    clickAt(874, 179);
    PlayingDetail current;
    REQUIRE(!(current != poseSnapshot()));
    clickAt(870, 245);
    auto soft = poseSnapshot();
    REQUIRE(soft.value[0] == 47 && soft.value[2] == 31 && soft.value[3] == 76 && soft.value[7] == 60 &&
            soft.value[8] == 43 && soft.value[1] == 26 && soft.value[4] == 74 && soft.value[5] == 47);
    clickAt(870, 280);
    auto bright = poseSnapshot();
    REQUIRE(bright.value[0] == 70 && bright.value[2] == 80 && bright.value[3] == 59 &&
            bright.value[7] == 77 && bright.value[8] == 34 && bright.value[1] == 42 &&
            bright.value[4] == 111 && bright.value[5] == 101);
    clickAt(870, 315);
    REQUIRE(!(poseSnapshot() != current));
    for (int i = 0; i < detailCount; ++i) {
        double x = 55 + i * 64.4 + (i >= 8 ? 12 : 0);
        [view mouseDown:mouse(NSEventTypeLeftMouseDown, x, 280)];
        [view mouseDragged:mouse(NSEventTypeLeftMouseDragged, x, 249)];
        [view mouseUp:mouse(NSEventTypeLeftMouseUp, x, 249)];
        current.value[i] += 25;
        REQUIRE(!(current != poseSnapshot()));
    }
    for (int j = 0; j < detailCount; ++j) {
        REQUIRE(MusicDeviceMIDIEvent(au, 0xb0, detailCC[j], 11 + j, 0) == noErr);
        current.value[j] = 11 + j;
    }
    REQUIRE(!(current != poseSnapshot()));
    REQUIRE(MusicDeviceMIDIEvent(au, 0xb0, 121, 0, 0) == noErr);
    REQUIRE(!(PlayingDetail{} != poseSnapshot()));
    clickAt(874, 179);
    std::puts("PASS  12 performance controls in both directions, 2 detail profiles, local and MIDI reset");
    REQUIRE(AudioUnitReset(au, kAudioUnitScope_Global, 0) == noErr);
    constexpr int buttons[] = {Normal,    Trill,     Turn,        BreathWave, Tap,          Chop,
                               Flutter,   Detached,  LinkSlide,   TailNote,   DoubleTongue, TripleTongue,
                               HalfTrill, WideTrill, ShortTurn,   FingerWave, Grace,        RearFlutter,
                               Scoop,     Fall,      ReturnSlide, RunUp,      RunDown,      Overblow};
    static_assert(sizeof(buttons) / sizeof(int) == ArtCount);
    auto selected = [&](int expected) {
        float actual = -1;
        REQUIRE(AudioUnitGetParameter(au, Technique, kAudioUnitScope_Global, 0, &actual) == noErr);
        REQUIRE(int(actual) == expected);
    };
    for (int index = 0; index < ArtCount; ++index) {
        double x = 56. + (index % 12) * 75.5, y = 382. + (index / 12) * 54.;
        [view mouseDown:mouse(NSEventTypeLeftMouseDown, x, y)];
        [view mouseUp:mouse(NSEventTypeLeftMouseUp, x, y)];
        selected(buttons[index]);
    }
    for (int index = 0; index < 12; ++index) {
        auto c = [@"1234567890-=" substringWithRange:NSMakeRange(index, 1)];
        auto ev = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                   location:NSZeroPoint
                              modifierFlags:0
                                  timestamp:0
                               windowNumber:view.window.windowNumber
                                    context:nil
                                 characters:c
                charactersIgnoringModifiers:c
                                  isARepeat:NO
                                    keyCode:18 + index];
        [view keyDown:ev];
        selected(buttons[index]);
    }
    std::puts("PASS  all 24 technique buttons and 12 performance shortcuts");
    auto getArt = [&]() {
        jade::Display disp;
        UInt32 count = sizeof(disp);
        REQUIRE(AudioUnitGetProperty(au, jade::kDisplayProperty, kAudioUnitScope_Global, 0, &disp, &count) ==
                noErr);
        return disp.art;
    };
    auto keyInput = [&](NSEventType type, NSString* c, NSEventModifierFlags mods, unsigned short code) {
        auto ev = [NSEvent keyEventWithType:type
                                   location:NSZeroPoint
                              modifierFlags:mods
                                  timestamp:0
                               windowNumber:view.window.windowNumber
                                    context:nil
                                 characters:c
                charactersIgnoringModifiers:c
                                  isARepeat:NO
                                    keyCode:code];
        if (type == NSEventTypeKeyDown)
            [view keyDown:ev];
        else
            [view keyUp:ev];
    };
    keyInput(NSEventTypeKeyDown, @"1", 0, 18);
    keyInput(NSEventTypeKeyDown, @"a", 0, 0);
    auto n0 = renderNote(1536);
    REQUIRE(n0 >= kMinNote && getArt() == Normal);
    keyInput(NSEventTypeKeyDown, @"7", NSEventModifierFlagOption, 26);
    REQUIRE(renderNote(2048) == n0 && getArt() == Flutter);
    selected(Normal);
    auto pt = [view convertPoint:NSMakePoint(56. + 75.5, 382.) toView:nil];
    [view mouseDown:[NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                       location:pt
                                  modifierFlags:NSEventModifierFlagOption
                                      timestamp:0
                                   windowNumber:view.window.windowNumber
                                        context:nil
                                    eventNumber:0
                                     clickCount:1
                                       pressure:1]];
    REQUIRE(renderNote(2560) == n0 && getArt() == Trill);
    selected(Normal);
    keyInput(NSEventTypeKeyUp, @"a", 0, 0);
    REQUIRE(renderNote(3072) == -1 && getArt() == Normal);
    std::puts("PASS  Option-number and Option-click on a sustained note preserve the base style");
    for (int i = 0; i < 3; i++)
        keyInput(NSEventTypeKeyDown, @"z", 0, 6);
    int frame = 3584;
    const NSString* letters = @"awsedftgyhujkolp;";
    for (int octave = 48; octave <= 96; octave += 12) {
        for (int i = 0; i < 17 && octave + i <= kMaxNote; i++) {
            NSString* name = [letters substringWithRange:NSMakeRange(i, 1)];
            keyInput(NSEventTypeKeyDown, name, 0, i + 30);
            REQUIRE(renderNote(frame) == octave + i);
            keyInput(NSEventTypeKeyUp, name, 0, i + 30);
            REQUIRE(renderNote(frame + 512) == -1);
            frame += 1024;
        }
        int x = octave == 48 ? 38 : octave >= 84 ? 909 : 330;
        [view mouseDown:mouse(NSEventTypeLeftMouseDown, x, 574)];
        REQUIRE(renderNote(frame) == (octave == 48 ? 48 : octave == 96 ? 108 : octave == 84 ? 100 : 72));
        [view mouseUp:mouse(NSEventTypeLeftMouseUp, x, 574)];
        REQUIRE(renderNote(frame + 512) == -1);
        frame += 1024;
        keyInput(NSEventTypeKeyDown, @"x", 0, 7);
    }
    keyInput(NSEventTypeKeyDown, @"z", 0, 6);
    std::puts("PASS  mouse and QWERTY octaves, entire MIDI 48 to 108 range");
    // Select every tuning with the actual panel arrows, including both stops.
    for (int i = 0; i < kPipeCount; ++i)
        clickAt(43, 180);
    keyInput(NSEventTypeKeyDown, @".", 0, 47);
    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 743, 118)];
    REQUIRE(renderNote(frame) == kLowestPipe + 1);
    [view mouseUp:mouse(NSEventTypeLeftMouseUp, 743, 118)];
    REQUIRE(renderNote(frame + 512) == -1);
    frame += 1024;
    keyInput(NSEventTypeKeyDown, @",", 0, 43);
    for (int base = kLowestPipe; base <= kHighestPipe; ++base) {
        clickAt(350, 180);
        keyInput(NSEventTypeKeyDown, @"a", 0, 0);
        REQUIRE(renderNote(frame) == 12 * ((base + 5) / 12));
        keyInput(NSEventTypeKeyUp, @"a", 0, 0);
        REQUIRE(renderNote(frame + 512) == -1);
        frame += 1024;
        [view mouseDown:mouse(NSEventTypeLeftMouseDown, 743, 118)];
        REQUIRE(renderNote(frame) == base);
        [view mouseUp:mouse(NSEventTypeLeftMouseUp, 743, 118)];
        REQUIRE(renderNote(frame + 512) == -1);
        frame += 1024;
        clickAt(241, 180);
    }
    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 592, 33, NSEventModifierFlagOption)];
    [view mouseUp:mouse(NSEventTypeLeftMouseUp, 592, 33, NSEventModifierFlagOption)];
    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 586, 118)];
    REQUIRE(renderNote(frame) == kHighestPipe + 5);
    [view mouseUp:mouse(NSEventTypeLeftMouseUp, 586, 118)];
    REQUIRE(renderNote(frame + 512) == -1);
    std::puts("PASS  25 pipe tunings, range focus, closed note, stops and Option-preset with third hole");
    for (NSString* code in jade::ui::languages()) {
        REQUIRE(checkLanguage(view, code));
        checkMenus((NSView<JadeMenuTests>*)view);
    }
}

int main(int argc, const char** argv) {
    @autoreleasepool {
        REQUIRE(argc == 2);
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
        void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
        REQUIRE(lib);
        auto fn = reinterpret_cast<AudioComponentFactoryFunction>(dlsym(lib, "JadeDiziFactory"));
        REQUIRE(fn);
        AudioComponentDescription desc{'aumu', 'JdR2', 'Jade', kAudioComponentFlag_SandboxSafe, 0};
        auto component = AudioComponentRegister(&desc, CFSTR("Jade: Jade Dizi"), 65536, fn);
        REQUIRE(component);
        AudioUnit au = nullptr;
        REQUIRE(AudioComponentInstanceNew(component, &au) == noErr);
        REQUIRE(AudioUnitInitialize(au) == noErr);
        @autoreleasepool {
            UInt32 size = 0;
            REQUIRE(AudioUnitGetPropertyInfo(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &size,
                                             nullptr) == noErr &&
                    size == sizeof(AudioUnitCocoaViewInfo));
            AudioUnitCocoaViewInfo info{};
            REQUIRE(AudioUnitGetProperty(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info,
                                         &size) == noErr);
            NSURL* url = CFBridgingRelease(info.mCocoaAUViewBundleLocation);
            NSString* className = CFBridgingRelease(info.mCocoaAUViewClass[0]);
            REQUIRE([url.pathExtension isEqualToString:@"component"]);
            NSBundle* bundle = [NSBundle bundleWithURL:url];
            REQUIRE(bundle && [bundle load]);
            Class cls = [bundle classNamed:className];
            REQUIRE(cls && [cls conformsToProtocol:@protocol(AUCocoaUIBase)]);
            id<AUCocoaUIBase> factory = [[cls alloc] init];
            REQUIRE(factory.interfaceVersion == 0);
            NSView* view = [factory uiViewForAudioUnit:au withSize:NSMakeSize(800, 500)];
            REQUIRE(view && view.bounds.size.width > 0 && view.bounds.size.height > 0);
            REQUIRE(MusicDeviceMIDIEvent(au, 0x90, 24 + jade::Trill, 100, 0) == noErr);
            REQUIRE(MusicDeviceMIDIEvent(au, 0xb0, 74, 102, 0) == noErr);
            REQUIRE(MusicDeviceMIDIEvent(au, 0x90, 74, 100, 0) == noErr);
            AudioTimeStamp ts{};
            ts.mFlags = kAudioTimeStampSampleTimeValid;
            struct {
                UInt32 count;
                AudioBuffer buffers[2];
            } list{2, {{1, 0, nullptr}, {1, 0, nullptr}}};
            REQUIRE(AudioUnitRender(au, nullptr, &ts, 0, 4096, reinterpret_cast<AudioBufferList*>(&list)) ==
                    noErr);
            jade::Display display;
            size = sizeof(display);
            REQUIRE(AudioUnitGetProperty(au, jade::kDisplayProperty, kAudioUnitScope_Global, 0, &display,
                                         &size) == noErr);
            REQUIRE(display.note == 74 && display.art == jade::Trill && display.peak > 0 &&
                    display.peak <= 1);
            REQUIRE(display.flow > .05f && display.flow <= 1.f);
            REQUIRE(display.finger > 74.6f && display.finger < 76.3f);
            REQUIRE(display.active == (1u << jade::Dimo) && display.cc[jade::Dimo] == float(102. / 127.));
            float saved = 0;
            REQUIRE(AudioUnitGetParameter(au, jade::Dimo, kAudioUnitScope_Global, 0, &saved) == noErr);
            REQUIRE(saved == jade::kParams[jade::Dimo].initial);
            NSWindow* window = [[NSWindow alloc] initWithContentRect:view.bounds
                                                           styleMask:NSWindowStyleMaskBorderless
                                                             backing:NSBackingStoreBuffered
                                                               defer:NO];
            [NSThread sleepForTimeInterval:.004];
            window.contentView = view;
            REQUIRE([jade::ui::systemLanguage(@[@"fr-FR", @"ko-KR"]) isEqual:@"ko"]);
            REQUIRE([jade::ui::systemLanguage(@[@"zh-Hant-TW"]) isEqual:@"zh-Hans"]);
            REQUIRE([jade::ui::systemLanguage(@[@"ja-JP"]) isEqual:@"ja"]);
            REQUIRE([jade::ui::systemLanguage(@[@"de-DE"]) isEqual:@"en"]);
            REQUIRE(checkLanguage(view, @"auto"));
            for (NSString* code in jade::ui::languages()) {
                REQUIRE(checkLanguage(view, code));
                REQUIRE(snapshot(view, [NSString stringWithFormat:@"Build/Panel-%@.png", code]));
                float value = 0;
                REQUIRE(AudioUnitGetParameter(au, jade::Dimo, kAudioUnitScope_Global, 0, &value) == noErr);
                REQUIRE(value == saved);
            }
            REQUIRE(checkLanguage(view, @"zh-Hans"));
            REQUIRE(snapshot(view, @"Build/Panel.png"));
            std::puts("PASS  AU language actions, system fallback, stored parameters and four snapshots");
            checkControls(au, view);
            window.contentView = nil;
            std::printf("PASS  Cocoa view %s, %.0f x %.0f, note %d, art %d, peak %.3f\n",
                        className.UTF8String, view.bounds.size.width, view.bounds.size.height,
                        int(display.note), int(display.art), display.peak);
        }
        REQUIRE(AudioUnitUninitialize(au) == noErr);
        REQUIRE(AudioComponentInstanceDispose(au) == noErr);
    }
}

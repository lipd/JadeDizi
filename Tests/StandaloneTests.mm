// Link the same controller and views as the app. Only this executable can drive synthetic input.
#import "App.h"
#import "LanguageChecks.h"
#include "Audition.h"
#include <iostream>

using namespace jade;
using namespace jade::studio;

@interface JadeDiziPanel (TestTuning)
- (int)pipeBase;
@end

@interface JadeTestApp : JadeApp
@property(nonatomic, copy) NSString* capturePath;
@end

@implementation JadeTestApp
- (OSStatus)openAudio {
    _live->monitorOnly = true;
    OSStatus result = [super openAudio];
    if (result)
        std::exit(6);
    _live->start(&_items[_index].seq);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 1600 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        auto& io = *self->_live;
        bool ok = self->_window.visible && io.isPlaying && io.monitored > io.rate * .5 &&
                  io.monitorPeak > .05f && snapshot(self->_window.contentView, self.capturePath);
        std::cout << "Muted Core Audio: " << io.monitored.load() << " frames at " << io.rate << " Hz, peak "
                  << io.monitorPeak.load() << std::endl;
        io.close();
        std::exit(ok ? 0 : 6);
    });
    return result;
}
- (BOOL)checkLanguages:(NSString*)file {
    auto settings = _live->params;
    auto selected = _index;
    auto start = _base;
    auto markers = _cues;
    auto previous = _panel.languageCode;
    NSDictionary* play = @{@"zh-Hans" : @"播放", @"en" : @"Play", @"ja" : @"再生", @"ko" : @"재생"};
    for (NSString* code in jade::ui::languages()) {
        if (!checkLanguage(_panel, code) || ![_play.title isEqual:play[code]] ||
            ![[_songs itemAtIndex:0].title isEqual:[self tr:@"tone.qudi"]] ||
            ![[_source itemAtIndex:0].title isEqual:[self tr:@"transport.midiOff"]] ||
            ![_export.title isEqual:[self tr:@"transport.export"]] || _live->params != settings ||
            _index != selected || _base != start || _cues != markers)
            return NO;
        NSString* name = [NSString stringWithFormat:@"%@-%@.png", file.stringByDeletingPathExtension, code];
        if (!snapshot(_window.contentView, name))
            return NO;
    }
    _panel.languageCode = previous;
    return YES;
}
- (int)test:(NSString*)file {
    [self buildWindow];
    if (_items.size() != std::size(kTones) || size_t(_songs.numberOfItems) != _items.size())
        return 31;
    for (size_t i = 0; i < _items.size(); ++i) {
        const auto& tone = _items[i];
        const auto attacks = std::count_if(tone.seq.begin(), tone.seq.end(), [](const Event& e) {
            return e.status == 0x90 && e.data1 >= kMinNote && e.data2 != 0;
        });
        if (attacks != 1 ||
            ![[_songs itemAtIndex:i].title isEqual:[self tr:[NSString stringWithUTF8String:kTones[i].key]]] ||
            tone.map)
            return 32;
        [_songs selectItemAtIndex:i];
        [self selectSong:nil];
        if (!tone.patch || _live->params[Air] != 0.f || _live->params[Dimo] != (*tone.patch)[Dimo])
            return 35;
        if (_panel.pipeBase != baseNote(int(_live->params[Body]), int(_live->params[PipeShift])))
            return 56;
        if (!_strip.hidden || !_section.hidden || NSMinY(_panel.frame) != kTransportHeight ||
            _cues.size() != 1 || _cues.front() != 0. || _section.numberOfItems != 1)
            return 33;
        auto menu = [_panel soundMenuKeepingPipe:NO];
        if (menu.numberOfItems != kPresetCount ||
            [menu itemAtIndex:kTones[i].preset].state != NSControlStateValueOn)
            return 46;
        [menu performActionForItemAtIndex:1];
        auto changed = [_panel soundMenuKeepingPipe:NO];
        if ([changed itemAtIndex:1].state != NSControlStateValueOn ||
            changed.itemArray.lastObject.tag != kPresetCount ||
            changed.itemArray.lastObject.state != NSControlStateValueOff)
            return 47;
        [changed performActionForItemAtIndex:changed.numberOfItems - 1];
        if (_live->params != *tone.patch || [_panel soundMenuKeepingPipe:NO].numberOfItems != kPresetCount)
            return 48;
    }
    std::cout << "PASS  audition menu checkmarks, standalone preset selection and restore\n";
    // Exercise the exact file-import path without opening a modal picker in CI.
    MidiMap map;
    map.division = 480;
    map.end = 1920;
    Settings patch = tonePatch(6);
    patch[PipeShift] = 5;
    auto fm = NSFileManager.defaultManager;
    for (int markers = 0; markers <= 2; ++markers) {
        NSURL* url = [fm.temporaryDirectory
            URLByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingPathExtension:@"mid"]];
        std::string error;
        if (!saveMidi(url.fileSystemRepresentation, testTone(6), error, markers ? patch.data() : nullptr,
                      &map))
            return 40;
        NSString* issue = [self importMidi:url channel:0];
        if (![fm removeItemAtURL:url error:nullptr] || issue)
            return 41;
        if (_strip.hidden || _section.hidden != (markers < 2) || NSMinY(_panel.frame) != kTimelineHeight ||
            NSWidth(_strip.frame) != (markers < 2 ? 903 : 674))
            return 42;
        if (!markers && (![_panel.soundName isEqual:[self tr:@"sound.custom"]] || _live->params[Body] != 1))
            return 44;
        if (markers && (![_panel.soundName isEqual:[self tr:@"sound.file"]] || _live->params != patch))
            return 45;
        auto saved = _live->params;
        NSString* name = [_songs.titleOfSelectedItem copy];
        auto markersBefore = _cues;
        _panel.languageCode = @"ja";
        if (![_songs.titleOfSelectedItem isEqual:name] || _live->params != saved || _cues != markersBefore)
            return 51;
        _panel.languageCode = @"auto";
        [_songs removeItemAtIndex:_index];
        _items.pop_back();
        if (markers < 2)
            map.messages.push_back(
                {std::uint64_t(480 * markers), 6, .5 * markers, {std::uint8_t('A' + markers)}});
    }
    [_songs selectItemAtIndex:0];
    [self selectSong:nil];
    if (!_strip.hidden || !_section.hidden || NSMinY(_panel.frame) != kTransportHeight)
        return 43;
    std::cout << "PASS  Single tones, MIDI file import, inherited sound, pipe restore and 0/1/2 labels\n";
    OSStatus s = _live->open(true);
    std::cout << "Default output initialized (muted): " << s << " @ " << _live->rate << " Hz\n";
    if (s)
        return 2;
    [self menuNeedsUpdate:_outputs];
    if (!_outputs.numberOfItems || _outputs.itemArray.firstObject.tag != kAudioObjectUnknown)
        return 61;
    AudioObjectPropertyAddress prop{kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal,
                                    kAudioObjectPropertyElementMain};
    AudioDeviceID current = 0;
    UInt32 bytes = sizeof(current);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &prop, 0, nullptr, &bytes, &current) ||
        !current || ![_outputs itemWithTag:current] || _live->open(true, current) || _live->open(true))
        return 62;
    std::cout << "PASS  enumerate output devices, open current endpoint via HAL and return to default (muted)\n";
    float l[256]{}, r[256]{};
    _ready = YES;
    [self updateUI];
    if (![self checkLanguages:file])
        return 54;
    std::cout << "PASS  Standalone panel, transport and menus in all four languages\n";
    [_panel keyDown:[NSEvent keyEventWithType:NSEventTypeKeyDown
                                           location:NSZeroPoint
                                      modifierFlags:0
                                          timestamp:0
                                       windowNumber:0
                                            context:nil
                                         characters:@" "
                        charactersIgnoringModifiers:@" "
                                          isARepeat:NO
                                            keyCode:49]];
    for (int k = 0; k < 40; k++)
        _live->audio(l, r, 256);
    if (!_live->isPreview || _live->note < 0 || _live->peak < .015f)
        return 7;
    _live->midi(0x90, 74, 93);
    _live->audio(l, r, 256);
    if (_live->isPreview || _live->note != 74)
        return 8;
    _panel.languageCode = @"ko";
    _live->audio(l, r, 256);
    if (_live->note != 74)
        return 53;
    _live->midi(0x80, 74, 0);
    _live->audio(l, r, 256);
    std::cout << "PASS  Space audition and live keyboard takeover\n";
    auto click = [&](NSEventType type, double x, double y, int count, NSEventModifierFlags flags) {
        NSPoint pt = [_panel convertPoint:NSMakePoint(x, y) toView:nil];
        return [NSEvent mouseEventWithType:type
                                  location:pt
                             modifierFlags:flags
                                 timestamp:0
                              windowNumber:_window.windowNumber
                                   context:nil
                               eventNumber:0
                                clickCount:count
                                  pressure:1.0];
    };
    for (NSString* code in jade::ui::languages()) {
        _panel.languageCode = code;
        [_panel mouseDown:click(NSEventTypeLeftMouseDown, 872, 179, 1, 0)];
        NSString* name =
            [NSString stringWithFormat:@"%@-Details-%@.png", file.stringByDeletingPathExtension, code];
        if (!snapshot(_window.contentView, name))
            return 55;
        [_panel mouseDown:click(NSEventTypeLeftMouseDown, 872, 179, 1, 0)];
    }
    [_panel mouseDown:click(NSEventTypeLeftMouseDown, 56 + 75.5, 382, 2, 0)];
    [_panel mouseUp:click(NSEventTypeLeftMouseUp, 56 + 75.5, 382, 2, 0)];
    for (int k = 0; k < 30; k++)
        _live->audio(l, r, 256);
    if (!_live->isPreview || _live->note < 0 || _live->art != Trill)
        return 9;
    _live->control(Technique, Normal);
    _live->audio(l, r, 256);
    _live->record(true);
    auto soft = [&](NSEventType type) {
        return [NSEvent keyEventWithType:type
                                location:NSZeroPoint
                           modifierFlags:NSEventModifierFlagOption
                               timestamp:0
                            windowNumber:_window.windowNumber
                                 context:nil
                              characters:@"a"
             charactersIgnoringModifiers:@"a"
                               isARepeat:NO
                                 keyCode:0];
    };
    [_panel keyDown:soft(NSEventTypeKeyDown)];
    _live->audio(l, r, 256);
    [_panel keyUp:soft(NSEventTypeKeyUp)];
    _live->audio(l, r, 256);
    [_panel mouseDown:click(NSEventTypeLeftMouseDown, 330, 574, 1, NSEventModifierFlagOption)];
    _live->audio(l, r, 256);
    for (double x : {448., 212.}) {
        [_panel mouseDragged:click(NSEventTypeLeftMouseDragged, x, 574, 1, NSEventModifierFlagOption)];
        _live->audio(l, r, 256);
        if (_live->note != 72)
            return 10;
    }
    [_panel mouseUp:click(NSEventTypeLeftMouseUp, 212, 574, 1, 0)];
    _live->record(false);
    _live->audio(l, r, 256);
    Sequence manual;
    _live->update(manual);
    int extremes = 0;
    bool piano = false;
    for (auto& e : manual) {
        if (e.status == 0x90 && e.data1 == 72 && e.data2 == 64)
            piano = true;
        if (e.status == 0xe0) {
            const int values[] = {16383, 0, 8192};
            if (extremes >= 3 || e.data1 + 128 * e.data2 != values[extremes++])
                return 11;
        }
    }
    if (_live->note >= 0 || extremes != 3 || !piano)
        return 12;
    std::cout << "PASS  Double-click audition, soft keystroke, recorded pitch wheel and recenter\n";
    // Play both pads over a sustained note. Restore the caller's MIDI
    // values, including the starting roll rate, on mouse-up and focus loss.
    _live->start(nullptr);
    _live->midi(0xb0, 13, 55);
    _live->midi(0xb0, 31, 42);
    _live->record(true);
    _live->midi(0x90, 74, 97);
    _live->audio(l, r, 256);
    [_panel mouseDown:click(NSEventTypeLeftMouseDown, 545, 181, 1, 0)];
    _live->audio(l, r, 256);
    if (_live->player.load().jet != 117)
        return 17;
    [_panel mouseUp:click(NSEventTypeLeftMouseUp, 545, 181, 1, 0)];
    _live->audio(l, r, 256);
    if (_live->player.load().jet != 55)
        return 18;
    [_panel mouseDown:click(NSEventTypeLeftMouseDown, 666, 180, 1, 0)];
    [_panel mouseDragged:click(NSEventTypeLeftMouseDragged, 687, 130, 1, 0)];
    _live->audio(l, r, 256);
    if (_live->player.load().roll != 116 || _live->player.load().speed != 83)
        return 19;
    [_panel mouseUp:click(NSEventTypeLeftMouseUp, 687, 130, 1, 0)];
    _live->audio(l, r, 256);
    if (_live->player.load().roll || _live->player.load().speed != 42)
        return 20;
    [_panel mouseDown:click(NSEventTypeLeftMouseDown, 694, 181, 1, NSEventModifierFlagOption)];
    _live->audio(l, r, 256);
    if (_live->player.load().dorsal != 127)
        return 21;
    [_panel releaseKeys];
    _live->midi(0x80, 74, 55);
    _live->record(false);
    _live->audio(l, r, 256);
    Sequence touches;
    _live->update(touches);
    if (_live->player.load().dorsal || touches.size() < 15)
        return 22;
    std::cout << "PASS  Jet bias, flutter and dorsal pads, rate drag and focus release\n";
    auto choice = [self venueChooser];
    if (choice.numberOfItems != 3 || choice.indexOfSelectedItem != 0)
        return 29;
    [choice selectItemAtIndex:2];
    if (static_cast<Venue>(choice.indexOfSelectedItem) != Venue::Hall)
        return 30;
    std::cout << "PASS  WAV choice defaults to current sound, chamber / hall opt-in only\n";
    // Exercise the two single-note shortcuts through AppKit.
    for (int i : {1, 0}) {
        NSString* key = i ? @"2" : @"1";
        auto shortcut = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                         location:NSZeroPoint
                                    modifierFlags:NSEventModifierFlagCommand
                                        timestamp:0
                                     windowNumber:0
                                          context:nil
                                       characters:key
                      charactersIgnoringModifiers:key
                                        isARepeat:NO
                                          keyCode:i ? 19 : 18];
        if (![NSApp.mainMenu performKeyEquivalent:shortcut])
            return 37;
        auto parameters = _live->params;
        _panel.languageCode = i ? @"ko" : @"en";
        if (_live->params != parameters)
            return 52;
        _live->audio(l, r, 256);
        if (_index != i || _index != _songs.indexOfSelectedItem || _base != 0 || !_live->isPlaying ||
            _live->isPreview)
            return 38;
    }
    [self toggle:nil];
    _live->audio(l, r, 256);
    if (_live->isPlaying)
        return 39;
    std::cout << "PASS  Single-note shortcuts and stop\n";
    [_songs selectItemAtIndex:0];
    [self selectSong:nil];
    _live->start(&_items[0].seq);
    double peak = 0;
    for (int i = 0; i < 200; i++) {
        _live->audio(l, r, 256);
        peak = std::max(peak, double(_live->peak.load()));
    }
    if (peak <= .02 || peak > 1 || !_live->isPlaying)
        return 3;
    _live->start(nullptr);
    _live->record(true);
    _live->midi(0x90, 72, 90);
    for (int i = 0; i < 120; i++)
        _live->audio(l, r, 256);
    _live->midi(0x80, 72, 0);
    _live->record(false);
    _live->audio(l, r, 256);
    _live->update(_take);
    if (_live->isPlaying || !_live->recordDone || _take.size() != 6 || _take[3].seconds <= .05)
        return 4;
    [self updateUI];
    if (!snapshot(_window.contentView, file))
        return 5;
    _live->close();
    std::cout << "PASS  Playback, MIDI capture and release, peak " << peak << "\n";
    return 0;
}
@end

int main(int argc, const char* argv[]) {
    if (argc != 3)
        return 1;
    @autoreleasepool {
        [NSApplication sharedApplication];
        __attribute__((objc_precise_lifetime)) JadeTestApp* app = [JadeTestApp new];
        NSApp.delegate = app;
        app.capturePath = [NSString stringWithUTF8String:argv[2]];
        if (std::string(argv[1]) == "--test") {
            [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
            return [app test:app.capturePath];
        }
        if (std::string(argv[1]) != "--verify")
            return 1;
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp run];
    }
    return 0;
}

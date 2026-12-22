#import "App.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import "Drawing.h"
#include "Audition.h"
#include <iterator>

using namespace jade;
using namespace jade::studio;

namespace {
NSString* const kLanguagePreference = @"JadeDiziLanguage";
bool playable(const Sequence& events) {
    return std::any_of(events.begin(), events.end(), [](const Event& e) {
        return (e.status & 240) == 144 && e.data1 >= kMinNote && e.data1 <= kMaxNote && e.data2 > 0;
    });
}
void message(NSWindow* w, NSString* title, NSString* body) {
    NSAlert* alert = [NSAlert new];
    alert.messageText = title;
    alert.informativeText = body;
    [alert beginSheetModalForWindow:w completionHandler:nil];
}
NSString* text(const std::string& s) {
    return [NSString stringWithUTF8String:s.c_str()];
}
NSString* clockString(double t) {
    return [NSString stringWithFormat:@"%02d:%02d", int(t) / 60, int(t) % 60];
}
NSColor* colour(double r, double g, double b) {
    return [NSColor colorWithSRGBRed:r / 255 green:g / 255 blue:b / 255 alpha:1];
}
void menuItem(NSMenu* m, NSString* name, SEL action, NSString* key, id target) {
    NSMenuItem* it = [m addItemWithTitle:name action:action keyEquivalent:key];
    it.target = target;
}
} // namespace

@implementation JadeApp
- (NSString*)tr:(NSString*)key {
    return [_panel localized:key];
}
- (NSString*)toneName:(size_t)i {
    return [self tr:text(kTones[i].key)];
}
- (void)refreshLanguage {
    // Keep the current patch, held keys, recording, transport, and user file names untouched.
    [self menus];
    for (size_t i = 0; i < std::size(kTones); ++i)
        [_songs itemAtIndex:i].title = [self toneName:i];
    [_source itemAtIndex:0].title = [self tr:@"transport.midiOff"];
    _songs.needsDisplay = _source.needsDisplay = YES;
    _open.title = [self tr:@"transport.import"];
    _export.title = [self tr:_saving ? @"transport.saving" : @"transport.export"];
    _section.toolTip = [self tr:@"transport.sectionTip"];
    [_section setAccessibilityLabel:[self tr:@"transport.section"]];
    [_songs setAccessibilityLabel:[self tr:@"transport.song"]];
    _strip.toolTip = [self tr:@"transport.timeline"];
    auto selected = _section.indexOfSelectedItem;
    [self rebuildSections];
    if (selected >= 0 && selected < _section.numberOfItems)
        [_section selectItemAtIndex:selected];
    [self updateTransport];
}
- (void)menus {
    NSMenu* main = [NSMenu new];
    auto submenu = ^(NSString* name) {
        NSMenuItem* parent = [main addItemWithTitle:name action:nil keyEquivalent:@""];
        NSMenu* sub = [[NSMenu alloc] initWithTitle:name];
        parent.submenu = sub;
        return sub;
    };
    NSMenu* app = submenu([self tr:@"app"]);
    menuItem(app, [self tr:@"app.about"], @selector(guide:), @"", self);
    [app addItem:[NSMenuItem separatorItem]];
    menuItem(app, [self tr:@"app.hide"], @selector(hide:), @"h", NSApp);
    menuItem(app, [self tr:@"app.quit"], @selector(terminate:), @"q", NSApp);
    NSMenu* files = submenu([self tr:@"menu.file"]);
    menuItem(files, [self tr:@"menu.open"], @selector(load:), @"o", self);
    menuItem(files, [self tr:@"menu.wav"], @selector(save:), @"s", self);
    menuItem(files, [self tr:@"menu.midi"], @selector(saveMidiFile:), @"e", self);
    [files addItem:NSMenuItem.separatorItem];
    menuItem(files, [self tr:@"menu.close"], @selector(performClose:), @"w", nil);
    NSMenu* edit = submenu([self tr:@"menu.edit"]);
    menuItem(edit, [self tr:@"menu.cut"], @selector(cut:), @"x", nil);
    menuItem(edit, [self tr:@"menu.copy"], @selector(copy:), @"c", nil);
    menuItem(edit, [self tr:@"menu.paste"], @selector(paste:), @"v", nil);
    menuItem(edit, [self tr:@"menu.all"], @selector(selectAll:), @"a", nil);
    NSMenu* play = submenu([self tr:@"menu.play"]);
    menuItem(play, [self tr:@"menu.hear"], @selector(hear:), @"", self);
    menuItem(play, [self tr:@"menu.toggle"], @selector(toggle:), @"p", self);
    menuItem(play, [self tr:@"menu.record"], @selector(record:), @"r", self);
    menuItem(play, [self tr:@"menu.reverb"], @selector(switchRoom:), @"d", self);
    menuItem(play, [self tr:@"menu.panic"], @selector(panic:), @".", self);
    [play addItem:NSMenuItem.separatorItem];
    menuItem(play, [self tr:@"menu.previous"], @selector(previousPart:), @"[", self);
    menuItem(play, [self tr:@"menu.next"], @selector(nextPart:), @"]", self);
    [play addItem:NSMenuItem.separatorItem];
    for (size_t i = 0; i < std::size(kTones); ++i) {
        NSString* title = [self toneName:i];
        NSString* key = [NSString stringWithFormat:@"%zu", i + 1];
        menuItem(play, [NSString stringWithFormat:[self tr:@"menu.tone"], title], @selector(playTone:), key,
                 self);
        play.itemArray.lastObject.tag = i;
    }
    [play addItem:NSMenuItem.separatorItem];
    auto output = [play addItemWithTitle:[self tr:@"output"] action:nil keyEquivalent:@""];
    _outputs = [[NSMenu alloc] initWithTitle:output.title];
    _outputs.autoenablesItems = NO;
    _outputs.delegate = self;
    output.submenu = _outputs;
    NSMenu* help = submenu([self tr:@"menu.help"]);
    menuItem(help, [self tr:@"menu.guide"], @selector(guide:), @"?", self);
    [help addItem:NSMenuItem.separatorItem];
    auto item = [help addItemWithTitle:[self tr:@"language"] action:nil keyEquivalent:@""];
    item.submenu = _panel.languageMenu;
    NSApp.mainMenu = main;
}
- (void)guide:(id)o {
    auto paragraphs = @[
        [self tr:@"guide.keys"], [self tr:@"guide.techniques"], [self tr:@"guide.sound"],
        [self tr:@"guide.controls"], [self tr:@"guide.play"], [self tr:@"guide.export"]
    ];
    NSString* version = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
    NSAlert* alert = [NSAlert new];
    alert.messageText = [NSString stringWithFormat:@"竹影 · Jade Dizi  %@", version];
    alert.informativeText = [self tr:@"menu.guide"];
    auto scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 480, 328)];
    scroll.hasVerticalScroller = YES;
    scroll.drawsBackground = NO;
    auto guide = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, scroll.contentSize.width, 328)];
    guide.string = [paragraphs componentsJoinedByString:@"\n\n"];
    guide.font = [NSFont systemFontOfSize:13];
    guide.textColor = NSColor.labelColor;
    guide.drawsBackground = NO;
    guide.editable = NO;
    guide.selectable = YES;
    guide.verticallyResizable = YES;
    guide.autoresizingMask = NSViewWidthSizable;
    scroll.documentView = guide;
    alert.accessoryView = scroll;
    [alert beginSheetModalForWindow:_window completionHandler:nil];
}
- (void)buildWindow {
    _live = std::make_shared<Live>();
    const auto initial = tonePatch(kTones[0].preset);
    for (int i = 0; i < kParamCount; ++i)
        _live->control(i, initial[i]);
    _window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, kJadeWidth, kJadeHeight + kTransportHeight)
                                    styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                              NSWindowStyleMaskMiniaturizable
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    _window.title = @"竹影 · Jade Dizi";
    _window.delegate = self;
    _window.releasedWhenClosed = NO;
    _window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    _window.backgroundColor = colour(27, 41, 41);
    _window.contentView =
        [[JadeBackdrop alloc] initWithFrame:NSMakeRect(0, 0, kJadeWidth, kJadeHeight + kTransportHeight)];
    NSView* root = _window.contentView;
    _panel = [[JadeDiziPanel alloc] initWithHost:new LiveHost(_live)];
    __weak JadeApp* owner = self;
    if (NSApp.activationPolicy == NSApplicationActivationPolicyRegular)
        _panel.languageCode =
            [NSUserDefaults.standardUserDefaults stringForKey:kLanguagePreference] ?: @"auto";
    _panel.languageHandler = ^(NSString* code) {
        if (NSApp.activationPolicy == NSApplicationActivationPolicyRegular)
            [NSUserDefaults.standardUserDefaults setObject:code forKey:kLanguagePreference];
        [owner refreshLanguage];
    };
    _panel.exampleHandler = ^(int a) {
        [owner example:a];
    };
    [_panel setFrameOrigin:NSMakePoint(0, kTransportHeight)];
    [root addSubview:_panel];
    _songs = [[JadePopUp alloc] initWithFrame:NSMakeRect(24, 15, 172, 34) pullsDown:NO];
    _songs.bordered = NO;
    _songs.target = self;
    _songs.action = @selector(selectSong:);
    [root addSubview:_songs];
    for (const auto& tone : kTones) {
        _items.push_back({testTone(tone.preset), false, tonePatch(tone.preset)});
        [_songs addItemWithTitle:[self tr:text(tone.key)]];
    }
    _section = [[JadePopUp alloc] initWithFrame:NSMakeRect(24, 55, 216, 32) pullsDown:NO];
    _section.bordered = NO;
    _section.target = self;
    _section.action = @selector(selectPart:);
    [root addSubview:_section];
    _strip = [[JadePhraseView alloc] initWithFrame:NSMakeRect(251, 56, 674, 31)];
    _strip.seek = ^(double t) {
        [owner playAt:t];
    };
    [root addSubview:_strip];
    _play = button(root, 208, 80, ButtonIcon::Play, self, @selector(toggle:));
    _rec = button(root, 296, 80, ButtonIcon::Record, self, @selector(record:));
    _position = [NSTextField labelWithString:@""];
    _position.frame = NSMakeRect(385, 23, 118, 18);
    _position.alignment = NSTextAlignmentCenter;
    _position.textColor = jade::ui::rgb(jade::ui::muted);
    _position.font = [NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightRegular];
    [root addSubview:_position];
    _source = [[JadePopUp alloc] initWithFrame:NSMakeRect(512, 15, 174, 34) pullsDown:NO];
    _source.bordered = NO;
    _source.target = self;
    _source.action = @selector(selectSource:);
    _source.menu.delegate = self;
    [root addSubview:_source];
    [self menuNeedsUpdate:_source.menu];
    _open = button(root, 698, 108, ButtonIcon::Import, self, @selector(load:));
    _export = button(root, 816, 108, ButtonIcon::Export, self, @selector(save:));
    [self mapSelected];
    [self refreshLanguage];
    [_window center];
    [_window makeFirstResponder:_panel];
}
- (OSStatus)openAudio {
    return _live->open();
}
- (void)applicationDidFinishLaunching:(NSNotification*)notice {
    [self buildWindow];
    [NSApp activateIgnoringOtherApps:YES];
    [_window makeKeyAndOrderFront:nil];
    OSStatus s = [self openAudio];
    _ready = s == noErr;
    if (s != noErr)
        message(_window, [self tr:@"io.output"],
                [NSString stringWithFormat:[self tr:@"io.coreAudio"], int(s)]);
    __weak JadeApp* w = self;
    _timer = [NSTimer timerWithTimeInterval:1. / 24
                                    repeats:YES
                                      block:^(NSTimer*) {
                                          [w updateUI];
                                      }];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
}
- (void)chooseOutput:(NSMenuItem*)item {
    if (_recording || _finishing)
        return;
    const auto next = AudioDeviceID(item.tag);
    [_panel releaseKeys];
    _live->closeOutput();
    _live->start(nullptr);
    _live->disconnect();
    _base = 0;
    OSStatus status = _live->open(false, next);
    if (status == noErr) {
        _device = next;
        _ready = YES;
    } else {
        _ready = _live->open(false, _device) == noErr;
        if (!_ready)
            _live->closeOutput();
        message(_window, [self tr:@"io.output"],
                [NSString stringWithFormat:[self tr:@"io.coreAudio"], int(status)]);
    }
}
- (void)menuNeedsUpdate:(NSMenu*)menu {
    if (menu == _outputs) {
        [menu removeAllItems];
        auto add = ^(NSString* name, AudioDeviceID device) {
            menuItem(menu, name, @selector(chooseOutput:), @"", self);
            NSMenuItem* entry = menu.itemArray.lastObject;
            entry.tag = device;
            entry.state = _ready && device == _device ? NSControlStateValueOn : NSControlStateValueOff;
            entry.enabled = !_recording && !_finishing;
        };
        add([self tr:@"device.default"], kAudioObjectUnknown);
        AudioObjectPropertyAddress all{kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal,
                                       kAudioObjectPropertyElementMain};
        AudioObjectPropertyAddress streams{kAudioDevicePropertyStreams, kAudioDevicePropertyScopeOutput,
                                           kAudioObjectPropertyElementMain};
        AudioObjectPropertyAddress title{kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal,
                                         kAudioObjectPropertyElementMain};
        UInt32 bytes = 0;
        if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &all, 0, nullptr, &bytes) || !bytes)
            return;
        std::vector<AudioDeviceID> devices(bytes / sizeof(AudioDeviceID));
        if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &all, 0, nullptr, &bytes, devices.data()))
            return;
        for (auto device : devices) {
            UInt32 count = 0;
            if (!device || AudioObjectGetPropertyDataSize(device, &streams, 0, nullptr, &count) || !count)
                continue;
            CFStringRef value = nullptr;
            UInt32 length = sizeof(value);
            if (!AudioObjectGetPropertyData(device, &title, 0, nullptr, &length, &value) && value)
                add(CFBridgingRelease(value), device);
        }
        return;
    }
    if (menu != _source.menu)
        return;
    [menu removeAllItems];
    [menu addItemWithTitle:[self tr:@"transport.midiOff"] action:nil keyEquivalent:@""];
    NSInteger selected = 0;
    for (ItemCount i = 0; i < MIDIGetNumberOfSources(); i++) {
        MIDIEndpointRef source = MIDIGetSource(i);
        CFStringRef name = nullptr;
        MIDIObjectGetStringProperty(source, kMIDIPropertyDisplayName, &name);
        NSMenuItem* item = [menu addItemWithTitle:name ? CFBridgingRelease(name) : @"MIDI"
                                           action:nil
                                    keyEquivalent:@""];
        item.tag = source;
        if (source == _live->input())
            selected = menu.numberOfItems - 1;
    }
    if (_live->input() && !selected)
        _live->midiInput(0);
    [_source selectItemAtIndex:selected];
}
- (void)selectSource:(id)sender {
    if (!_live->midiInput((MIDIEndpointRef)_source.selectedItem.tag)) {
        [_source selectItemAtIndex:0];
        message(_window, [self tr:@"io.input"], [self tr:@"io.connection"]);
    }
    [_window makeFirstResponder:_panel];
}
- (BOOL)rebuildSections {
    const Piece& p = _items[_index];
    _cues.clear();
    [_section removeAllItems];
    if (p.map)
        for (auto& m : p.map->messages) {
            if (m.type != 6 || m.seconds >= p.seq.back().seconds || _cues.size() >= 512)
                continue;
            if (!_cues.empty() && m.seconds <= _cues.back())
                continue;
            NSString* name = [[NSString alloc] initWithBytes:m.data.data()
                                                      length:std::min<size_t>(m.data.size(), 400)
                                                    encoding:NSUTF8StringEncoding];
            if (!name.length)
                name = [NSString stringWithFormat:[self tr:@"transport.marker"], _cues.size() + 1];
            name = [[name componentsSeparatedByCharactersInSet:NSCharacterSet.controlCharacterSet]
                componentsJoinedByString:@" "];
            NSString* title = [NSString stringWithFormat:@"%@   %@", clockString(m.seconds), name];
            if ([_section itemWithTitle:title])
                title = [NSString stringWithFormat:@"%@　%zu", title, _cues.size() + 1];
            _cues.push_back(m.seconds);
            [_section addItemWithTitle:title];
        }
    const bool sections = _cues.size() > 1;
    if (_cues.empty() || _cues.front() > 0.) {
        _cues.insert(_cues.begin(), 0.);
        [_section insertItemWithTitle:[self tr:@"transport.start"] atIndex:0];
    }
    return sections;
}
- (void)loadSelected {
    const auto& patch = _items[_index].patch;
    if (patch)
        for (int i = 0; i < kParamCount; ++i)
            _live->control(i, (*patch)[i]);
    [self mapSelected];
}
- (void)mapSelected {
    const Piece& p = _items[_index];
    const bool timeline = size_t(_index) >= std::size(kTones);
    [_panel filePatch:p.patch ? p.patch->data() : nullptr preset:timeline ? -1 : kTones[_index].preset];
    _base = 0;
    _priorRoom = 0;
    const bool sections = [self rebuildSections] && timeline;
    [_section selectItemAtIndex:0];
    _section.hidden = !sections;
    _strip.hidden = !timeline;
    _strip.frame = sections ? NSMakeRect(251, 56, 674, 31) : NSMakeRect(22, 56, 903, 31);
    if (timeline)
        [_strip setTrack:p.seq cues:_cues];
    // Keep the title bar and the instrument stationary when expanding the transport.
    CGFloat height = timeline ? kTimelineHeight : kTransportHeight;
    CGFloat delta = height - NSMinY(_panel.frame);
    if (delta != 0) {
        NSRect frame = _window.frame;
        frame.origin.y -= delta;
        frame.size.height += delta;
        if (_window.screen && frame.origin.y < NSMinY(_window.screen.visibleFrame))
            frame.origin.y = NSMinY(_window.screen.visibleFrame);
        [_window setFrame:frame display:NO];
        [_panel setFrameOrigin:NSMakePoint(0, height)];
        _window.contentView.needsDisplay = YES;
    }
}
- (void)switchRoom:(id)sender {
    const float overrideValue = _live->externalValues[Room].load();
    const float v = overrideValue >= 0 ? overrideValue : _live->params[Room];
    if (v > .00001f) {
        _priorRoom = v;
        _live->control(Room, 0);
    } else {
        _live->control(Room, _priorRoom > 0 ? _priorRoom : kParams[Room].initial);
    }
}
- (void)playAt:(double)t {
    if (!_ready || _recording || _finishing)
        return;
    auto& piece = _items[_index];
    [_panel releaseKeys];
    if (t <= 0) {
        _base = 0;
        _live->start(&piece.seq, false, piece.patch);
    } else {
        auto part = fromCue(piece.seq, t);
        if (part.empty())
            return;
        _base = t;
        _live->start(&part, false, piece.patch);
    }
    [_window makeFirstResponder:_panel];
}
- (void)selectPart:(id)sender {
    const auto i = _section.indexOfSelectedItem;
    if (i >= 0 && size_t(i) < _cues.size())
        [self playAt:_cues[i]];
}
- (void)previousPart:(id)sender {
    const NSInteger k = _section.indexOfSelectedItem;
    if (k < 0 || _cues.size() < 2)
        return;
    [self playAt:_cues[std::max<NSInteger>(0, k - 1)]];
}
- (void)nextPart:(id)sender {
    const NSInteger k = _section.indexOfSelectedItem;
    if (size_t(k + 1) < _cues.size())
        [self playAt:_cues[k + 1]];
}
- (void)playTone:(NSMenuItem*)sender {
    if (!_ready || _recording || _finishing || _window.attachedSheet)
        return;
    const NSInteger index = sender.tag;
    if (index < 0 || size_t(index) >= std::size(kTones))
        return;
    [_songs selectItemAtIndex:index];
    [self selectSong:sender];
    [self playAt:0];
}
- (void)selectSong:(id)sender {
    const NSInteger selected = _songs.indexOfSelectedItem;
    if (selected < 0 || size_t(selected) >= _items.size())
        return;
    [_panel releaseKeys];
    _live->start(nullptr);
    _index = selected;
    [self loadSelected];
    [_window makeFirstResponder:_panel];
}
- (void)panic:(id)sender {
    [_panel releaseKeys];
    _live->start(nullptr);
    _live->midi(0xb0, 120, 0);
}
- (void)hear:(id)sender {
    [self example:_live->art.load()];
}
- (void)example:(int)a {
    if (!_ready || _recording || _finishing || a < 0 || a >= ArtCount)
        return;
    if (!_live->isPreview && (_live->isPlaying || _live->note >= 0))
        return;
    auto value = [&](int i) {
        float c = _live->externalValues[i].load();
        return c >= 0 ? c : _live->params[i];
    };
    Sequence e = jade::audition(int(value(Body)), a, value(Glide), int(value(PipeShift)));
    _live->start(&e, true);
    [_window makeFirstResponder:_panel];
}
- (void)toggle:(id)sender {
    if (!_ready || _recording || _finishing)
        return;
    [_panel releaseKeys];
    _base = 0;
    auto& piece = _items[_index];
    _live->start(_live->isPlaying ? nullptr : &piece.seq, false, piece.patch);
    [_window makeFirstResponder:_panel];
}
- (void)record:(id)sender {
    if (!_ready || _finishing)
        return;
    [_panel releaseKeys];
    if (!_recording) {
        if (_live->isPlaying)
            _live->start(nullptr);
        _takeSound = _live->params;
        _take.clear();
        _live->record(true);
        _recording = YES;
    } else {
        _live->record(false);
        _finishing = YES;
        _recording = NO;
    }
    [_window makeFirstResponder:_panel];
}
- (void)add:(Sequence&&)v title:(NSString*)title {
    NSString* name = title;
    int i = 2;
    while ([_songs itemWithTitle:name])
        name = [NSString stringWithFormat:@"%@ (%d)", title, i++];
    _items.push_back({std::move(v)});
    [_songs addItemWithTitle:name];
    _index = _items.size() - 1;
    [_songs selectItemAtIndex:_index];
    [_window makeFirstResponder:_panel];
}
- (void)updateUI {
    _live->update(_take);
    if (_finishing && _live->recordDone.load()) {
        _live->update(_take);
        _finishing = NO;
        auto first = std::find_if(_take.begin(), _take.end(), [](const Event& e) {
            return (e.status & 240) == 144 && e.data1 >= kMinNote && e.data1 <= kMaxNote && e.data2 > 0;
        });
        if (first != _take.end()) {
            double leading = std::max(first->seconds - .1, 0.);
            for (auto& e : _take)
                e.seconds = std::max(0., e.seconds - leading);
            [self add:std::move(_take)
                title:[NSString stringWithFormat:[self tr:@"transport.take"], ++_serial]];
            _items.back().unsaved = true;
            _items.back().patch = _takeSound;
            [self mapSelected];
        }
        _take.clear();
    }
    if (_live->error.exchange(false))
        message(_window, [self tr:@"io.overflow"], [self tr:@"io.rate"]);
    [self updateTransport];
}
- (void)updateTransport {
    const bool running = _live->isPlaying && !_live->isPreview;
    const double at = running ? _base + _live->seconds.load() : 0.;
    if (!_strip.hidden)
        [_strip follow:at];
    _strip.available = _ready && !_recording && !_finishing;
    _section.enabled = _strip.available && !_section.hidden;
    if (!_section.highlighted && _cues.size()) {
        const NSInteger j =
            std::max<NSInteger>(0, std::upper_bound(_cues.begin(), _cues.end(), at) - _cues.begin() - 1);
        if (j != _section.indexOfSelectedItem)
            [_section selectItemAtIndex:j];
    }
    _position.stringValue =
        _live->isPreview ? [self tr:@"transport.preview"]
        : _recording
            ? [NSString stringWithFormat:@"REC   %@", clockString(_live->seconds)]
            : [NSString stringWithFormat:@"%@  /  %@", clockString(at),
                                         clockString(_items[_index].seq.back().seconds + kRenderTail)];
    const bool playing = _live->isPlaying;
    _play.icon = playing ? ButtonIcon::Stop : ButtonIcon::Play;
    _play.title = playing ? [self tr:@"transport.stop"] : [self tr:@"transport.play"];
    _rec.icon = _recording ? ButtonIcon::Stop : ButtonIcon::Record;
    _rec.title = _recording ? [self tr:@"transport.end"] : [self tr:@"transport.record"];
    _songs.enabled = _open.enabled = !_recording && !_finishing;
    _export.enabled = _open.enabled && !_saving;
    _rec.enabled = _ready && !_finishing;
    _play.enabled = _ready && _open.enabled;
    _source.enabled = _ready;
}
- (NSString*)importMidi:(NSURL*)url channel:(int)channel {
    if (!url.isFileURL)
        return [self tr:@"io.local"];
    Sequence seq;
    std::string error;
    Sound patch;
    auto timing = std::make_shared<MidiMap>();
    if (!loadMidi(url.fileSystemRepresentation, seq, error, channel, &patch, timing.get()))
        return [self tr:text(error)];
    if (!playable(seq))
        return [self tr:@"io.notes"];
    _live->start(nullptr);
    [self add:std::move(seq) title:url.lastPathComponent.stringByDeletingPathExtension];
    _items.back().patch = patch;
    _items.back().map = std::move(timing);
    [self loadSelected];
    return nil;
}
- (void)load:(id)sender {
    if (_recording || _finishing)
        return;
    NSOpenPanel* p = [NSOpenPanel openPanel];
    p.allowedContentTypes =
        @[ [UTType typeWithFilenameExtension:@"mid"], [UTType typeWithFilenameExtension:@"midi"] ];
    NSPopUpButton* choose = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, 260, 28)];
    [choose addItemWithTitle:[self tr:@"io.merge"]];
    for (int i = 1; i <= 16; i++)
        [choose addItemWithTitle:[NSString stringWithFormat:[self tr:@"io.channel"], i]];
    p.accessoryView = choose;
    p.accessoryViewDisclosed = YES;
    [p beginSheetModalForWindow:_window
              completionHandler:^(NSModalResponse result) {
                  if (result != NSModalResponseOK)
                      return;
                  NSString* error = [self importMidi:p.URL channel:int(choose.indexOfSelectedItem)];
                  if (error)
                      message(self->_window, [self tr:@"io.read"], error);
              }];
}
- (void)saveMidiFile:(id)sender {
    [self exportMidi:YES];
}
- (void)save:(id)sender {
    [self exportMidi:NO];
}
- (NSPopUpButton*)venueChooser {
    NSPopUpButton* choice = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, 360, 28) pullsDown:NO];
    [choice addItemsWithTitles:@[ [self tr:@"io.current"], [self tr:@"io.chamber"], [self tr:@"io.hall"] ]];
    [choice setAccessibilityLabel:[self tr:@"io.venue"]];
    choice.toolTip = [self tr:@"io.venueTip"];
    [choice selectItemAtIndex:0];
    return choice;
}
- (void)exportMidi:(BOOL)midi {
    if (_saving || _finishing || _recording)
        return;
    NSSavePanel* p = [NSSavePanel savePanel];
    NSString* ext = midi ? @"mid" : @"wav";
    p.allowedContentTypes = @[ [UTType typeWithFilenameExtension:ext] ];
    p.nameFieldStringValue = [_songs.titleOfSelectedItem stringByAppendingPathExtension:ext];
    NSPopUpButton* room = midi ? nil : [self venueChooser];
    if (room)
        p.accessoryView = room;
    [p beginSheetModalForWindow:_window
              completionHandler:^(NSModalResponse result) {
                  if (result != NSModalResponseOK)
                      return;
                  self->_saving = YES;
                  self->_export.title = [self tr:@"transport.saving"];
                  const NSInteger exported = self->_index;
                  auto perf = std::make_shared<Sequence>(self->_items[exported].seq);
                  auto timing = self->_items[exported].map;
                  Settings controls = self->_live->params;
                  applyWindEdit(*perf, self->_items[exported].patch, controls[Air]);
                  const auto venue = room ? static_cast<Venue>(room.indexOfSelectedItem) : Venue::Internal;
                  NSURL* url = p.URL;
                  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                      std::string err;
                      bool ok = midi ? saveMidi(url.fileSystemRepresentation, *perf, err, controls.data(),
                                                timing.get())
                                     : renderWav(url.fileSystemRepresentation, *perf, controls.data(), 48000,
                                                 err, venue);
                      dispatch_async(dispatch_get_main_queue(), ^{
                          self->_saving = NO;
                          self->_export.title = [self tr:@"transport.export"];
                          if (!ok)
                              message(self->_window, [self tr:@"io.failed"], [self tr:text(err)]);
                          else {
                              if (midi)
                                  self->_items[exported].unsaved = false;
                              [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ url ]];
                          }
                      });
                  });
              }];
}
- (BOOL)canClose {
    if (_exitApproved)
        return YES;
    if (_saving || _recording || _finishing) {
        message(_window, [self tr:@"close.wait"],
                _saving ? [self tr:@"close.saving"] : [self tr:@"close.recording"]);
        return NO;
    }
    size_t n = std::count_if(_items.begin(), _items.end(), [](const Piece& p) { return p.unsaved; });
    if (!n)
        return YES;
    NSAlert* a = [NSAlert new];
    a.messageText = [NSString stringWithFormat:[self tr:@"close.unsaved"], n];
    a.informativeText = [self tr:@"close.explain"];
    [a addButtonWithTitle:[self tr:@"close.back"]];
    [a addButtonWithTitle:[self tr:@"close.discard"]];
    _exitApproved = [a runModal] == NSAlertSecondButtonReturn;
    return _exitApproved;
}
- (BOOL)windowShouldClose:(NSWindow*)w {
    return [self canClose];
}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)app {
    return [self canClose] ? NSTerminateNow : NSTerminateCancel;
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app {
    return YES;
}
- (void)applicationWillTerminate:(NSNotification*)n {
    [_timer invalidate];
    _live->close();
}
- (void)windowDidResignKey:(NSNotification*)n {
    [_panel releaseKeys];
}
@end

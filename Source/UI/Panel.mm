#import "Panel.h"
#import "Artwork.h"
#import "Localization.h"
#include "Articulation.h"
#include <cmath>
#include <array>
#include <algorithm>

namespace {
using namespace jade;
using namespace jade::ui;
NSString* pitchClass(int k) {
    return @[ @"C", @"C♯", @"D", @"E♭", @"E", @"F", @"F♯", @"G", @"A♭", @"A", @"B♭", @"B" ][k % 12];
}
NSString* pitchName(int k) {
    return k < 0 ? @"—" : [NSString stringWithFormat:@"%@%d", pitchClass(k), k / 12 - 1];
}
NSString* pipeName(const PanelStrings& tr, int base) {
    NSString* family = base < 65   ? @"pipe.low"
                       : base < 72 ? @"pipe.qudi"
                       : base < 77 ? @"pipe.bangdi"
                                   : @"pipe.high";
    return [NSString stringWithFormat:tr(family), pitchClass(base + kThirdHole)];
}
NSString* rangeName(int base) {
    return [NSString stringWithFormat:@"%@ – %@", pitchName(base), pitchName(base + kPipeSpan)];
}
// Native menus retain keyboard navigation, screen reader labels and system selection colours.
NSAttributedString* menuRow(NSString* first, NSString* second, CGFloat tab, NSString* number = nil) {
    auto style = [NSMutableParagraphStyle new];
    style.tabStops = @[ [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentLeft
                                                        location:tab
                                                         options:@{}] ];
    NSString* title = [NSString stringWithFormat:@"%@%@\t%@", number ?: @"", first, second];
    auto result = [[NSMutableAttributedString alloc] initWithString:title
                                                         attributes:@{
                                                             NSFontAttributeName : [NSFont menuFontOfSize:13],
                                                             NSParagraphStyleAttributeName : style
                                                         }];
    if (number)
        [result addAttribute:NSFontAttributeName
                       value:[NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightMedium]
                       range:NSMakeRange(0, number.length)];
    [result addAttribute:NSFontAttributeName
                   value:[NSFont systemFontOfSize:12]
                   range:NSMakeRange(title.length - second.length, second.length)];
    return result;
}
double coverage(double k, int base) {
    if (k < 0)
        return -1;
    double sem = std::fmod(k - base + 120., 12.);
    constexpr double keys[] = {0., 2., 4., 5., 7., 9., 11.};
    for (int i = 0; i < 6; ++i)
        if (sem < keys[i + 1])
            return 6. - i - (sem - keys[i]) / (keys[i + 1] - keys[i]);
    return 0.;
}
NSString* knobText(const PanelStrings& tr, int i, double x, int art, int base) {
    if (i == Tune)
        return [NSString stringWithFormat:@"%+.0f ct", x * 100 - 50];
    if (i == Speed)
        return [NSString stringWithFormat:@"%.1f Hz", hand::waveHz(art, x)];
    if (i == Glide && art == Chop)
        return x < .28 ? tr(@"together")
                       : [NSString stringWithFormat:@"%.0f%%", 100 * hand::shape((x - .279) / .518)];
    if (i == Glide) {
        hand::Crossing crossing;
        crossing.set(4, hand::normalMove(4, x), 0, 0, 0);
        double t = art == LinkSlide                                    ? hand::portamentoTime(4, x, base)
                   : art == Scoop || art == Fall || art == ReturnSlide ? hand::slideTime(art, x, base)
                                                                       : crossing.width;
        return [NSString stringWithFormat:@"%.0f ms", t * 1000];
    }
    if (i == Gesture) {
        if (art == Trill || art == WideTrill || art == HalfTrill)
            return [NSString stringWithFormat:@"%.1f Hz", hand::trillHz(x)];
        if (art == DoubleTongue || art == TripleTongue)
            return [NSString stringWithFormat:@"%.1f Hz", hand::repHz(x)];
        if (hand::rolling(art))
            return [NSString stringWithFormat:@"%.0f Hz", hand::flutterHz(x, art == RearFlutter)];
        if (art == Chop)
            return [NSString stringWithFormat:@"%.0f ms", 1000. * hand::dropSeconds(x)];
    }
    if (i == Depth && art == TripleTongue)
        return @[ @"1+1+1", @"2+1+1", @"1+1+2" ][hand::zone(x)];
    if (i == Depth && art == Chop)
        return @[ tr(@"third"), tr(@"autoFinger"), tr(@"openAll") ][hand::zone(x)];
    if (i == Depth && art == Tap)
        return @[ @"−1 st", tr(@"autoFinger"), @"−3 st" ][hand::zone(x)];
    if (i == Depth && art == ShortTurn)
        return @[ @"+1 st", tr(@"autoFinger"), @"+2 st" ][hand::zone(x)];
    if (i == Depth && art == Turn)
        return @[ @"1 · 3", tr(@"autoFinger"), @"2 · 4" ][hand::zone(x)];
    if (i == Depth && art == WideTrill)
        return [NSString stringWithFormat:@"+%d st", x < .34 ? 3 : x < .73 ? 4 : 5];
    return [NSString stringWithFormat:@"%.0f", 100 * x];
}
} // namespace
@interface JadeDiziPanel ()
@property(nonatomic) int pipeBase;
@end
@implementation JadeDiziPanel {
    JadePanelHost* _host;
    NSImage* _artwork;
    NSTrackingArea* _tracking;
    NSRect _hover;
    NSTimer* _timer;
    int _drag, _key, _oct, _pianoStart, _note, _style;
    int _preset, _tonePreset;
    bool _hasFilePatch;
    std::array<float, kParamCount> _filePatch;
    int _touch, _touchCC, _touchValue, _touchSpeed;
    Playing _manual, _previous;
    PlayingDetail _detail;
    bool _showDetail;
    int _dragDetail;
    CGFloat _firstY;
    bool _mouth, _bending, _modified;
    CGFloat _bendOrigin;
    int _wheel;
    double _downY, _start, _meter, _finger, _flow;
    std::array<float, kParamCount> _values, _cc;
    NSMutableDictionary<NSNumber*, NSNumber*>* _held;
    PanelStrings _tr;
}
- (BOOL)isFlipped {
    return YES;
}
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (BOOL)acceptsFirstMouse:(NSEvent*)e {
    return YES;
}
- (BOOL)isOpaque {
    return YES;
}
- (instancetype)initWithHost:(JadePanelHost*)host {
    if ((self = [super initWithFrame:rect(0, 0, W, H)])) {
        _host = host;
        self.languageCode = @"auto";
        _dragDetail = -1;
        _touch = -1;
        _drag = -1;
        _key = -1;
        _note = -1;
        _style = 0;
        _oct = 72;
        _pianoStart = defaultStart(_oct);
        _preset = _tonePreset = -1;
        _finger = -1;
        _cc.fill(-1.f);
        _held = [NSMutableDictionary new];
        _artwork = [NSImage imageWithSize:NSMakeSize(W, H)
                                  flipped:YES
                           drawingHandler:^BOOL(NSRect frame) {
                               fill(frame, bg);
                               landscape();
                               bamboo();
                               return YES;
                           }];
        [self syncPanel];
        for (int i = 0; i < ArtCount; i++)
            [self addToolTipRect:artBox(i) owner:self userData:(void*)(intptr_t)(i + 1)];
        for (int i = 0; i < nKnobs; ++i)
            [self addToolTipRect:rect(kx(i) - 28, 222, 56, 113)
                           owner:self
                        userData:(void*)(intptr_t)(ArtCount + i + 1)];
        for (int i = 0; i < 2; ++i)
            [self addToolTipRect:mouthBox(i) owner:self userData:(void*)(intptr_t)(101 + i)];
        [self addToolTipRect:languageBox() owner:self userData:(void*)(intptr_t)144];
        [self addToolTipRect:sounds.frame owner:self userData:(void*)(intptr_t)142];
        [self addToolTipRect:NSUnionRect(pipes.frame, rangeBox()) owner:self userData:(void*)(intptr_t)143];
        [self addToolTipRect:motionPage() owner:self userData:(void*)(intptr_t)141];
        [self addToolTipRect:rect(24, keyboardY - 1, W - 48, 87) owner:self userData:nullptr];
        [self addToolTipRect:rect(468, boreY - 21, 300, 42) owner:self userData:nullptr];
        [self addToolTipRect:bendBox() owner:self userData:nullptr];
    }
    return self;
}

- (NSString*)languageCode {
    return _tr.selection;
}
- (void)setLanguageCode:(NSString*)code {
    _tr.load([NSBundle bundleForClass:JadeDiziPanel.class].resourceURL, code, nKnobs);
    self.needsDisplay = YES;
    if (self.languageHandler)
        self.languageHandler(_tr.selection);
}
- (NSString*)localized:(NSString*)key {
    return _tr(key);
}
- (void)chooseLanguage:(NSMenuItem*)sender {
    self.languageCode = sender.representedObject;
}
- (NSMenu*)languageMenu {
    auto menu = [[NSMenu alloc] initWithTitle:_tr(@"language")];
    for (NSString* code in [@[ @"auto" ] arrayByAddingObjectsFromArray:languages()]) {
        NSString* title = languageName(code) ?: _tr(@"language.auto");
        auto item = [menu addItemWithTitle:title action:@selector(chooseLanguage:) keyEquivalent:@""];
        item.target = self;
        item.representedObject = code;
        item.state = [_tr.selection isEqualToString:code] ? NSControlStateValueOn : NSControlStateValueOff;
        if ([code isEqualToString:@"auto"])
            [menu addItem:NSMenuItem.separatorItem];
    }
    return menu;
}
- (NSString*)view:(NSView*)view stringForToolTip:(NSToolTipTag)tag point:(NSPoint)p userData:(void*)data {
    if (!data)
        return _tr(@"tip.keys");
    int i = int((intptr_t)data) - 1;
    if (i == 143)
        return _tr(@"language.tip");
    if (i == 141)
        return _tr(@"tip.sound");
    if (i == 142)
        return
            [NSString stringWithFormat:_tr(@"tip.pipe"), pitchName(self.pipeBase), rangeName(self.pipeBase)];
    if (i == 140)
        return _tr(@"tip.page");
    if (_showDetail && i >= ArtCount && i < ArtCount + nKnobs) {
        int z = 0;
        while (z + 1 < detailCount && p.x > (extraX(z) + extraX(z + 1)) * .5)
            ++z;
        if (p.x >= 824)
            return _tr(@"tip.profile");
        return [NSString stringWithFormat:_tr(@"tip.detail"), _tr.details[z], detailCC[z], _tr.detailTips[z]];
    }
    if (i == 100)
        return _tr(@"tip.jet");
    if (i == 101)
        return _tr(@"tip.roll");
    if (i >= ArtCount) {
        int j = order[i - ArtCount];
        if (_cc[j] >= 0)
            return [NSString
                stringWithFormat:_tr(@"tip.controller"), _tr.hints[i], _cc[j] * 100, _values[j] * 100];
        return _tr.hints[i];
    }
    return [NSString stringWithFormat:_tr(@"tip.art"), _tr.techniques[i], 24 + i, _tr.hints[i]];
}
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_tracking)
        [self removeTrackingArea:_tracking];
    _tracking = [[NSTrackingArea alloc] initWithRect:NSZeroRect
                                             options:NSTrackingInVisibleRect | NSTrackingActiveInActiveApp |
                                                     NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved
                                               owner:self
                                            userInfo:nil];
    [self addTrackingArea:_tracking];
}
- (void)setHoveredRect:(NSRect)r {
    if (NSEqualRects(r, _hover))
        return;
    if (!NSIsEmptyRect(_hover))
        [self setNeedsDisplayInRect:_hover];
    _hover = r;
    if (!NSIsEmptyRect(r))
        [self setNeedsDisplayInRect:r];
}
- (NSRect)targetAtPoint:(NSPoint)p {
    for (auto picker : {sounds, pipes})
        if (NSPointInRect(p, picker.frame))
            return picker.target(p);
    for (auto r : {languageBox(), rangeBox(), motionPage(), bendBox(), octaveStep(-1), octaveStep(1),
                   mouthBox(0), mouthBox(1)})
        if (NSPointInRect(p, r))
            return r;
    for (int i = 0; i < ArtCount; ++i)
        if (NSPointInRect(p, artBox(i)))
            return artBox(i);
    if (_showDetail)
        for (int i = 0; i < 3; ++i)
            if (NSPointInRect(p, voicingBox(i)))
                return voicingBox(i);
    for (int i = 0; i < (_showDetail ? int(detailCount) : nKnobs); ++i) {
        double x = _showDetail ? extraX(i) : kx(i);
        NSRect r = rect(x - 29, 222, 58, 114);
        if (NSPointInRect(p, r))
            return r;
    }
    int hole = holeHit(p);
    if (hole >= 0)
        return rect(holeX[hole] - 16, boreY - 16, 32, 32);
    return NSZeroRect;
}
- (void)mouseMoved:(NSEvent*)event {
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    [self setHoveredRect:[self targetAtPoint:p]];
}
- (void)mouseEntered:(NSEvent*)event {
    [self mouseMoved:event];
}
- (void)mouseExited:(NSEvent*)event {
    [self setHoveredRect:NSZeroRect];
}
- (void)resetCursorRects {
    [super resetCursorRects];
    for (auto r : {languageBox(), sounds.frame, pipes.frame, rangeBox(), motionPage(), bendBox(),
                   octaveStep(-1), octaveStep(1)})
        [self addCursorRect:r cursor:NSCursor.pointingHandCursor];
    for (int i = 0; i < ArtCount; ++i)
        [self addCursorRect:artBox(i) cursor:NSCursor.pointingHandCursor];
    for (int x : holeX)
        [self addCursorRect:rect(x - 16, boreY - 16, 32, 32) cursor:NSCursor.pointingHandCursor];
    for (int i = 0; i < 2; ++i)
        [self addCursorRect:mouthBox(i) cursor:NSCursor.resizeLeftRightCursor];
    if (_showDetail)
        for (int i = 0; i < 3; ++i)
            [self addCursorRect:voicingBox(i) cursor:NSCursor.pointingHandCursor];
}
- (void)dealloc {
    [_timer invalidate];
    delete _host;
}
- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    _hover = NSZeroRect;
    [_timer invalidate];
    _timer = nil;
    if (self.window) {
        __weak JadeDiziPanel* weakSelf = self;
        _timer = [NSTimer timerWithTimeInterval:1. / 30
                                        repeats:YES
                                          block:^(NSTimer*) {
                                              [weakSelf syncPanel];
                                          }];
        [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
        [self syncPanel];
    }
}
- (int)pipeBase {
    return baseNote(int(_values[Body]), int(_values[PipeShift]));
}
- (void)identifyPreset {
    _modified = true;
    for (int n = _hasFilePatch ? kPresetCount : kPresetCount - 1; n >= 0; --n) {
        bool eq = true;
        for (int i = 0; i < kParamCount; i++)
            if (std::abs((n == kPresetCount ? _filePatch[i] : presetValue(n, i)) - _values[i]) > .0002) {
                eq = false;
                break;
            }
        if (eq) {
            _preset = n;
            _modified = false;
            return;
        }
    }
}
- (void)filePatch:(const float*)values preset:(int)index {
    _tonePreset = values && index >= 0 && index < kPresetCount ? index : -1;
    _hasFilePatch = values != nullptr;
    if (values) {
        std::copy_n(values, kParamCount, _filePatch.begin());
        // Paint the incoming tuning immediately, even before the next 30 Hz host poll.
        _values = _filePatch;
        [self fitKeyboardForBase:self.pipeBase moveTypingKeys:NO];
        _preset = kPresetCount;
        _modified = false;
    } else {
        // An untagged MIDI file inherits the live sound, never a fictitious program 01.
        _preset = -1;
        [self identifyPreset];
    }
    self.needsDisplay = YES;
}
- (float)storedValue:(int)i {
    return _preset == kPresetCount ? _filePatch[i] : presetValue(_preset, i);
}
- (void)syncPanel {
    if (!_host)
        return;
    bool changed = false;
    for (int i = 0; i < kParamCount; i++) {
        float f = bounded(i, _host->get(i));
        float c = _host->controller(i);
        if ((i == Body || i == BendRange || i == PipeShift) && c >= 0)
            f = bounded(i, c);
        if (_values[i] != f) {
            changed = true;
            _values[i] = f;
        }
        if (c != _cc[i]) {
            _cc[i] = c;
            [self setNeedsDisplayInRect:rect(20, 218, W - 40, 119)];
        }
    }
    if (changed)
        [self identifyPreset];
    int k = _host->note(), a = _host->art();
    if (a < 0 || a >= ArtCount)
        a = int(_values[Technique]);
    if (k != _note || a != _style)
        changed = true;
    _note = k;
    _style = a;
    Playing played = _host->performance();
    if (played != _manual) {
        _manual = played;
        [self setNeedsDisplayInRect:NSUnionRect(mouthBox(0), mouthBox(1))];
    }
    const PlayingDetail faders = _host->detail();
    if (faders != _detail) {
        for (int i = 0; i < detailCount; ++i)
            if (i != _dragDetail)
                _detail.value[i] = faders.value[i];
        if (_showDetail)
            [self setNeedsDisplayInRect:rect(24, 216, 904, 121)];
    }
    double fp = _host->finger(), air = _host->flow();
    if (std::abs(fp - _finger) > .024 || std::abs(air - _flow) > .025)
        [self setNeedsDisplayInRect:rect(162, boreY - 23, 615, 46)];
    _finger = fp;
    _flow = air;
    double m = std::max(double(_host->meter()), _meter * .88);
    if (m < .0002)
        m = 0;
    if (std::abs(m - _meter) > .0001)
        [self setNeedsDisplayInRect:rect(710, 9, 218, 44)];
    _meter = m;
    if (changed)
        self.needsDisplay = YES;
}
- (void)change:(int)idx value:(float)v {
    if (_values[idx] != v)
        _modified = true;
    _host->gesture(idx, true);
    _host->set(idx, v);
    _host->gesture(idx, false);
    _values[idx] = v;
    _cc[idx] = -1;
    self.needsDisplay = YES;
}
- (void)fitKeyboardForBase:(int)base moveTypingKeys:(BOOL)moveTypingKeys {
    // G3, C4, E4 and C5 span all 25 reference ranges within 22 white keys.
    int start = base < 60 ? 4 : base <= 67 ? 7 : base <= 71 ? 9 : 14;
    if (moveTypingKeys)
        _oct = 12 * ((base + kThirdHole) / 12);
    if (_oct >= whiteKey(0, start) && std::min(kMaxNote, _oct + 16) <= whiteKey(21, start)) {
        _pianoStart = start;
        self.needsDisplay = YES;
    }
}
- (void)recall:(int)index keepPipe:(BOOL)keep {
    _preset = index;
    for (int i = 0; i < kParamCount; i++)
        if (!keep || (i != Body && i != PipeShift))
            [self change:i value:[self storedValue:i]];
    [self identifyPreset];
    if (!keep)
        [self fitKeyboardForBase:self.pipeBase moveTypingKeys:NO];
}
- (void)picked:(NSMenuItem*)item {
    [self recall:int(item.tag)
        keepPipe:[item.representedObject boolValue] || (NSEvent.modifierFlags & NSEventModifierFlagOption)];
}
- (void)setPipeBase:(int)base {
    if (base < kLowestPipe || base > kHighestPipe)
        return;
    const PipeSetting pipe = pipeForBase(base);
    if (pipe.body != _values[Body] || _cc[Body] >= 0)
        [self change:Body value:pipe.body];
    if (pipe.shift != _values[PipeShift] || _cc[PipeShift] >= 0)
        [self change:PipeShift value:pipe.shift];
    [self identifyPreset];
    [self fitKeyboardForBase:self.pipeBase moveTypingKeys:NO];
}
- (void)pickPipe:(NSMenuItem*)item {
    self.pipeBase = int(item.tag);
}
- (NSMenu*)pipeMenu {
    NSMenu* menu = [[NSMenu alloc] initWithTitle:_tr(@"pipe")];
    menu.minimumWidth = NSWidth(pipes.field());
    for (int base = kLowestPipe; base <= kHighestPipe; ++base) {
        if (base == 65 || base == 72 || base == 77)
            [menu addItem:NSMenuItem.separatorItem];
        NSString* name = pipeName(_tr, base);
        NSMenuItem* item = [menu addItemWithTitle:name action:@selector(pickPipe:) keyEquivalent:@""];
        item.attributedTitle = menuRow(name, rangeName(base), 140);
        item.target = self;
        item.tag = base;
        item.state = base == self.pipeBase ? NSControlStateValueOn : NSControlStateValueOff;
    }
    return menu;
}
- (int)factoryIndex {
    return _preset == kPresetCount ? _tonePreset : _preset;
}
- (NSMenu*)soundMenuKeepingPipe:(BOOL)keep {
    NSMenu* menu = [[NSMenu alloc] initWithTitle:_tr(@"sound")];
    menu.minimumWidth = NSWidth(sounds.field());
    int factory = [self factoryIndex];
    // A built-in audition can silence the air layer without becoming a thirteenth preset.
    int checked = factory >= 0 ? factory : _preset;
    auto add = [&](NSString* title, int index) {
        NSMenuItem* item = [menu addItemWithTitle:title action:@selector(picked:) keyEquivalent:@""];
        item.target = self;
        item.tag = index;
        item.representedObject = @(keep);
        item.state = index == checked ? NSControlStateValueOn : NSControlStateValueOff;
        return item;
    };
    for (int i = 0; i < kPresetCount; ++i) {
        NSString* pipe = pipeName(_tr, baseNote(int(presetValue(i, Body))));
        auto item = add(_tr.presetLabel(i), i);
        item.attributedTitle =
            menuRow(_tr.presets[i], pipe, 174, [NSString stringWithFormat:@"%02d  ", i + 1]);
    }
    if (_hasFilePatch && (_tonePreset < 0 || _preset != kPresetCount || _modified)) {
        [menu addItem:NSMenuItem.separatorItem];
        NSString* name = _tonePreset >= 0          ? _tr(@"sound.audition")
                         : _preset == kPresetCount ? _tr(@"sound.file")
                                                   : _tr(@"sound.restore");
        add(name, kPresetCount);
    }
    return menu;
}
- (void)openMenu:(NSMenu*)menu below:(NSRect)r {
    [self setHoveredRect:r];
    [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(NSMinX(r), NSMaxY(r) + 4) inView:self];
    [self setHoveredRect:NSZeroRect];
}
- (void)showPipes {
    // Position this long menu at the current tuning so the nearby keys stay within reach.
    NSMenu* menu = [self pipeMenu];
    NSRect r = pipes.field();
    [self setHoveredRect:r];
    [menu popUpMenuPositioningItem:[menu itemWithTag:self.pipeBase]
                        atLocation:NSMakePoint(NSMinX(r), NSMinY(r) + 4)
                            inView:self];
    [self setHoveredRect:NSZeroRect];
}
- (void)pickBend:(NSMenuItem*)item {
    [self change:BendRange value:int(item.tag)];
}
- (void)showBendMenu {
    NSMenu* menu = [[NSMenu alloc] initWithTitle:_tr(@"bend.title")];
    menu.minimumWidth = NSWidth(bendBox());
    for (int i = 0; i < 3; ++i) {
        NSString* name = _tr.bends[i];
        NSMenuItem* item = [menu addItemWithTitle:name action:@selector(pickBend:) keyEquivalent:@""];
        item.target = self;
        item.tag = i;
        item.state = i == int(_values[BendRange]) ? NSControlStateValueOn : NSControlStateValueOff;
    }
    [self openMenu:menu below:bendBox()];
}
- (NSString*)soundName {
    if (_preset < 0)
        return _tr(@"sound.custom");

    if (_preset == kPresetCount)
        return _tonePreset < 0 ? _tr(@"sound.file") : _tr.presetLabel(_tonePreset);
    return _tr.presetLabel(_preset);
}
- (void)drawRect:(NSRect)dirty {
    [_artwork drawInRect:self.bounds
                fromRect:NSZeroRect
               operation:NSCompositingOperationCopy
                fraction:1
          respectFlipped:YES
                   hints:nil];

    if (NSMinY(dirty) < 64)
        [self drawHeader];
    if (NSMaxY(dirty) < 64)
        return;
    const int base = self.pipeBase;
    if (NSMinY(dirty) < 206)
        [self drawFlute:base];
    if (NSMaxY(dirty) >= 206 && NSMinY(dirty) < 340) {
        if (_showDetail)
            [self drawDetails];
        else
            [self drawControls:base];
    }
    if (NSMaxY(dirty) >= 340 && NSMinY(dirty) < keyboardY)
        [self drawTechniques];
    if (NSMaxY(dirty) >= keyboardY - 1)
        [self drawPiano:base];
}
- (void)drawHeader {
    fill(rect(24, 16, 32, 32), 0xc85d45, 6);
    border(rect(26, 18, 28, 28), 0xffe7c9, 4, .52);
    label(@"笛", rect(24, 15, 32, 33), 21, 0xfff1d8, NSTextAlignmentCenter, NSFontWeightRegular,
          @"Songti SC");
    label(@"竹 影", rect(68, 12, 66, 39), 23, ink, NSTextAlignmentLeft, NSFontWeightMedium, @"Songti SC");
    left(@"J A D E   D I Z I", 140, 20, 150, 25, 10.5, muted, NSFontWeightSemibold);
    languageButton(languageName(_tr.language), NSEqualRects(_hover, languageBox()));
    sounds.paint(_hover);
    NSRect field = sounds.field();
    double x = NSMinX(field);
    left(_tr(@"sound"), x + 31, 14, 37, 36, 11.5, muted, NSFontWeightMedium);
    int program = [self factoryIndex];
    if (program >= 0) {
        label([NSString stringWithFormat:@"%02d", program + 1], rect(x + 69, 14, 22, 36), 12, jadeGreen,
              NSTextAlignmentCenter, NSFontWeightMedium, @"Menlo");
        left(_tr.presets[program], x + 94, 14, 102, 36, 14, ink, NSFontWeightSemibold);
    } else
        left(self.soundName, x + 75, 14, 117, 36, 14, ink, NSFontWeightSemibold);
    if (_modified && _preset >= 0)
        disc(NSMaxX(field) - 10, NSMidY(field), 2.6, gold);
    left(_tr(@"output"), 706, 20, 46, 25, 11, muted, NSFontWeightMedium);
    double db = 20 * std::log10(std::max(.0001, _meter));
    for (int i = 0; i < 24; i++) {
        int c = db > i * 1.75 - 42 ? (i >= 22 ? coral : i >= 19 ? gold : jadeGreen) : stroke;
        fill(rect(755 + 5 * i, 27, 3.5, 10), c, 1);
    }
    NSString* level = db < -60 ? @"−∞ dB" : [NSString stringWithFormat:@"%.0f dB", db];
    label(level, rect(875, 20, 49, 25), 10.5, db >= 0 ? coral : muted, NSTextAlignmentRight,
          NSFontWeightRegular, @"Menlo");
}
- (void)drawFlute:(int)base {
    pipes.paint(_hover, base > kLowestPipe, base < kHighestPipe);
    label(pipeName(_tr, base), NSOffsetRect(NSInsetRect(pipes.field(), 21, 0), 12, 0), 13, ink,
          NSTextAlignmentCenter, NSFontWeightSemibold);
    if (NSEqualRects(_hover, rangeBox()))
        fill(rangeBox(), hover, 6);
    left(_tr(@"range"), 273, 164, 54, 32, 11, muted);
    left(rangeName(base), 331, 164, 85, 32, 12, ink, NSFontWeightMedium);
    for (int i = 0; i < 2; i++) {
        NSRect r = mouthBox(i);
        bool touch = _touch == i;
        bool back = i && (touch ? _touchCC == 29 : _manual.dorsal > 12 && _style == Detached);
        const double v = touch ? _touchValue : (i ? (back ? _manual.dorsal : _manual.roll) : _manual.jet);
        const bool bright = touch || std::abs(v - (i ? 0. : 64.)) > 1;
        int color = bright ? gold : jadeGreen;
        if (NSEqualRects(_hover, r) || touch)
            fill(r, hover, 6);
        double x = NSMinX(r) + 45;
        NSString* name = i ? (back ? _tr(@"back") : _tr(@"roll")) : _tr(@"jet");
        if (touch && i && !back)
            name = [NSString stringWithFormat:@"%.0f Hz", hand::flutterHz(_touchSpeed / 127., false)];
        label(name, rect(NSMinX(r) - 2, 166, 39, 28), touch && i ? 10 : 11.5, bright ? ink : 0xbbd1c7);
        fill(rect(x, 178.5, 80, 3), 0x405255, 1.5);
        if (!i)
            line(x + 40, 175, x + 40, 185, 0x739a8c);
        double tip = x + 80 * v / 127.;
        line(i ? x : x + 40, 180, tip, 180, color, 2.5);
        disc(tip, 180, touch ? 5.4 : 4.2, color);
    }
    double covered = coverage(_finger, base);
    if (_flow > .016) {
        disc(194, boreY, 12.6 + _flow * 5., 0xffd48a, .22 * _flow);
        disc(194, boreY, 4 + _flow * 5., 0xffd48a, .11 + .34 * _flow);
    }
    for (int i = 0; i < 6; i++) {
        if (NSPointInRect(NSMakePoint(holeX[i], boreY), _hover))
            border(rect(holeX[i] - 12, boreY - 12, 24, 24), 0xffedc8, 12, .94);
        if (covered > i) {
            double amount = std::min(1., covered - i);
            disc(holeX[i], boreY, 9.5, 0xdaaa68, amount);
            disc(holeX[i], boreY, 6.8, 0x53321c, amount);
            disc(holeX[i], boreY, 2. + 2. * amount, 0xffe1a6, amount);
        }
    }
    NSString* info = _note >= 0
                         ? [NSString stringWithFormat:@"%@  %@", pitchName(_note), _tr.techniques[_style]]
                         : _tr(@"tryHoles");
    if (_bending && _key >= 0) {
        int span = std::array<int, 3>{2, 5, 12}[int(_values[BendRange])];
        info = [NSString stringWithFormat:@"%@  %+.2f st", pitchName(_key), span * _wheel / 8192.];
    }
    label(info, rect(712, 164, 108, 32), 11.5, _note >= 0 ? gold : muted);
    fill(motionPage(), _showDetail ? 0x22463f : NSEqualRects(_hover, motionPage()) ? hover : elevated, 7);
    border(motionPage(), _showDetail ? jadeGreen : edge, 7, .70);
    slidersIcon(842, 180, _showDetail ? jadeGreen : muted);
    left(_showDetail ? _tr(@"basic") : _tr(@"details"), 858, 164, 62, 32, 12, _showDetail ? jadeGreen : ink,
         NSFontWeightMedium);
}
- (void)drawDetails {
    line(544, 227, 544, 325, stroke);
    line(815, 227, 815, 325, stroke);
    for (int i = 0; i < detailCount; ++i) {
        double x = extraX(i);
        int v = _detail.value[i];
        bool changed = v != PlayingDetail{}.value[i];
        label(_tr.details[i], rect(x - 30, 223, 60, 20), 12.1, ink);
        bool focus = _dragDetail == i || NSPointInRect(NSMakePoint(x, 280), _hover);
        knob(x, 278, v / 127., i < 8 ? 5 : 1, focus, i != 4 && i != 5 && i != 8);
        NSString* value = [NSString stringWithFormat:@"CC%d  %d", detailCC[i], v];
        if (i == 10 && _dragDetail == i) {
            double f = 3.13 * std::exp2(1.14 * (v - 64) / (v < 64 ? 64. : 63.));
            value = [NSString stringWithFormat:@"%.2f kHz", f];
        }
        label(value, rect(x - 32, 307, 64, 21), 10.6,
              _dragDetail == i ? ink
              : changed        ? jadeGreen
                               : muted,
              NSTextAlignmentCenter, NSFontWeightRegular, @"Menlo");
    }
    for (int i = 0; i < 3; ++i) {
        NSRect r = voicingBox(i);
        bool selected = !(_detail != poses[i]) && i != 2;
        fill(r, selected ? 0x264b43 : NSEqualRects(r, _hover) ? hover : elevated, 5);
        border(r, selected ? 0x83b398 : stroke, 5, .8);
        label(_tr.profiles[i], r, 12, i == 2 ? muted : jadeGreen);
    }
}
- (void)drawControls:(int)base {
    for (int i = 0; i < nKnobs; i++) {
        int j = order[i];
        bool controlled = _cc[j] >= 0 && i != _drag;
        double x = kx(i), v = controlled ? _cc[j] : _values[j];
        if (i == 5 || i == 10)
            line(x - 33.5, 227, x - 33.5, 325, stroke);
        NSString* caption = _tr.knobs[i];
        if (j == Depth && _style == TripleTongue)
            caption = _tr(@"rhythm");
        if (j == Glide && _style == Chop)
            caption = _tr(@"stagger");
        if (j == Depth && _style == Chop)
            caption = _tr(@"starting");
        if (j == Depth && (_style == ShortTurn || _style == Turn || _style == Tap || _style == WideTrill))
            caption = _tr(@"interval");
        label(caption, rect(x - 27, 223, 54, 20), 12, ink);
        knob(x, 278, v, i, i == _drag || NSPointInRect(NSMakePoint(x, 280), _hover));
        if (controlled) {
            // A pale dot keeps the stored value visible behind the live CC.
            double a = (135 + 270 * _values[j]) * panelPi / 180;
            disc(x + 23 * std::cos(a), 278 + 23 * std::sin(a), 2.35, ink);
        }
        label(knobText(_tr, j, v, _style, base), rect(x - 32, 307, 64, 21), 11.5,
              i == _drag   ? ink
              : controlled ? jadeGreen
                           : muted,
              NSTextAlignmentCenter, NSFontWeightRegular, @"Menlo");
    }
}
- (void)drawTechniques {
    line(24, 340.5, W - 24, 340.5, stroke);
    for (int i = 0; i < ArtCount; i++) {
        NSRect r = artBox(i);
        bool on = i == _style, lit = NSEqualRects(_hover, r);
        fill(r, on ? jadeGreen : lit ? hover : surface, 6);
        if (!on)
            border(r, lit ? 0x73938d : stroke, 6, lit ? 1 : .52);
        label(_tr.techniques[i], rect(NSMinX(r) + 2, NSMinY(r) + 4, NSWidth(r) - 4, 21), 13,
              on ? 0x102d26 : ink, NSTextAlignmentCenter, NSFontWeightSemibold);
        int slot = slotFor(i);
        int secondary = on ? 0x294f47 : muted;
        if (slot < 12) {
            NSString* shortcut = [@"1234567890-=" substringWithRange:NSMakeRange(slot, 1)];
            label(shortcut, rect(NSMidX(r) - 24, NSMinY(r) + 25, 14, 17), 10.5, secondary);
            disc(NSMidX(r) - 5, NSMinY(r) + 33.5, 1, secondary, .7);
        }
        label(pitchName(24 + i), NSMakeRect(NSMinX(r) + (slot < 12 ? 10 : 0), NSMinY(r) + 25, NSWidth(r), 17),
              10.5, secondary);
    }
    left(_tr(@"octave"), 24, 470, 30, 27, 11.5, muted);
    for (int direction : {-1, 1}) {
        auto r = octaveStep(direction);
        bool end = _oct == (direction < 0 ? 48 : 96);
        if (!end && NSEqualRects(r, _hover))
            fill(r, elevated, 6);
        chevron(NSMidX(r), NSMidY(r), direction, end ? edge : muted, 3.5);
    }
    label(pitchName(_oct), rect(78, 471, 36, 26), 12, ink, NSTextAlignmentCenter, NSFontWeightMedium);
    NSString* help = _style == Normal
                         ? (self.exampleHandler ? _tr(@"help.live") : _tr(@"help.plugin"))
                         : [NSString stringWithFormat:@"MIDI %d    ·    %@", 24 + _style, _tr.hints[_style]];
    left(help, 149, 470, 648, 27, 11.5, muted);
    if (NSEqualRects(_hover, bendBox()))
        fill(bendBox(), elevated, 6);
    label(_tr(@"bend"), rect(812, 471, 36, 26), 11.5, muted);
    label(_tr.bends[int(_values[BendRange])], rect(846, 471, 58, 26), 11.5, ink, NSTextAlignmentCenter,
          NSFontWeightMedium);
    chevron(915, 484, 0, muted, 3.5);
}
- (void)drawPiano:(int)base {
    for (int b = 0; b < 2; b++)
        for (int i = 0; i < 22 - b; i++) {
            if (b && whiteKey(i + 1, _pianoStart) - whiteKey(i, _pianoStart) < 2)
                continue;
            int k = whiteKey(i, _pianoStart) + b;
            bool on = k == _note || k == _key;
            NSRect r = b ? black(i) : white(i);
            if (b)
                fill(NSOffsetRect(r, 0, 2), 0x000000, 3, .34);
            grad(r, on ? 0x4caa8b : b ? 0x0e1518 : 0xcbd2cd, on ? 0xa4eed0 : b ? 0x253035 : 0xf1f0e8, 3);
            if (b) {
                border(r, 0x071012, 3);
                line(NSMinX(r) + 3, NSMaxY(r) - 4, NSMaxX(r) - 3, NSMaxY(r) - 4, 0x9eb7b5, 1, .3);
            }
            if (!b && !on)
                line(NSMinX(r) + 1, keyboardY + 82, NSMaxX(r) - 1, keyboardY + 82, 0xb9c1bd);
            if (!on && (k < base || k > base + kPipeSpan))
                fill(r, 0x21302e, 3, b ? .22 : .175);
            if (k == base)
                disc(NSMidX(r), NSMaxY(r) - 29, 2.5, b ? gold : 0x277664);
            NSString* s = @"";
            if (k >= _oct && k < _oct + (int)hardware.length)
                s = [[hardware substringWithRange:NSMakeRange(k - _oct, 1)] uppercaseString];
            else if (k % 12 == 0 || (!b && i == 0) || k == kMaxNote)
                s = pitchName(k);
            label(s, rect(NSMinX(r), NSMaxY(r) - 25, r.size.width, 20), 11, b && !on ? 0xc1cfcc : 0x40504c);
        }
}
- (void)hit:(int)k velocity:(int)v {
    if (k == _key)
        return;
    if (k >= 0)
        _host->midi(0x90, k, v);
    if (_key >= 0)
        _host->midi(0x80, _key, 0);
    _key = k;
    self.needsDisplay = YES;
}
- (void)playAt:(NSPoint)pt {
    if (_mouth) {
        int i = holeHit(pt);
        if (i < 0)
            return;
        constexpr int scale[] = {0, 2, 4, 5, 7, 9};
        [self hit:self.pipeBase + scale[5 - i] velocity:95];
    } else {
        int k = piano(pt, _pianoStart);
        if (k >= 0)
            [self hit:k velocity:std::clamp(int(66 + (pt.y - keyboardY) * .74), 50, 127)];
    }
}
- (void)touchAt:(NSPoint)pt {
    double x = NSMinX(mouthBox(_touch)) + 45;
    const int v = int(std::lround(127. * std::clamp((pt.x - x) / 80., 0., 1.)));
    if (v != _touchValue) {
        _touchValue = v;
        _host->midi(0xb0, _touchCC, v);
    }
    if (_touchCC == 30) {
        int rate = int(std::round(std::clamp(_previous.speed + (_firstY - pt.y) * .82, 0., 127.)));
        if (rate != _touchSpeed) {
            _host->midi(0xb0, 31, rate);
            _touchSpeed = rate;
        }
    }
    [self setNeedsDisplayInRect:mouthBox(_touch)];
}
- (void)mouseDown:(NSEvent*)e {
    [self.window makeFirstResponder:self];
    NSPoint pt = [self convertPoint:e.locationInWindow fromView:nil];
    if (NSPointInRect(pt, languageBox())) {
        [self openMenu:self.languageMenu below:languageBox()];
        return;
    }
    if (NSPointInRect(pt, motionPage())) {
        _showDetail = !_showDetail;
        [self.window invalidateCursorRectsForView:self];
        self.needsDisplay = YES;
        return;
    }
    if (_showDetail && pt.y >= 218 && pt.y <= 341) {
        for (int i = 0; i < 3; ++i)
            if (NSPointInRect(pt, voicingBox(i))) {
                _detail = poses[i];
                for (int j = 0; j < detailCount; ++j)
                    _host->midi(0xb0, detailCC[j], _detail.value[j]);
                self.needsDisplay = YES;
                return;
            }
        for (int i = 0; i < detailCount; i++)
            if (std::abs(pt.x - extraX(i)) <= 32.2) {
                if (e.clickCount >= 2) {
                    _detail.value[i] = PlayingDetail{}.value[i];
                    _host->midi(0xb0, detailCC[i], _detail.value[i]);
                    self.needsDisplay = YES;
                    return;
                }
                _dragDetail = i;
                _downY = pt.y;
                _start = _detail.value[i];
                self.needsDisplay = YES;
                return;
            }
        return;
    }
    for (int i = 0; i < 2; i++)
        if (NSPointInRect(pt, mouthBox(i))) {
            _touch = i;
            _previous = _host->performance();
            _touchCC = i ? ((e.modifierFlags & NSEventModifierFlagOption) ? 29 : 30) : 13;
            _touchValue = -1;
            _touchSpeed = _previous.speed;
            _firstY = pt.y;
            [self touchAt:pt];
            return;
        }
    if (NSPointInRect(pt, sounds.frame)) {
        const BOOL keep = (e.modifierFlags & NSEventModifierFlagOption) != 0;
        if (int step = sounds.directionAt(pt)) {
            int from = [self factoryIndex];
            if (from < 0 && step < 0)
                from = 0;
            [self recall:(from + step + kPresetCount) % kPresetCount keepPipe:keep];
        } else
            [self openMenu:[self soundMenuKeepingPipe:keep] below:sounds.field()];
        return;
    }
    if (NSPointInRect(pt, rangeBox())) {
        [self fitKeyboardForBase:self.pipeBase moveTypingKeys:YES];
        return;
    }
    if (NSPointInRect(pt, pipes.frame)) {
        if (int step = pipes.directionAt(pt))
            self.pipeBase = self.pipeBase + step;
        else
            [self showPipes];
        return;
    }
    for (int i = 0; i < ArtCount; i++)
        if (NSPointInRect(pt, artBox(i))) {
            if (e.modifierFlags & NSEventModifierFlagOption)
                _host->midi(0xb0, 28, 24 + i);
            else {
                [self change:Technique value:i];
                _style = i;
                if (e.clickCount == 2 && self.exampleHandler)
                    self.exampleHandler(i);
            }
            return;
        }
    for (int i = 0; i < nKnobs; i++)
        if (NSPointInRect(pt, rect(kx(i) - 29, 222, 58, 114))) {
            int j = order[i];
            if (e.clickCount >= 2) {
                [self change:j value:[self storedValue:j]];
                return;
            }
            _drag = i;
            _downY = pt.y;
            _start = _cc[j] >= 0 ? _cc[j] : _values[j];
            _host->gesture(j, true);
            if (_cc[j] >= 0) {
                _values[j] = _cc[j];
                _cc[j] = -1;
                _host->set(j, _values[j]);
            }
            self.needsDisplay = YES;
            return;
        }
    if (NSPointInRect(pt, bendBox())) {
        [self showBendMenu];
        return;
    }
    for (int direction : {-1, 1})
        if (NSPointInRect(pt, octaveStep(direction))) {
            _oct = std::clamp(_oct + 12 * direction, 48, 96);
            _pianoStart = defaultStart(_oct);
            self.needsDisplay = YES;
            return;
        }
    _mouth = holeHit(pt) >= 0;
    if (_mouth || pt.y >= keyboardY - 1) {
        [self playAt:pt];
        _bending = _key >= 0 && (e.modifierFlags & NSEventModifierFlagOption);
        _bendOrigin = pt.x;
        _wheel = 0;
    }
}
- (void)mouseDragged:(NSEvent*)e {
    NSPoint pt = [self convertPoint:e.locationInWindow fromView:nil];
    if (_dragDetail >= 0) {
        double scale = (e.modifierFlags & NSEventModifierFlagShift) ? 750. : 155.;
        int v = std::clamp(int(std::lround(_start + 127. * (_downY - pt.y) / scale)), 0, 127);
        if (_detail.value[_dragDetail] != v) {
            _detail.value[_dragDetail] = v;
            _host->midi(0xb0, detailCC[_dragDetail], v);
            [self setNeedsDisplayInRect:rect(24, 216, 904, 121)];
        }
        return;
    }
    if (_touch >= 0) {
        [self touchAt:pt];
        return;
    }
    if (_drag >= 0) {
        int j = order[_drag];
        double scale = (e.modifierFlags & NSEventModifierFlagShift) ? 750. : 155.;
        _values[j] = bounded(j, _start + (_downY - pt.y) / scale);
        _host->set(j, _values[j]);
        self.needsDisplay = YES;
    } else if (_key >= 0 && _bending) {
        // One hand can play a continuous glissando without crossing
        // the neighbouring key. Send normal 14-bit MIDI pitch bend.
        int wheel = int(std::round(8192. * std::clamp((pt.x - _bendOrigin) / 118., -1., 1.)));
        wheel = std::clamp(wheel, -8192, 8191);
        if (wheel != _wheel) {
            _wheel = wheel;
            int b = wheel + 8192;
            _host->midi(0xe0, b & 127, b >> 7);
            self.needsDisplay = YES;
        }
    } else if (_key >= 0)
        [self playAt:pt];
}
- (void)endTouch {
    if (_dragDetail >= 0) {
        _dragDetail = -1;
        self.needsDisplay = YES;
    }
    if (_touch >= 0) {
        _host->midi(0xb0, _touchCC,
                    _touchCC == 13   ? _previous.jet
                    : _touchCC == 29 ? _previous.dorsal
                                     : _previous.roll);
        if (_touchCC == 30 && _touchSpeed != _previous.speed)
            _host->midi(0xb0, 31, _previous.speed);
        [self setNeedsDisplayInRect:mouthBox(_touch)];
        _touch = -1;
    }
    if (_key >= 0)
        [self hit:-1 velocity:0];
    if (_bending && _wheel)
        _host->midi(0xe0, 0, 64);
    _bending = false;
    _wheel = 0;
}
- (void)mouseUp:(NSEvent*)e {
    if (_drag >= 0) {
        _host->gesture(order[_drag], false);
        _drag = -1;
        self.needsDisplay = YES;
    }
    [self endTouch];
}
- (void)keyDown:(NSEvent*)e {
    if (e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) {
        [super keyDown:e];
        return;
    }
    NSString* s = e.charactersIgnoringModifiers.lowercaseString;
    if (e.isARepeat)
        return;
    if (e.keyCode == 49 && (e.modifierFlags & NSEventModifierFlagOption)) {
        _host->midi(0xb0, 80, 105);
        _host->midi(0xb0, 80, 0);
        return;
    }
    if ([s isEqual:@" "] && self.exampleHandler) {
        self.exampleHandler(_style);
        return;
    }
    if (e.modifierFlags & NSEventModifierFlagOption) {
        NSRange slot = [@"1234567890-=" rangeOfString:s ?: @""];
        if (s.length == 1 && slot.location != NSNotFound) {
            _host->midi(0xb0, 28, 24 + arts[slot.location]);
            return;
        }
        if (s.length != 1 || [hardware rangeOfString:s].location == NSNotFound) {
            [super keyDown:e];
            return;
        }
    }
    if ([s isEqual:@","] || [s isEqual:@"."]) {
        self.pipeBase = self.pipeBase + ([s isEqual:@","] ? -1 : 1);
        return;
    }
    if ([s isEqual:@"/"]) {
        [self showPipes];
        return;
    }
    if ([s isEqual:@"z"] || [s isEqual:@"x"]) {
        _oct = std::clamp(_oct + ([s isEqual:@"z"] ? -12 : 12), 48, 96);
        _pianoStart = defaultStart(_oct);
        self.needsDisplay = YES;
        return;
    }
    NSRange pos = [hardware rangeOfString:s ?: @""];
    if (pos.location != NSNotFound && s.length == 1) {
        int k = _oct + int(pos.location);
        if (k > kMaxNote)
            return;
        _held[@(e.keyCode)] = @(k);
        _host->midi(0x90, k,
                    (e.modifierFlags & NSEventModifierFlagOption)  ? 64
                    : (e.modifierFlags & NSEventModifierFlagShift) ? 117
                                                                   : 87);
        return;
    }
    NSRange slot = [@"1234567890-=" rangeOfString:s ?: @""];
    if (s.length == 1 && slot.location != NSNotFound) {
        int a = arts[slot.location];
        [self change:Technique value:a];
        _style = a;
        return;
    }
    if (e.keyCode == 53) {
        [self releaseKeys];
        _host->midi(0xb0, 120, 0);
        return;
    }
    [super keyDown:e];
}
- (void)keyUp:(NSEvent*)e {
    NSNumber* n = _held[@(e.keyCode)];
    if (n) {
        _host->midi(0x80, n.intValue, 0);
        [_held removeObjectForKey:@(e.keyCode)];
    } else
        [super keyUp:e];
}
- (void)releaseKeys {
    for (NSNumber* n in _held.allValues)
        _host->midi(0x80, n.intValue, 0);
    [_held removeAllObjects];
    [self endTouch];
}
- (BOOL)resignFirstResponder {
    [self releaseKeys];
    return [super resignFirstResponder];
}
@end

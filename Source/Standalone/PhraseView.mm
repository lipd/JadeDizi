#import "PhraseView.h"
#include <algorithm>
#include <array>
#include <cmath>

@implementation JadePhraseView {
    struct Stroke {
        double begin, end;
        int key, velocity;
    };
    std::vector<Stroke> _strokes;
    std::vector<double> _bounds;
    double _duration, _now;
    int _lowest, _highest;
    NSImage* _ink;
}
- (BOOL)acceptsFirstResponder {
    return NO;
}
- (void)resetCursorRects {
    if (self.available)
        [self addCursorRect:self.bounds cursor:NSCursor.pointingHandCursor];
}
- (void)setAvailable:(BOOL)v {
    if (v == _available)
        return;
    _available = v;
    self.alphaValue = v ? 1. : .48;
    [self.window invalidateCursorRectsForView:self];
}
- (void)setTrack:(const jade::Sequence&)track cues:(const std::vector<double>&)cues {
    _strokes.clear();
    _bounds = cues;
    _duration = (track.empty() ? 0. : track.back().seconds) + jade::kRenderTail;
    _lowest = 128;
    _highest = 0;
    std::array<int, 128> held{};
    for (const jade::Event& e : track) {
        if (e.data1 < jade::kMinNote || e.data1 > jade::kMaxNote)
            continue;
        const int type = e.status & 240;
        if (type != 0x80 && type != 0x90)
            continue;
        const int key = e.data1;
        if (held[key]) {
            _strokes.at(held[key] - 1).end = e.seconds;
            held[key] = 0;
        }
        if (type == 0x90 && e.data2 > 0) {
            _strokes.push_back({e.seconds, e.seconds + .24, key, e.data2});
            held[key] = int(_strokes.size());
            _lowest = std::min(_lowest, key);
            _highest = std::max(_highest, key);
        }
    }
    if (_highest == _lowest) {
        --_lowest;
        ++_highest;
    }
    _now = 0;
    // The strip is fixed size. Cache its notes so that the moving playhead
    // never causes an O(note count) redraw in the audio display timer.
    NSSize sz = self.bounds.size;
    _ink = [[NSImage alloc] initWithSize:sz];
    [_ink lockFocus];
    [[NSColor colorWithSRGBRed:.095 green:.163 blue:.163 alpha:1] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:self.bounds xRadius:5 yRadius:5] fill];
    const double ratio = (sz.width - 12) / _duration;
    for (auto& n : _strokes) {
        double x = 6 + ratio * n.begin;
        double y = 4.9 + (sz.height - 12) * (n.key - _lowest) / double(_highest - _lowest);
        double w = std::max(1.45, (n.end - n.begin) * ratio - .41);
        [[NSColor colorWithSRGBRed:.58 green:.81 blue:.72 alpha:.35 + .51 * n.velocity / 127.] setFill];
        NSRectFillUsingOperation(NSMakeRect(x, y, w, 2.15), NSCompositingOperationSourceOver);
    }
    for (double start : _bounds)
        if (start > 0) {
            double x = 6 + ratio * start;
            [[NSColor colorWithSRGBRed:.96 green:.78 blue:.51 alpha:.47] setFill];
            NSRectFillUsingOperation(NSMakeRect(x, 2, .77, sz.height - 4), NSCompositingOperationSourceOver);
            [[NSColor colorWithSRGBRed:.96 green:.78 blue:.51 alpha:.96] setFill];
            NSRectFill(NSMakeRect(x - .85, sz.height - 4, 2.65, 2.65));
        }
    [_ink unlockFocus];
    self.needsDisplay = YES;
}
- (void)follow:(double)seconds {
    if (seconds == _now)
        return;
    _now = seconds;
    self.needsDisplay = YES;
}
- (void)drawRect:(NSRect)d {
    NSRect r = self.bounds;
    [_ink drawInRect:r];
    double x = 6 + (r.size.width - 12) * std::clamp(_now / std::max(.001, _duration), 0., 1.);
    [[NSColor colorWithSRGBRed:.31 green:.62 blue:.55 alpha:.12] setFill];
    NSRectFillUsingOperation(NSMakeRect(3, 2, x - 3, r.size.height - 4), NSCompositingOperationSourceOver);
    [[NSColor colorWithSRGBRed:.95 green:.83 blue:.60 alpha:1] setFill];
    NSRectFill(NSMakeRect(std::floor(x) - .5, 2, 1.5, r.size.height - 4));
}
- (void)mouseDown:(NSEvent*)event {
    if (!self.available || !self.seek || _strokes.empty())
        return;
    double x = [self convertPoint:event.locationInWindow fromView:nil].x;
    double pos = std::clamp((x - 6) / (self.bounds.size.width - 12), 0., 1.) * _duration;
    // Land on a real attack, including the start of a sustained note.
    auto next = std::upper_bound(_strokes.begin(), _strokes.end(), pos,
                                 [](double t, const Stroke& n) { return t < n.begin; });
    if (next == _strokes.begin()) {
        self.seek(0);
        return;
    }
    const auto& before = *(next - 1);
    self.seek((next == _strokes.end() || pos <= before.end || pos - before.begin < next->begin - pos)
                  ? before.begin
                  : next->begin);
}
@end

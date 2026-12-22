// Exercise the Windows layout and input model through an offscreen Cocoa canvas.
// This deliberately does not stand in for testing the actual HWND/GDI+ backend.
#import <Cocoa/Cocoa.h>
#include "LiveCore.h"
#include "../Source/Windows/Artwork.h"
#include <cassert>
#include <cstdio>

namespace {
using namespace jade;
using namespace jade::surface;
NSColor* rgb(int value, double a = 1) {
    return [NSColor colorWithSRGBRed:((value >> 16) & 255) / 255.
                               green:((value >> 8) & 255) / 255.
                                blue:(value & 255) / 255.
                               alpha:a];
}
struct CanvasTest final : Canvas {
    void rect(Box b, int col, double radius, int bottom) override {
        auto* path = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(b.x, b.y, b.w, b.h)
                                                     xRadius:radius
                                                     yRadius:radius];
        if (bottom >= 0) {
            auto* g = [[NSGradient alloc] initWithStartingColor:rgb(col) endingColor:rgb(bottom)];
            [g drawInBezierPath:path angle:90];
        } else {
            [rgb(col) setFill];
            [path fill];
        }
    }
    void disc(double x, double y, double r, int col, double a) override {
        [rgb(col, a) setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x - r, y - r, 2 * r, 2 * r)] fill];
    }
    void line(double x, double y, double u, double v, int col, double w, double a) override {
        auto* path = [NSBezierPath bezierPath];
        [path moveToPoint:NSMakePoint(x, y)];
        [path lineToPoint:NSMakePoint(u, v)];
        path.lineWidth = w;
        [rgb(col, a) setStroke];
        [path stroke];
    }
    void arc(double x, double y, double start, double sweep, int col, double w) override {
        auto* path = [NSBezierPath bezierPath];
        [path appendBezierPathWithArcWithCenter:NSMakePoint(x, y)
                                         radius:23
                                     startAngle:start
                                       endAngle:start + sweep
                                      clockwise:sweep < 0];
        path.lineWidth = w;
        [rgb(col) setStroke];
        [path stroke];
    }
    void label(Box b, const Text& value, double size, int col, bool bold) override {
        if (value.empty())
            return;
        NSString* s = [[NSString alloc] initWithBytes:value.data()
                                               length:value.size() * 4
                                             encoding:NSUTF32LittleEndianStringEncoding];
        assert(s && ![s isEqualToString:@"—"]);
        while (size >= 9.5) {
            auto* f = bold ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size];
            NSDictionary* attrs = @{NSFontAttributeName : f, NSForegroundColorAttributeName : rgb(col)};
            NSSize n = [s sizeWithAttributes:attrs];
            if (n.width <= b.w || size <= 9.5) {
                if (n.width > b.w)
                    std::fprintf(stderr, "over-wide label: %s\n", s.UTF8String);
                [s drawAtPoint:NSMakePoint(b.cx() - n.width * .5, b.cy() - n.height * .5)
                    withAttributes:attrs];
                return;
            }
            size -= .5;
        }
    }
    void scenery() override { bamboo(*this); }
};
struct Test final : Surface {
    using Surface::Surface;
    int selected = -1;
    int menu(const List& entries, int, Box) override {
        assert(selected >= 0 && size_t(selected) < entries.size());
        return selected;
    }
    void snap(NSString* path) {
        NSImage* picture = [[NSImage alloc] initWithSize:NSMakeSize(W, H)];
        [picture lockFocusFlipped:YES];
        CanvasTest c;
        draw(c);
        [picture unlockFocus];
        auto* bitmap = [NSBitmapImageRep imageRepWithData:picture.TIFFRepresentation];
        auto* png = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        assert([png writeToFile:path atomically:YES]);
    }
};
void test() {
    auto core = std::make_shared<LiveCore>();
    core->prepare(48000, 1. / 48000);
    float left[256]{}, right[256]{};
    uint64_t clock = 100;
    auto render = [&]() {
        core->process(left, right, 256, clock);
        clock += 256;
        assert(!core->error);
    };
    LiveHost host(core);
    Test panel(host, nullptr);
    auto tap = [&](Box box, bool alt = false) {
        panel.press({box.cx(), box.cy()}, alt, false);
        panel.up();
        render();
    };
    for (int i = 0; i < kPresetCount; ++i) {
        panel.selected = i;
        tap(preset);
        assert(panel.exact() == i);
    }
    for (int i = 0; i < kPipeCount; ++i) {
        panel.selected = i;
        tap(pipeBox);
        assert(panel.base() == i + kLowestPipe);
    }
    panel.selected = 0;
    tap(preset);
    for (int i = 0; i < ArtCount; ++i) {
        tap(artBox(i));
        assert(core->art == arts[i]);
    }
    tap(artBox(0));
    panel.press({743, 110}, false, false);
    render();
    assert(core->note == panel.base() && host.finger() > 0);
    panel.up();
    render();
    assert(core->note < 0);
    panel.press({331, 573}, false, false);
    render();
    assert(core->note >= 48);
    panel.move({411, 573}, false);
    render();
    panel.release();
    render();
    assert(core->note < 0);
    panel.key('A', true, false, false);
    render();
    tap(artBox(slotFor(Trill)), true);
    assert(core->art == Trill);
    tap(artBox(0), true);
    assert(core->art == Normal);
    for (int i = 0; i < 4; ++i) {
        panel.selected = i + 1;
        tap(language);
        assert(panel.lang() == i);
        panel.snap([NSString stringWithFormat:@"Build/Layout-%d.png", i]);
        tap(page);
        panel.snap([NSString stringWithFormat:@"Build/Details-%d.png", i]);
        tap(page);
    }
    panel.release();
    render();
    assert(core->note < 0);
    tap(page);
    for (int i = 0; i < 3; ++i) {
        tap(pose(i));
        assert(!(host.detail() != poses[i]));
    }
    tap(page);
    panel.press({53, 270}, false, false);
    panel.move({53, 250}, false);
    panel.up();
    render();
    assert(host.get(Breath) > kParams[Breath].initial);
    panel.press({53, 270}, false, true);
    render();
    assert(host.get(Breath) == kParams[Breath].initial);

    // A future packet must not delay an earlier packet. Capture both offsets.
    core->record(true);
    core->packet(clock + 417, 0x804c00);
    core->packet(clock + 111, 0x904c63);
    render();
    assert(core->note == 76);
    render();
    assert(core->note < 0);
    core->record(false);
    render();
    Sequence take;
    core->update(take);
    int count = 0;
    for (const auto& e : take)
        if (e.data1 == 76) {
            assert(std::llround(e.seconds * 48000) == (count ? 417 : 111));
            ++count;
        }
    assert(count == 2 && core->recordDone);
    core->start(&take);
    render();
    assert(core->note == 76);
    core->start(nullptr);
    render();
    assert(core->note < 0 && !core->isPlaying);
    core->packet(clock + 256, 0x904c63);
    core->disconnect();
    render();
    render();
    assert(core->note < 0);
    std::puts(
        "PASS  portable Windows UI model, four catalogs, gesture input, timed recording, stop and disconnect");
}
} // namespace
int main() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        test();
    }
}

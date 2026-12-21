#pragma once
#import "PanelLayout.h"
#include <algorithm>

namespace jade::ui {
inline void languageButton(NSString* name, bool lit) {
    auto r = languageBox();
    if (lit)
        fill(r, hover, 6);
    double x = NSMinX(r) + 14, y = NSMidY(r);
    int color = lit ? jadeGreen : muted;
    [rgb(color) setStroke];
    for (double radius : {6.5, 3.}) {
        auto outline = [NSBezierPath bezierPathWithOvalInRect:rect(x - radius, y - 6.5, 2 * radius, 13)];
        outline.lineWidth = 1;
        [outline stroke];
    }
    line(x - 6, y, x + 6, y, color);
    label(name, rect(x + 8, y - 12, 55, 24), 11.5, lit ? ink : muted, NSTextAlignmentCenter,
          NSFontWeightMedium);
    chevron(NSMaxX(r) - 11, y, 0, color, 3.2);
}
inline void knob(double x, double y, double v, int index, bool active, bool bipolar = false) {
    int col = index >= 5 && index < 10 ? gold : jadeGreen;
    auto ring = [&](double a, double b, int color, double width) {
        if (std::abs(a - b) < .01)
            return;
        NSBezierPath* p = [NSBezierPath bezierPath];
        [p appendBezierPathWithArcWithCenter:NSMakePoint(x, y)
                                      radius:23
                                  startAngle:a
                                    endAngle:b
                                   clockwise:b < a];
        [rgb(color) setStroke];
        p.lineWidth = width;
        p.lineCapStyle = NSLineCapStyleRound;
        [p stroke];
    };
    double theta = 135 + 270 * v;
    ring(135, 405, 0x354347, 2.4);
    ring((bipolar || order[index] == Tune) ? 270 : 135, theta, col, active ? 3.4 : 2.4);
    disc(x, y + 1.7, 19, 0x030708, .7);
    grad(rect(x - 18.5, y - 18.5, 37, 37), active ? 0x557277 : 0x3e5054, 0x1a2427, 18.5);
    border(rect(x - 18.5, y - 18.5, 37, 37), active ? col : 0x78908f, 18.5, active ? .9 : .36);
    disc(x, y, 15, 0x101c20, .21);
    double dx = std::cos(theta * panelPi / 180), dy = std::sin(theta * panelPi / 180);
    line(x + dx * 7.5, y + dy * 7.5, x + dx * 15, y + dy * 15, col, 2.15);
}
inline void landscape() {
    // Keep the image behind the instrument. The controls below sit on an opaque surface.
    NSRect scene = rect(0, 64, W, 91);
    [NSGraphicsContext saveGraphicsState];
    [path(scene) addClip];
    grad(scene, 0x172b30, 0x46635d);
    for (int j = 0; j < 4; ++j) {
        NSBezierPath* p = [NSBezierPath bezierPath];
        [p moveToPoint:NSMakePoint(-1, 156)];
        for (int i = 0; i <= W + 2; i += 2) {
            double u = i + 153 * j;
            double top = 112 + 14 * j + 14 * std::sin(.014 * u + .7) + 5 * std::cos(.041 * u) +
                         1.6 * std::cos(.117 * u) + .6 * std::sin(.6 * u) + 4 * std::cos(.032 * u);
            [p lineToPoint:NSMakePoint(i, top)];
        }
        [p lineToPoint:NSMakePoint(W + 2, 156)];
        [p closePath];
        [rgb(0x0a2024, .23 + j * .11) setFill];
        [p fill];
    }
    [NSGraphicsContext restoreGraphicsState];
    fill(rect(0, 155, W, 50), 0x152023);
    fill(rect(0, 205, W, 1), stroke);
    fill(rect(0, 64, W, 1), 0xb1d6ce, 0, .09);
}
inline void bamboo() {
    NSRect r = rect(46, boreY - 17, 856, 34);
    [NSGraphicsContext saveGraphicsState];
    NSShadow* shadow = [NSShadow new];
    shadow.shadowOffset = NSMakeSize(0, -7);
    shadow.shadowBlurRadius = 10;
    shadow.shadowColor = rgb(0, .48);
    [shadow set];
    fill(r, 0x38201a, 7);
    [NSGraphicsContext restoreGraphicsState];
    NSGradient* g = [[NSGradient alloc]
        initWithColorsAndLocations:rgb(0x5d301c), 0., rgb(0xa76a38), .12, rgb(0xebc58c), .27, rgb(0xc99056),
                                   .44, rgb(0xa76634), .59, rgb(0x70391f), .87, rgb(0x482719), 1., nil];
    [g drawInBezierPath:path(r, 7) angle:90];
    uint32_t seed = 20319;
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 9) / 8388608.;
    };
    for (int i = 0; i < 530; i++) {
        double x = 52 + rnd() * 807, y = boreY - 16 + rnd() * 31;
        line(x, y, std::min(895., x + 12 + 96 * rnd()), y + .34 * rnd(), rnd() > .46 ? 0x44200f : 0xffebab,
             .45 + rnd() * .48, .04 + rnd() * .10);
    }
    for (double x : {47., 878.}) {
        grad(rect(x, boreY - 18, 24, 36), 0x66756a, 0x14201d, 5);
        grad(rect(x + 2, boreY - 16, 20, 18), 0x30382f, 0x727965, 3);
        line(x + 2, boreY - 10, x + 22, boreY - 10, 0xf7efd4, 1, .54);
    }
    for (double x : {70., 93., 152., 242., 302., 426., 619., 780., 846., 871.}) {
        double w = x == 93 || x == 846 ? 13 : 8;
        grad(rect(x, boreY - 18, w, 36), 0x302727, 0x181516, 1);
        for (double k = 1; k < w; k += 2)
            line(x + k, boreY - 16, x + k, boreY + 15, 0x926747, .55, .65);
        fill(rect(x, boreY - 12, w, 6), 0xd8b583, 1, .27);
        for (double z : {x - 1, x + w})
            grad(rect(z, boreY - 17.5, 1.35, 35), 0xffdf98, 0x79411b);
    }
    label(@"竹  影", rect(98, boreY - 16, 53, 31), 15, 0x592812, NSTextAlignmentCenter, NSFontWeightRegular,
          @"Songti SC");
    for (double x : {194., 276., 487., 537., 586., 649., 696., 743., 808., 827.}) {
        bool dimo = x == 276;
        double r = x == 194 ? 11.2 : x > 800 ? 5.2 : 8.9;
        disc(x, boreY + 1, r + 1.35, 0xe2ae65);
        disc(x, boreY - .5, r + 1, 0x76451f);
        disc(x, boreY, r, 0x21150e);
        disc(x, boreY - 2, r * .79, 0x0b0f0c);
        if (dimo) {
            fill(rect(x - 14, boreY - 13, 28, 26), 0xf8eac2, 3, .65);
            for (int a = -11; a <= 11; a += 3)
                line(x + a, boreY - 12, x + a - 1.2, boreY + 11, 0xfffadf, .6, .5);
        }
    }
    line(53, boreY - 16, 894, boreY - 16, 0xffebc5, 1, .22);
}
} // namespace jade::ui

#pragma once
#import <Cocoa/Cocoa.h>
#include <algorithm>
#include <cmath>

// Shared by the flipped instrument view and the standalone transport.
namespace jade::ui {
constexpr int bg = 0x101719, surface = 0x192426, elevated = 0x223335, hover = 0x293f40;
constexpr int ink = 0xeff3ed, muted = 0xa2b5b3, stroke = 0x304043, edge = 0x415657;
constexpr int jadeGreen = 0x88dfbf, gold = 0xedc38b, coral = 0xf19b82;
inline NSColor* rgb(int c, CGFloat alpha = 1) {
    return [NSColor colorWithSRGBRed:((c >> 16) & 255) / 255.
                               green:((c >> 8) & 255) / 255.
                                blue:(c & 255) / 255.
                               alpha:alpha];
}
inline NSRect rect(double x, double y, double w, double h) {
    return NSMakeRect(x, y, w, h);
}
inline NSBezierPath* path(NSRect r, double radius = 0) {
    return [NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius];
}
inline void fill(NSRect r, int col, double radius = 0, double alpha = 1) {
    [rgb(col, alpha) setFill];
    [path(r, radius) fill];
}
inline void border(NSRect r, int col, double radius, double alpha = 1) {
    NSBezierPath* p = path(NSInsetRect(r, .5, .5), radius);
    p.lineWidth = 1;
    [rgb(col, alpha) setStroke];
    [p stroke];
}
inline void line(double x, double y, double u, double v, int col, double width = 1, double opacity = 1) {
    NSBezierPath* p = [NSBezierPath bezierPath];
    [p moveToPoint:NSMakePoint(x, y)];
    [p lineToPoint:NSMakePoint(u, v)];
    p.lineWidth = width;
    [rgb(col, opacity) setStroke];
    [p stroke];
}
inline void grad(NSRect r, int a, int b, double radius = 0, double angle = 90) {
    NSGradient* g = [[NSGradient alloc] initWithStartingColor:rgb(a) endingColor:rgb(b)];
    [g drawInBezierPath:path(r, radius) angle:angle];
}
inline void disc(double x, double y, double r, int color, double alpha = 1) {
    [rgb(color, alpha) setFill];
    [[NSBezierPath bezierPathWithOvalInRect:rect(x - r, y - r, 2 * r, 2 * r)] fill];
}
inline void label(NSString* s, NSRect r, double size, int c, NSTextAlignment align = NSTextAlignmentCenter,
                  CGFloat weight = NSFontWeightRegular, NSString* face = nil) {
    if (!s.length)
        return;
    NSMutableParagraphStyle* style = [NSMutableParagraphStyle new];
    style.alignment = align;
    style.lineBreakMode = NSLineBreakByTruncatingTail;
    NSFont* font =
        (face ? [NSFont fontWithName:face size:size] : nil) ?: [NSFont systemFontOfSize:size weight:weight];
    // Fit short translated control labels before truncating user-supplied text.
    double width = [s sizeWithAttributes:@{NSFontAttributeName : font}].width;
    if (size > 10 && width > NSWidth(r) - 1) {
        double fitted = std::max(10., std::floor(2 * size * (NSWidth(r) - 1) / width) * .5);
        font = (face ? [NSFont fontWithName:face size:fitted] : nil)
                   ?: [NSFont systemFontOfSize:fitted weight:weight];
    }
    NSDictionary* attr = @{
        NSFontAttributeName : font,
        NSForegroundColorAttributeName : rgb(c),
        NSParagraphStyleAttributeName : style
    };
    double fh = [s sizeWithAttributes:attr].height;
    r.origin.y += std::round((r.size.height - fh) / 2);
    r.size.height = fh + 1;
    [s drawInRect:r withAttributes:attr];
}
inline void left(NSString* s, double x, double y, double w, double h, double size, int c,
                 CGFloat weight = NSFontWeightRegular) {
    label(s, rect(x, y, w, h), size, c, NSTextAlignmentLeft, weight);
}

// Use the same rounded, point-sized symbols at 1x and 2x. A zero direction points down.
inline void chevron(double x, double y, int dir, int c, double span = 4, bool flipped = true) {
    NSBezierPath* p = [NSBezierPath bezierPath];
    double dx = dir ? span * .52 * dir : 0, dy = dir ? 0 : span * (flipped ? .52 : -.52);
    [p moveToPoint:NSMakePoint(x - dx - (dir ? 0 : span), y - dy - (dir ? span : 0))];
    [p lineToPoint:NSMakePoint(x + dx, y + dy)];
    [p lineToPoint:NSMakePoint(x - dx + (dir ? 0 : span), y - dy + (dir ? span : 0))];
    p.lineWidth = 1.6;
    p.lineJoinStyle = NSLineJoinStyleRound;
    p.lineCapStyle = NSLineCapStyleRound;
    [rgb(c) setStroke];
    [p stroke];
}
inline void listIcon(double x, double y, int c) {
    for (int j : {-4, 0, 4}) {
        disc(x - 5.5, y + j, 1, c);
        fill(rect(x - 2.5, y + j - .75, 9, 1.5), c, .75);
    }
}
inline void slidersIcon(double x, double y, int c) {
    for (int j : {-4, 0, 4}) {
        double u = x + (j == 0 ? 2.5 : -2.5);
        fill(rect(x - 6.5, y + j - .65, 13, 1.3), c, .65);
        disc(u, y + j, 1.7, c);
    }
}
} // namespace jade::ui

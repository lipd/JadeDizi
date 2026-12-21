#import "Transport.h"
#import "Panel.h"
#import "Drawing.h"

namespace jade::studio {
JadeActionButton* button(NSView* owner, CGFloat x, CGFloat width, ButtonIcon icon, id o, SEL action) {
    JadeActionButton* b = [[JadeActionButton alloc] init];
    b.icon = icon;
    b.title = @"";
    b.bordered = NO;
    b.target = o;
    b.action = action;
    b.frame = NSMakeRect(x, 15, width, 34);
    b.font = [NSFont systemFontOfSize:13 weight:NSFontWeightMedium];
    b.focusRingType = NSFocusRingTypeNone;
    [owner addSubview:b];
    return b;
}
} // namespace jade::studio
namespace {
using namespace jade::ui;
void buttonIcon(ButtonIcon icon, double x, double y, int color, bool flipped) {
    switch (icon) {
    case ButtonIcon::Play: {
        auto p = [NSBezierPath bezierPath];
        [p moveToPoint:NSMakePoint(x - 3.5, y - 5)];
        [p lineToPoint:NSMakePoint(x + 5, y)];
        [p lineToPoint:NSMakePoint(x - 3.5, y + 5)];
        [p closePath];
        p.lineJoinStyle = NSLineJoinStyleRound;
        p.lineWidth = 1.5;
        [rgb(color) set];
        [p fill];
        [p stroke];
        break;
    }
    case ButtonIcon::Stop:
        fill(rect(x - 5, y - 5, 10, 10), color, 1.8);
        break;
    case ButtonIcon::Record:
        disc(x, y, 5, color);
        break;
    case ButtonIcon::Import:
    case ButtonIcon::Export: {
        double d = flipped ? 1 : -1;
        bool down = icon == ButtonIcon::Import;
        double a = y + d * (down ? 1.5 : -6.);
        double b = a + d * (down ? -3.5 : 3.5);
        line(x, y + d * (down ? -6 : 2), x, a, color, 1.55);
        line(x - 3.8, b, x, a, color, 1.55);
        line(x + 3.8, b, x, a, color, 1.55);
        line(x - 6, y + d * 2, x - 6, y + d * 5.5, color, 1.5);
        line(x + 6, y + d * 2, x + 6, y + d * 5.5, color, 1.5);
        line(x - 6.75, y + d * 5.5, x + 6.75, y + d * 5.5, color, 1.5);
        break;
    }
    }
}
void controlSurface(NSControl* control, bool pressed, bool primary) {
    NSRect r = control.bounds;
    CGContextSetAlpha(NSGraphicsContext.currentContext.CGContext, control.enabled ? 1 : .44);
    fill(r, primary ? (pressed ? 0x6ac5aa : jadeGreen) : (pressed ? hover : elevated), 7);
    if (!primary)
        border(r, pressed ? jadeGreen : edge, 7, .68);
}
} // namespace
@implementation JadeActionButton
- (void)drawRect:(NSRect)d {
    using namespace jade::ui;
    [NSGraphicsContext saveGraphicsState];
    bool primary =
        _icon == ButtonIcon::Play || (_icon == ButtonIcon::Stop && self.action == @selector(toggle:));
    bool record = _icon == ButtonIcon::Record || (_icon == ButtonIcon::Stop && !primary);
    controlSurface(self, self.highlighted, primary);
    NSFont* font = [NSFont systemFontOfSize:12.5 weight:NSFontWeightMedium];
    double width = std::ceil([self.title sizeWithAttributes:@{NSFontAttributeName : font}].width);
    width = std::min(width, NSWidth(self.bounds) - 32.);
    double x = std::floor((NSWidth(self.bounds) - width - 20) / 2.);
    int fg = primary ? 0x102d26 : record ? coral : ink;
    buttonIcon(_icon, x + 6, NSMidY(self.bounds), primary || record ? fg : muted, self.isFlipped);
    label(self.title, rect(x + 20, 0, width + 2, NSHeight(self.bounds)), 12.5, fg, NSTextAlignmentLeft,
          NSFontWeightMedium);
    [NSGraphicsContext restoreGraphicsState];
}
@end
@implementation JadePopUp
- (void)drawRect:(NSRect)d {
    using namespace jade::ui;
    [NSGraphicsContext saveGraphicsState];
    controlSurface(self, self.highlighted, false);
    NSRect r = self.bounds;
    label(self.titleOfSelectedItem ?: @"", rect(12, 0, NSWidth(r) - 40, NSHeight(r)), 12.5, ink,
          NSTextAlignmentLeft, NSFontWeightMedium);
    chevron(NSMaxX(r) - 16, NSMidY(r), 0, muted, 3.8, self.isFlipped);
    [NSGraphicsContext restoreGraphicsState];
}
@end
@implementation JadeBackdrop
- (BOOL)isOpaque {
    return YES;
}
- (void)drawRect:(NSRect)d {
    [jade::ui::rgb(0x152023) setFill];
    NSRectFill(d);
    [jade::ui::rgb(jade::ui::stroke) setFill];
    NSRectFill(NSMakeRect(0, NSHeight(self.bounds) - kJadeHeight - 1, kJadeWidth, 1));
}
@end

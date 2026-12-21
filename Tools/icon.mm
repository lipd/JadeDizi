#include <initializer_list>
#import <Cocoa/Cocoa.h>
int main(int argc, const char** argv) {
    if (argc != 2)
        return 2;
    @autoreleasepool {
        NSString* output = [NSString stringWithUTF8String:argv[1]];
        for (int pt : {16, 32, 128, 256, 512})
            for (int ratio : {1, 2}) {
                int n = pt * ratio;
                NSBitmapImageRep* b = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
                                                                              pixelsWide:n
                                                                              pixelsHigh:n
                                                                           bitsPerSample:8
                                                                         samplesPerPixel:4
                                                                                hasAlpha:YES
                                                                                isPlanar:NO
                                                                          colorSpaceName:NSDeviceRGBColorSpace
                                                                             bytesPerRow:0
                                                                            bitsPerPixel:0];
                auto gc = [NSGraphicsContext graphicsContextWithBitmapImageRep:b];
                [NSGraphicsContext saveGraphicsState];
                NSGraphicsContext.currentContext = gc;
                CGContextScaleCTM(gc.CGContext, n / 1024., n / 1024.);
                auto c = [](int v) {
                    return [NSColor colorWithSRGBRed:((v >> 16) & 255) / 255.
                                               green:((v >> 8) & 255) / 255.
                                                blue:(v & 255) / 255.
                                               alpha:1];
                };
                auto shape = [](double x, double y, double w, double h, double r) {
                    return [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x, y, w, h)
                                                           xRadius:r
                                                           yRadius:r];
                };
                auto path = shape(94, 94, 836, 836, 197);
                [NSGraphicsContext saveGraphicsState];
                NSShadow* shadow = [NSShadow new];
                shadow.shadowOffset = NSMakeSize(0, -.02 * n);
                shadow.shadowBlurRadius = .025 * n;
                shadow.shadowColor = [NSColor colorWithWhite:.05 alpha:.5];
                [shadow set];
                [c(0x2a4945) setFill];
                [path fill];
                [NSGraphicsContext restoreGraphicsState];
                [[[NSGradient alloc] initWithStartingColor:c(0x0f2325)
                                               endingColor:c(0x346859)] drawInBezierPath:path angle:90];
                [c(0x9fceae) setStroke];
                path.lineWidth = 4;
                [path stroke];
                [c(0xeec888) setFill];
                [shape(557, 553, 222, 222, 111) fill];
                [path addClip];
                auto t = [NSAffineTransform transform];
                [t translateXBy:510 yBy:501];
                [t rotateByDegrees:37];
                [t concat];
                [c(0x132323) setFill];
                [shape(-590, -112, 1180, 222, 60) fill];
                NSGradient* g =
                    [[NSGradient alloc] initWithColorsAndLocations:c(0x864421), 0., c(0xd89754), .44,
                                                                   c(0xffdf9b), .84, c(0xbc7841), 1., nil];
                [g drawInBezierPath:shape(-570, -89, 1140, 177, 30) angle:90];
                for (int x : {-479, -242, 175, 388}) {
                    [c(0x301e1b) setFill];
                    [shape(x, -92, 36, 184, 4) fill];
                }
                for (int x : {-347, -103, 64, 298}) {
                    [c(0x381c15) setFill];
                    [shape(x - 46, -42, 92, 92, 46) fill];
                }
                [NSGraphicsContext restoreGraphicsState];
                NSString* name =
                    [NSString stringWithFormat:@"icon_%dx%d%@.png", pt, pt, ratio == 2 ? @"@2x" : @""];
                if (![[b representationUsingType:NSBitmapImageFileTypePNG
                                      properties:@{}] writeToFile:[output stringByAppendingPathComponent:name]
                                                       atomically:YES])
                    return 1;
            }
    }
}

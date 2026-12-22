// Minimal local VST3 host. Read the SMF and use only plug-in interfaces.
#import <Cocoa/Cocoa.h>
#import "LanguageChecks.h"
#include <dlfcn.h>
#include "VstHost.h"
namespace {
struct CocoaHost : Host {
    using Host::Host;
    void panel(NSString* path) {
        Listener listener;
        OK(editor->setComponentHandler(&listener));
        stop();
        preset(0);
        start();
        @autoreleasepool {
            auto* v = editor->createView(ViewType::kEditor);
            CHECK(v);
            ViewRect r;
            OK(v->getSize(&r));
            CHECK(r.getWidth() == 948 && r.getHeight() == 609);
            OK(v->isPlatformTypeSupported(kPlatformTypeNSView));
            CHECK(v->isPlatformTypeSupported("HWND") != kResultOk);
            NSRect bounds = NSMakeRect(0, 0, r.getWidth(), r.getHeight());
            NSWindow* w = [[NSWindow alloc] initWithContentRect:bounds
                                                      styleMask:NSWindowStyleMaskBorderless
                                                        backing:NSBackingStoreBuffered
                                                          defer:NO];
            w.releasedWhenClosed = NO;
            for (int loop = 0; loop < 4; ++loop) {
                @autoreleasepool {
                    OK(v->attached((__bridge void*)w.contentView, kPlatformTypeNSView));
                    CHECK(w.contentView.subviews.count == 1);
                    NSView* view = w.contentView.subviews.firstObject;
                    CHECK([NSStringFromClass(view.class) isEqualToString:@"JadeDiziR2VST3Panel"]);
                    const auto prior = editor->getParamNormalized(Breath);
                    const auto edits = listener.edits;
                    CHECK(checkLanguage(view, @"auto"));
                    CHECK(checkLanguage(view, jade::ui::languages()[loop]));
                    CHECK(editor->getParamNormalized(Breath) == prior && listener.edits == edits);
                    [view displayIfNeeded];
                    if (loop == 0 && path.length) {
                        NSBitmapImageRep* pic = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
                        [view cacheDisplayInRect:view.bounds toBitmapImageRep:pic];
                        NSData* png = [pic representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                        CHECK(png.length > 10000 && [png writeToFile:path atomically:YES]);
                        std::printf("VST3 view %ld x %ld px\n", (long)pic.pixelsWide, (long)pic.pixelsHigh);
                    }
                    auto mouse = [&](NSEventType t, double x, double y) {
                        return [NSEvent mouseEventWithType:t
                                                  location:[view convertPoint:NSMakePoint(x, y) toView:nil]
                                             modifierFlags:0
                                                 timestamp:0
                                              windowNumber:w.windowNumber
                                                   context:nil
                                               eventNumber:0
                                                clickCount:1
                                                  pressure:1];
                    };
                    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 57, 280)];
                    [view mouseDragged:mouse(NSEventTypeLeftMouseDragged, 57, 265)];
                    [view mouseUp:mouse(NSEventTypeLeftMouseUp, 57, 265)];
                    CHECK(editor->getParamNormalized(Breath) > .7);
                    CHECK(listener.edits && listener.changes && listener.edits == listener.ends);
                    auto click = [&](double x, double y) {
                        [view mouseDown:mouse(NSEventTypeLeftMouseDown, x, y)];
                        [view mouseUp:mouse(NSEventTypeLeftMouseUp, x, y)];
                    };
                    click(872, 179);
                    click(874, 244);
                    if (loop == 0 && path.length) {
                        NSString* file =
                            [[path stringByDeletingPathExtension] stringByAppendingString:@"-Detail.png"];
                        NSBitmapImageRep* pic = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
                        [view cacheDisplayInRect:view.bounds toBitmapImageRep:pic];
                        NSData* png = [pic representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                        CHECK(png.length > 10000 && [png writeToFile:file atomically:YES]);
                    }
                    click(874, 279);
                    for (int i = 0; i < detailCount; ++i) {
                        double x = 55 + i * 64.4 + (i >= 8 ? 12 : 0);
                        [view mouseDown:mouse(NSEventTypeLeftMouseDown, x, 280)];
                        [view mouseDragged:mouse(NSEventTypeLeftMouseDragged, x, 257)];
                        [view mouseUp:mouse(NSEventTypeLeftMouseUp, x, 257)];
                    }
                    click(874, 314);
                    click(872, 179);
                    [view mouseDown:mouse(NSEventTypeLeftMouseDown, 330, 574)];
                    float a[2048], b[2048];
                    float* pts[] = {a, b};
                    Block out(2048);
                    out.output.channelBuffers32 = pts;
                    OK(processor->process(out.data));
                    CHECK(!out.output.silenceFlags);
                    OK(v->removed());
                    CHECK(w.contentView.subviews.count == 0);
                    Block reset(2048);
                    reset.push(map, 0, 0xb0, 120, 0);
                    reset.output.channelBuffers32 = pts;
                    OK(processor->process(reset.data));
                    CHECK(reset.output.silenceFlags == 3);
                }
            }
            CHECK(!v->release());
            [w close];
        }
        OK(editor->setComponentHandler(nullptr));
        CHECK(listener.refs == 1);
        stop();
        std::puts(
            "PASS  editor attach/detach x4, 12 performance controls, detail profiles, offscreen keyboard, host begin/perform/end gestures and reset");
    }
};
} // namespace
int main(int argc, const char* argv[]) {
    CHECK(argc >= 3);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    @autoreleasepool {
        const bool ui = !std::strcmp(argv[2], "view");
        if (ui)
            [NSApplication sharedApplication];
        void* lib = dlopen(argv[1], RTLD_LOCAL | RTLD_NOW);
        if (!lib)
            std::fprintf(stderr, "%s\n", dlerror());
        CHECK(lib);
        auto entry = (bool (*)(CFBundleRef))dlsym(lib, "bundleEntry");
        auto exitBundle = (bool (*)())dlsym(lib, "bundleExit");
        auto get = (IPluginFactory * (*)()) dlsym(lib, "GetPluginFactory");
        CHECK(entry && exitBundle && get);
        CHECK(entry(nullptr));
        auto f = get();
        CHECK(f && f->countClasses() == 1);
        IPluginFactory3* details = nullptr;
        OK(f->queryInterface(IPluginFactory3_iid, (void**)&details));
        PClassInfo2 a{};
        PClassInfoW w{};
        OK(details->getClassInfo2(0, &a));
        OK(details->getClassInfoUnicode(0, &w));
        CHECK(!std::strcmp(a.version, kVersion));
        CHECK(!std::memcmp(a.cid, w.cid, sizeof(a.cid)));
        for (size_t i = 0; i < sizeof(kVersion); ++i)
            CHECK(w.version[i] == kVersion[i]);
        details->release();
        {
            CocoaHost h(f);
            if (ui)
                h.panel(argc > 3 ? [NSString stringWithUTF8String:argv[3]] : nil);
            else {
                CHECK(!std::strcmp(argv[2], "test") && (argc == 3 || argc == 4));
                h.inspect();
                h.persistence();
                h.audio();
                reopen(f);
                if (argc == 4) {
                    for (int word : {kSample32, kSample64}) {
                        std::printf("Host sample buffers %d-bit\n", word == kSample32 ? 32 : 64);
                        forEachTone(argv[3], [&](const std::string& base, int patch) {
                            h.checkTone(base, patch, word);
                        });
                    }
                }
            }
        }
        CHECK(!f->release());
        CHECK(exitBundle());
        // Keep the Cocoa bundle resident until this test host exits.
        std::puts("PASS  VST3");
    }
}

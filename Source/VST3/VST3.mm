// Native single-component VST 3 instrument. The adapter shares the exact
// jade::Dizi DSP and panel with the Audio Unit and the offline renderer.
#import "Panel.h"
#include "VstInstrument.h"

namespace jade::vst {
namespace {
class View final : public IPlugView {
    std::atomic<uint32> refs{1};
    Instrument& p;
    JadeDiziPanel* panel = nil;
    IPlugFrame* frame = nullptr;

  public:
    explicit View(Instrument& inst) : p(inst) { p.addRef(); }
    ~View() {
        removed();
        setFrame(nullptr);
        p.release();
    }
    uint32 addRef() override { return ++refs; }
    uint32 release() override {
        auto n = --refs;
        if (!n)
            delete this;
        return n;
    }
    tresult queryInterface(const TUID id, void** out) override {
        if (!out)
            return kInvalidArgument;
        *out = nullptr;
        if (!same(id, FUnknown_iid) && !same(id, IPlugView_iid))
            return kNoInterface;
        *out = static_cast<IPlugView*>(this);
        addRef();
        return kResultOk;
    }
    tresult isPlatformTypeSupported(FIDString type) override {
        return type && !std::strcmp(type, kPlatformTypeNSView) ? kResultTrue : kResultFalse;
    }
    tresult attached(void* parent, FIDString type) override {
        if (!parent || !NSThread.isMainThread || panel || isPlatformTypeSupported(type) != kResultTrue)
            return kResultFalse;
        @autoreleasepool {
            panel = [[JadeDiziPanel alloc] initWithHost:new PanelHost(p)];
            panel.frame = NSMakeRect(0, 0, kJadeWidth, kJadeHeight);
            [(__bridge NSView*)parent addSubview:panel];
        }
        return panel ? kResultOk : kResultFalse;
    }
    tresult removed() override {
        @autoreleasepool {
            [panel releaseKeys];
            [panel removeFromSuperview];
            panel = nil;
        }
        return kResultOk;
    }
    tresult onWheel(float) override { return kResultFalse; }
    tresult onKeyDown(char16, int16, int16) override { return kResultFalse; }
    tresult onKeyUp(char16, int16, int16) override { return kResultFalse; }
    tresult getSize(ViewRect* r) override {
        if (!r)
            return kInvalidArgument;
        *r = ViewRect(0, 0, kJadeWidth, kJadeHeight);
        return kResultOk;
    }
    tresult onSize(ViewRect* r) override {
        return r && r->getWidth() == kJadeWidth && r->getHeight() == kJadeHeight ? kResultTrue : kResultFalse;
    }
    tresult onFocus(TBool state) override {
        if (!state)
            [panel releaseKeys];
        return kResultOk;
    }
    tresult setFrame(IPlugFrame* f) override {
        if (f)
            f->addRef();
        auto* old = frame;
        frame = f;
        if (old)
            old->release();
        return kResultOk;
    }
    tresult canResize() override { return kResultFalse; }
    tresult checkSizeConstraint(ViewRect* r) override { return getSize(r); }
};
IPlugView* Instrument::createView(FIDString name) {
    if (!name || std::strcmp(name, ViewType::kEditor))
        return nullptr;
    return new (std::nothrow) View(*this);
}
} // namespace
} // namespace jade::vst
extern "C" SMTG_EXPORT_SYMBOL bool bundleEntry(CFBundleRef) {
    return true;
}
extern "C" SMTG_EXPORT_SYMBOL bool bundleExit() {
    return true;
}
extern "C" SMTG_EXPORT_SYMBOL Steinberg::IPluginFactory* GetPluginFactory() {
    return new (std::nothrow) jade::vst::Factory;
}

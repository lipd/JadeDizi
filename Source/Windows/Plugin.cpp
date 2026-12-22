#include "VstInstrument.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "Window.h"

namespace jade::vst {
namespace {
class View final : public IPlugView, public IPlugViewContentScaleSupport {
    std::atomic<uint32> refs{1};
    PanelHost host;
    std::unique_ptr<surface::Window> panel;
    IPlugFrame* frame = nullptr;
    ViewRect bounds{0, 0, int(kJadeWidth), int(kJadeHeight)};
    static ViewRect scaled(double factor) {
        return {0, 0, int(std::lround(kJadeWidth * factor)), int(std::lround(kJadeHeight * factor))};
    }

  public:
    explicit View(Instrument& inst) : host(inst) {}
    ~View() {
        removed();
        setFrame(nullptr);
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
        if (same(id, FUnknown_iid) || same(id, IPlugView_iid))
            *out = static_cast<IPlugView*>(this);
        else if (same(id, IPlugViewContentScaleSupport_iid))
            *out = static_cast<IPlugViewContentScaleSupport*>(this);
        else
            return kNoInterface;
        addRef();
        return kResultOk;
    }
    tresult isPlatformTypeSupported(FIDString t) override {
        return t && !std::strcmp(t, kPlatformTypeHWND) ? kResultTrue : kResultFalse;
    }
    tresult attached(void* parent, FIDString t) override {
        auto hwnd = static_cast<HWND>(parent);
        if (panel || !IsWindow(hwnd) || isPlatformTypeSupported(t) != kResultTrue)
            return kResultFalse;
        try {
            auto next = std::make_unique<surface::Window>(host);
            if (!next->create(hwnd, bounds.getWidth(), bounds.getHeight()))
                return kResultFalse;
            panel = std::move(next);
            return kResultOk;
        } catch (...) {
            return kOutOfMemory;
        }
    }
    tresult removed() override {
        panel.reset();
        return kResultOk;
    }
    tresult onWheel(float) override { return kResultFalse; }
    tresult onKeyDown(char16, int16, int16) override { return kResultFalse; }
    tresult onKeyUp(char16, int16, int16) override { return kResultFalse; }
    tresult getSize(ViewRect* r) override {
        if (!r)
            return kInvalidArgument;
        *r = bounds;
        return kResultOk;
    }
    tresult onSize(ViewRect* r) override {
        if (!r || r->getWidth() <= 0 || r->getHeight() <= 0)
            return kInvalidArgument;
        bounds = ViewRect(0, 0, r->getWidth(), r->getHeight());
        if (panel && panel->hwnd)
            SetWindowPos(panel->hwnd, nullptr, 0, 0, bounds.getWidth(), bounds.getHeight(),
                         SWP_NOACTIVATE | SWP_NOZORDER);
        return kResultOk;
    }
    tresult onFocus(TBool state) override {
        if (!state && panel)
            panel->release();
        return kResultOk;
    }
    tresult setFrame(IPlugFrame* next) override {
        if (next)
            next->addRef();
        auto* old = frame;
        frame = next;
        if (old)
            old->release();
        return kResultOk;
    }
    tresult canResize() override { return kResultTrue; }
    tresult checkSizeConstraint(ViewRect* r) override {
        if (!r)
            return kInvalidArgument;
        auto target = scaled(std::clamp(r->getWidth() / kJadeWidth, .75, 4.));
        r->right = r->left + target.getWidth();
        r->bottom = r->top + target.getHeight();
        return kResultOk;
    }
    tresult setContentScaleFactor(float scale) override {
        if (!std::isfinite(scale) || scale < .75 || scale > 4)
            return kResultFalse;
        auto target = scaled(scale);
        return frame ? frame->resizeView(this, &target) : onSize(&target);
    }
};
IPlugView* Instrument::createView(FIDString name) {
    if (!name || std::strcmp(name, ViewType::kEditor))
        return nullptr;
    return new (std::nothrow) View(*this);
}
} // namespace
} // namespace jade::vst
extern "C" SMTG_EXPORT_SYMBOL bool InitDll() {
    return true;
}
extern "C" SMTG_EXPORT_SYMBOL bool ExitDll() {
    return true;
}
extern "C" SMTG_EXPORT_SYMBOL Steinberg::IPluginFactory* GetPluginFactory() {
    return new (std::nothrow) jade::vst::Factory;
}

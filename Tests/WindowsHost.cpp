// Independent Win64 process. No plug-in installation or audio device is required.
#include "VstHost.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include <windows.h>

#include "WinBitmap.h"

namespace {
void panel(Host& h) {
    h.preset(0);
    h.start();
    Listener listener;
    OK(h.editor->setComponentHandler(&listener));
    auto* view = h.editor->createView(ViewType::kEditor);
    CHECK(view);
    OK(view->isPlatformTypeSupported(kPlatformTypeHWND));
    IPlugViewContentScaleSupport* scale = nullptr;
    OK(view->queryInterface(IPlugViewContentScaleSupport_iid, (void**)&scale));
    HWND parent =
        CreateWindowW(L"STATIC", L"Host", WS_POPUP, 0, 0, 1920, 1280, nullptr, nullptr, nullptr, nullptr);
    CHECK(parent);
    for (float s : {1.f, 1.5f, .8f, 2.f}) {
        OK(scale->setContentScaleFactor(s));
        ViewRect r;
        OK(view->getSize(&r));
        CHECK(r.getWidth() == std::lround(948. * s) && r.getHeight() == std::lround(609. * s));
        OK(view->attached(parent, kPlatformTypeHWND));
        HWND child = GetWindow(parent, GW_CHILD);
        CHECK(child);
        if (s == 1.f)
            CHECK(jade::test::snapshot(child, r.getWidth(), r.getHeight(), "Build/windows/Editor.bmp"));
        auto mouse = [&](UINT msg, int x, int y) {
            SendMessageW(child, msg, 0, MAKELPARAM(int(x * s), int(y * s)));
        };
        mouse(WM_LBUTTONDOWN, 53, 276);
        mouse(WM_MOUSEMOVE, 53, 260);
        mouse(WM_LBUTTONUP, 53, 260);
        CHECK(listener.edits && listener.changes && listener.ends == listener.edits);
        mouse(WM_LBUTTONDOWN, 328, 575);
        auto block = [&]() {
            Block b(2048);
            float l[2048]{}, r[2048]{};
            float* channels[] = {l, r};
            b.output.channelBuffers32 = channels;
            OK(h.processor->process(b.data));
            return b.output.silenceFlags;
        };
        CHECK(block() == 0);
        OK(view->onFocus(false));
        OK(view->removed());
        CHECK(!IsWindow(child));
        OK(h.processor->setProcessing(false));
        OK(h.processor->setProcessing(true));
        CHECK(block() == 3);
    }
    DestroyWindow(parent);
    scale->release();
    CHECK(!view->release());
    OK(h.editor->setComponentHandler(nullptr));
    h.stop();
    std::puts("PASS  HWND attach, raster, scale, gesture, keyboard, sound, focus release and detach");
}
} // namespace
template <class T> T symbol(HMODULE dll, const char* name) {
    FARPROC proc = GetProcAddress(dll, name);
    static_assert(sizeof(proc) == sizeof(T));
    T result;
    std::memcpy(&result, &proc, sizeof(result));
    return result;
}
int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    CHECK(argc == 2 || argc == 3);
    HMODULE dll = LoadLibraryW(std::filesystem::absolute(std::filesystem::u8path(argv[1])).c_str());
    if (!dll)
        std::fprintf(stderr, "LoadLibrary error %lu\n", GetLastError());
    CHECK(dll);
    auto start = symbol<bool (*)()>(dll, "InitDll");
    auto end = symbol<bool (*)()>(dll, "ExitDll");
    auto factory = symbol<IPluginFactory* (*)()>(dll, "GetPluginFactory");
    CHECK(start && end && factory && start());
    auto* f = factory();
    CHECK(f && f->countClasses() == 1);
    PClassInfo cl{};
    OK(f->getClassInfo(0, &cl));
    const unsigned char expected[] = {0xA1, 0xFF, 0xAF, 0xEF, 0x29, 0xBA, 0xAD, 0x50,
                                      0xA0, 0x16, 0x04, 0x3A, 0x0C, 0x4E, 0x2F, 0xFC};
    CHECK(!std::memcmp(cl.cid, expected, 16) && !std::strcmp(cl.name, "Jade Dizi"));
    {
        Host h(f);
        h.inspect();
        h.persistence();
        h.audio();
        reopen(f);
        panel(h);
        if (argc == 3)
            for (int word : {kSample32, kSample64})
                forEachTone(argv[2],
                            [&](const std::string& base, int preset) { h.checkTone(base, preset, word); });
    }
    CHECK(!f->release());
    CHECK(end());
    CHECK(FreeLibrary(dll));
    namespace fs = std::filesystem;
    const std::string file = "Build/windows/竹影-test.mid";
    auto patch = tonePatch(6);
    auto events = testTone(6);
    std::string error;
    for (int i = 0; i < 2; ++i)
        CHECK(saveMidi(file, events, error, patch.data()));
    Sound loaded;
    Sequence notes;
    CHECK(loadMidi(file, notes, error, 0, &loaded) && loaded && *loaded == patch &&
          notes.size() == events.size());
    CHECK(renderWav("Build/windows/竹影-test.wav", notes, loaded->data(), 48000, error));
    CHECK(fs::file_size(fs::u8path("Build/windows/竹影-test.wav")) > 1000000);
    std::puts("PASS  Unicode file names and replacing the previous export");
    std::puts("PASS  Windows VST3");
}

#include "Devices.h"
#include "Window.h"
#include "Audition.h"
#include <commdlg.h>
#include <filesystem>
#include <future>
#include <string_view>
#include "WinBitmap.h"

namespace jade::win {
using namespace jade::surface;
namespace fs = std::filesystem;
namespace {
constexpr wchar_t prefs[] = L"Software\\Jade\\Dizi";
bool musical(const Event& e) {
    return (e.status & 240) == 144 && e.data1 >= kMinNote && e.data1 <= kMaxNote && e.data2 > 0;
}
struct Item {
    Sequence events;
    Sound patch;
    std::shared_ptr<MidiMap> map;
    Text name;
    bool unsaved = false;
};
class Application final : public Studio {
    std::shared_ptr<LiveCore> core = std::make_shared<LiveCore>();
    LiveHost host{core};
    Devices devices{*core};
    Window panel{host, this};
    std::vector<Item> items;
    int current = 0, output = -1, input = -1, serial = 0, saving = -1;
    Text outputName, inputName;
    Sequence take;
    Settings before{};
    bool recording = false, finishing = false, online = false;
    std::future<std::string> job;
    Text notice;
    ULONGLONG until = 0;
    Text tr(const std::string& key) const { return panel.tr(key); }
    void message(const std::string& key) {
        MessageBoxW(panel.hwnd, tr(key).c_str(), L"Jade Dizi", MB_OK | MB_ICONWARNING);
    }
    void select(int index) {
        stop();
        current = index;
        auto& p = items[index].patch;
        if (p) {
            for (int j = 0; j < kParamCount; ++j)
                core->control(j, (*p)[j]);
            panel.fit(baseNote(int((*p)[Body]), int((*p)[PipeShift])));
        }
        panel.fileSound = bool(p);
        if (p) {
            panel.saved = *p;
            panel.patch = index < 2 ? 6 + index : -1;
        }
    }
    Text itemName(int index) const {
        if (index < 2)
            return tr(index ? "tone.bangdi" : "tone.qudi");
        return items[index].name + (items[index].unsaved ? L"  •" : L"");
    }
    void chooseDevice(bool audio) {
        List names{tr(audio ? "device.default" : "transport.midiOff")};
        int count = audio ? waveOutGetNumDevs() : midiInGetNumDevs();
        for (int i = 0; i < count; ++i) {
            WAVEOUTCAPSW a{};
            MIDIINCAPSW m{};
            if (audio)
                waveOutGetDevCapsW(i, &a, sizeof(a));
            else
                midiInGetDevCapsW(i, &m, sizeof(m));
            names.emplace_back(audio ? a.szPname : m.szPname);
        }
        int id = panel.menu(names, (audio ? output : input) + 1, buttons[audio ? AudioDevice : InputDevice]);
        if (id < 0)
            return;
        if (audio) {
            stop();
            if (!devices.audio(id - 1)) {
                online = devices.audio(output);
                message("io.output");
                return;
            }
            online = true;
            output = id - 1;
            outputName = names[id];
        } else if (devices.midi(id - 1)) {
            input = id - 1;
            inputName = names[id];
        } else {
            input = -1;
            message("io.input");
        }
    }
    void file(Action a) {
        bool open = a == Import, midi = a != SaveWav;
        Venue venue = Venue::Internal;
        if (!midi) {
            int i = panel.menu({tr("io.current"), tr("io.chamber"), tr("io.hall")}, 0, buttons[SaveWav]);
            if (i < 0)
                return;
            venue = Venue(i);
        }
        std::vector<wchar_t> path(32768);
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = panel.hwnd;
        dialog.lpstrFilter = midi ? L"MIDI (*.mid, *.midi)\0*.mid;*.midi\0" : L"WAV (*.wav)\0*.wav\0";
        dialog.lpstrDefExt = midi ? L"mid" : L"wav";
        dialog.lpstrFile = path.data();
        dialog.nMaxFile = DWORD(path.size());
        dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY |
                       (open ? OFN_FILEMUSTEXIST : OFN_OVERWRITEPROMPT);
        if (!(open ? GetOpenFileNameW(&dialog) : GetSaveFileNameW(&dialog)))
            return;
        fs::path filename(path.data());
        auto dest = filename.u8string();
        if (open) {
            Item item;
            item.name = filename.stem().wstring();
            item.map = std::make_shared<MidiMap>();
            std::string err;
            if (!loadMidi(dest, item.events, err, 0, &item.patch, item.map.get())) {
                message(err);
                return;
            }
            if (std::none_of(item.events.begin(), item.events.end(), musical)) {
                message("io.notes");
                return;
            }
            items.push_back(std::move(item));
            select(int(items.size() - 1));
            return;
        }
        auto& item = items[current];
        auto params = core->params;
        job = std::async(std::launch::async, [events = item.events, map = item.map, patch = item.patch,
                                              params, midi, venue, dest]() mutable {
            std::string err;
            applyWindEdit(events, patch, params[Air]);
            if (midi)
                saveMidi(dest, events, err, params.data(), map.get());
            else
                renderWav(dest, events, params.data(), 48000, err, venue);
            return err;
        });
        saving = midi ? current : -1;
    }
    void finishTake() {
        core->update(take);
        finishing = false;
        auto first = std::find_if(take.begin(), take.end(), musical);
        if (first != take.end()) {
            double lead = std::max(first->seconds - .1, 0.);
            for (auto& e : take)
                e.seconds = std::max(0., e.seconds - lead);
            wchar_t name[128]{};
            std::swprintf(name, std::size(name), tr("transport.take").c_str(), ++serial);
            items.push_back({std::move(take), before, nullptr, name, true});
            current = int(items.size() - 1);
        }
        take.clear();
    }

  public:
    Application() {
        items.push_back({testTone(6), tonePatch(6), nullptr, L""});
        items.push_back({testTone(7), tonePatch(7), nullptr, L""});
        select(0);
    }
    void remember(int n) override {
        DWORD v = n + 1;
        RegSetKeyValueW(HKEY_CURRENT_USER, prefs, L"Language", REG_DWORD, &v, sizeof(v));
    }
    void tick() override {
        core->update(take);
        if (online && !devices.active()) {
            online = false;
            if (recording) {
                core->record(false);
                recording = false;
                finishing = true;
            }
            // No device callback remains to acknowledge a pending take.
            float l[1], r[1];
            core->process(l, r, 1, 0);
            message("io.output");
        }
        if (finishing && core->recordDone.load())
            finishTake();
        if (core->error.exchange(false))
            message("io.overflow");
        if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            std::string result = job.get();
            if (!result.empty())
                message(result);
            else {
                if (saving >= 0)
                    items[saving].unsaved = false;
                notice = tr("win.saved");
                until = GetTickCount64() + 3000;
            }
            saving = -1;
        }
    }
    bool enabled(Action a) override {
        if (finishing)
            return false;
        if (recording)
            return a == RecordTake;
        if (a == SaveMidi || a == SaveWav)
            return !job.valid();
        return (a != Play && a != RecordTake && a != Hear) || online;
    }
    Text title(Action a) override {
        switch (a) {
        case Track:
            return itemName(current) + L"  ˅";
        case Hear:
            return tr("win.preview");
        case Play:
            return tr(devices.playing() ? "transport.stop" : "transport.play");
        case RecordTake:
            return (recording ? L"■  " : L"●  ") + tr(recording ? "transport.end" : "transport.record");
        case Import:
            return tr("transport.import");
        case SaveMidi:
            return tr("menu.midi");
        case SaveWav:
            return tr("transport.export") + L"  ˅";
        case AudioDevice:
            return tr("output") + L"   " +
                   (!online      ? tr("win.off")
                    : output < 0 ? tr("device.default")
                                 : outputName) +
                   L"  ˅";
        case InputDevice:
            return (input < 0 ? tr("transport.midiOff") : tr("win.input") + L"   " + inputName) + L"  ˅";
        default:
            return L"";
        }
    }
    Text clock() override {
        if (job.valid())
            return tr("transport.saving");
        if (GetTickCount64() < until)
            return notice;
        wchar_t buf[64];
        const int t = int(core->seconds.load());
        std::swprintf(buf, std::size(buf), L"%02d:%02d   ·   48 kHz", t / 60, t % 60);
        return buf;
    }
    void stop() override {
        if (recording || finishing)
            return;
        panel.release();
        devices.play(nullptr);
    }
    void action(Action a) override {
        if (!enabled(a))
            return;
        switch (a) {
        case Track: {
            List names;
            for (size_t i = 0; i < items.size(); ++i)
                names.push_back(itemName(int(i)));
            int index = panel.menu(names, current, buttons[a]);
            if (index >= 0)
                select(index);
            break;
        }
        case RecordTake:
            panel.release();
            if (!recording) {
                stop();
                before = core->params;
                take.clear();
            } else
                finishing = true;
            recording = !recording;
            core->record(recording);
            break;
        case Hear: {
            auto seq = audition(int(panel.value(Body)), int(core->params[Technique]), panel.value(Glide),
                                int(panel.value(PipeShift)));
            core->start(&seq, true);
            break;
        }
        case Play:
            panel.release();
            devices.play(devices.playing() ? nullptr : &items[current].events, items[current].patch);
            break;
        case AudioDevice:
        case InputDevice:
            chooseDevice(a == AudioDevice);
            break;
        case Import:
        case SaveMidi:
        case SaveWav:
            file(a);
            break;
        default:
            break;
        }
    }
    bool closing() override {
        if (recording || finishing || job.valid()) {
            message(job.valid() ? "close.saving" : "close.recording");
            return false;
        }
        for (const auto& item : items)
            if (item.unsaved)
                return MessageBoxW(panel.hwnd, tr("win.unsaved").c_str(), L"Jade Dizi",
                                   MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
        return true;
    }
    int selfTest() {
        // Exercise real window messages and a take without an installed sound card.
        if (!panel.create(nullptr, int(kJadeWidth), studioHeight))
            return 2;
        online = true;
        float l[1024], r[1024];
        auto process = [&]() { core->process(l, r, 1024, 0); };
        action(Play);
        process();
        if (!core->isPlaying || core->peak < .00001)
            return 3;
        stop();
        process();
        action(RecordTake);
        SendMessageW(panel.hwnd, WM_KEYDOWN, 'A', 0);
        process();
        if (core->note < 48)
            return 4;
        process(); // Hold longer than one render block. The release is due at frame 2048.
        SendMessageW(panel.hwnd, WM_KEYUP, 'A', 0);
        action(RecordTake);
        process();
        if (!core->recordDone)
            return 5;
        finishTake();
        if (items.size() != 3 || !items.back().unsaved || core->note >= 0)
            return 6;
        action(Play);
        process();
        if (core->note < 48 || core->peak < .00001 || core->error)
            return 7;
        process();
        if (core->note >= 0)
            return 8;
        return 0;
    }
    int snapshots() {
        if (!panel.create(nullptr, int(kJadeWidth), studioHeight))
            return 11;
        float l[1024], r[1024];
        online = true;
        core->process(l, r, 1024, 0);
        panel.key('A', true, false, false);
        core->process(l, r, 1024, 0);
        for (int i = 0; i < 4; ++i) {
            panel.choice = i;
            panel.details = i == 2;
            if (!test::snapshot(panel.hwnd, int(kJadeWidth), studioHeight,
                                "Build/windows/Studio-" + std::to_string(i) + ".bmp"))
                return 12;
        }
        panel.release();
        return 0;
    }
    int deviceTest() {
        core->monitorOnly = true;
        if (!devices.audio(-1))
            return 9;
        // Time completed buffers after warm-up, including the playback path.
        // Opening the device and rendering ahead earn no timing credit.
        LARGE_INTEGER hz{};
        QueryPerformanceFrequency(&hz);
        auto waitFor = [&](uint64_t frames, int minimum, int limit) {
            LARGE_INTEGER start{}, t{};
            QueryPerformanceCounter(&start);
            const auto target = core->monitored.load() + frames;
            while (devices.active()) {
                QueryPerformanceCounter(&t);
                const auto ms = (t.QuadPart - start.QuadPart) * 1000;
                if (ms > limit * hz.QuadPart)
                    break;
                if (core->monitored >= target)
                    return ms >= minimum * hz.QuadPart && devices.active();
                Sleep(5);
            }
            return false;
        };
        if (!waitFor(4800, 0, 1000))
            return 10;
        devices.play(&items[0].events);
        return waitFor(48000, 750, 1500) && core->monitorPeak > .05f ? 0 : 10;
    }
    int traceRun() {
        devices.enableTrace();
        const int result = run();
        return devices.saveTrace() ? result : 13;
    }
    int run() {
        DWORD n = 0, size = sizeof(n);
        if (RegGetValueW(HKEY_CURRENT_USER, prefs, L"Language", RRF_RT_REG_DWORD, nullptr, &n, &size) ==
                ERROR_SUCCESS &&
            n <= 4)
            panel.choice = int(n) - 1;
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        auto dc = GetDC(nullptr);
        double dpi = GetDeviceCaps(dc, LOGPIXELSX) / 96.;
        ReleaseDC(nullptr, dc);
        double scale = std::max(.72, std::min({dpi, (work.right - work.left - 40) / kJadeWidth,
                                               (work.bottom - work.top - 70) / double(studioHeight)}));
        if (!panel.create(nullptr, int(scale * kJadeWidth), int(scale * studioHeight)))
            return 1;
        online = devices.audio(-1);
        ShowWindow(panel.hwnd, SW_SHOW);
        if (!online)
            message("io.output");
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return 0;
    }
};
} // namespace
} // namespace jade::win
namespace {
std::wstring_view trim(std::wstring_view text) {
    constexpr auto space = L" \t\r\n\f\v";
    const auto first = text.find_first_not_of(space);
    if (first == text.npos)
        return {};
    return text.substr(first, text.find_last_not_of(space) - first + 1);
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR raw, int) {
    SetProcessDPIAware();
    try {
        // The CRT has stripped the executable path. Accept one complete
        // switch, with optional surrounding whitespace and one quote pair.
        auto arg = trim(raw ? raw : L"");
        jade::win::Application app;
        if (arg.empty())
            return app.run();
        if (arg.size() >= 2 && arg.front() == L'"' && arg.back() == L'"')
            arg = trim(arg.substr(1, arg.size() - 2));
        if (arg == L"--snapshot-test")
            return app.snapshots();
        if (arg == L"--device-test")
            return app.deviceTest();
        if (arg == L"--audio-trace")
            return app.traceRun();
        if (arg == L"--self-test")
            return app.selfTest();
        return 14;
    } catch (...) {
        return 1;
    }
}

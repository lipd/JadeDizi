// Feed the packaged program literal Win32 command lines. A normal argv
// builder may remove the quotes or trailing spaces that caused the bug.
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

static BOOL CALLBACK closePanel(HWND window, LPARAM pid) {
    DWORD owner = 0;
    GetWindowThreadProcessId(window, &owner);
    wchar_t name[128]{};
    if (owner == DWORD(pid) && GetClassNameW(window, name, 128) &&
        std::wcsncmp(name, L"JadeDiziPanel.", 14) == 0 && PostMessageW(window, WM_CLOSE, 0, 0))
        return FALSE;
    return TRUE;
}

enum Mode { Exit, Snapshots, Normal, Trace };
static bool check(const fs::path &exe, const fs::path &dir, const wchar_t *tail, DWORD code, Mode mode) {
    fs::create_directories(dir / "Build/windows");
    std::wstring line = L"\"" + exe.wstring() + L"\"" + tail;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION p{};
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        dir.c_str(), &startup, &p))
        return false;
    CloseHandle(p.hThread);
    const bool gui = mode == Normal || mode == Trace;
    bool closed = false;
    for (int i = 0; i < 150 && WaitForSingleObject(p.hProcess, 100) == WAIT_TIMEOUT; ++i)
        if (gui && i >= 10 && !closed)
            closed = !EnumWindows(closePanel, p.dwProcessId);
    DWORD result = STILL_ACTIVE;
    GetExitCodeProcess(p.hProcess, &result);
    if (result == STILL_ACTIVE) {
        TerminateProcess(p.hProcess, 99);
        WaitForSingleObject(p.hProcess, 2000);
    }
    CloseHandle(p.hProcess);
    int logs = 0, images = 0;
    for (const auto &file : fs::directory_iterator(dir))
        if (file.path().extension() == ".csv" && file.path().filename().wstring().find(L"JadeDizi-Audio-") == 0)
            ++logs;
    for (int i = 0; i < 4; ++i)
        images += fs::exists(dir / "Build/windows" / ("Studio-" + std::to_string(i) + ".bmp"));
    return result == code && closed == gui && logs == (mode == Trace) && images == (mode == Snapshots ? 4 : 0);
}

int wmain(int argc, wchar_t **argv) {
    if (argc < 2 || argc > 3)
        return 2;
    const std::wstring option = argc == 3 ? argv[2] : L"";
    if (!option.empty() && option != L"--with-audio" && option != L"--no-audio")
        return 2;
    auto root = fs::absolute(L"WinArguments " + std::to_wstring(GetCurrentProcessId()));
    if (!fs::create_directory(root))
        return 3;
    auto exe = root / L"竹影 Jade Dizi.exe";
    fs::copy_file(argv[1], exe);
    int count = 0, failed = 0;
    auto run = [&](const wchar_t *tail, DWORD code, Mode mode = Exit) {
        if (!check(exe, root / std::to_string(++count), tail, code, mode)) {
            std::fwprintf(stderr, L"Failed launch %d [%ls], expected exit %lu\n", count, tail, code);
            ++failed;
        }
    };
    run(L" --self-test ", 0);
    run(L" \t \" --self-test \"\t", 0);
    run(L" --snapshot-test ", 0, Snapshots);
    run(L" \t\"--snapshot-test\" \t", 0, Snapshots);
    for (auto tail : {L" --device-test --self-test", L" --audio-trace x", L" \"--device-test\" \"\"",
                      L" --device-test--audio-trace", L" \"--audio-trace\"--device-test", L" \"--device-test",
                      L" --device-test\"", L" --dev\"ice\"-test", L" \"--self-\"\"test\"", L" \"\"",
                      L" \"--snapshot-test --self-test\"", L" '--self-test'", L" --device-test中",
                      L" －－device-test", L" --DEVICE-TEST", L" --bad", L" \"测试 文件.mid\""})
        run(tail, 14);
    if (!option.empty()) {
        DWORD code = option == L"--with-audio" ? 0 : 9;
        for (auto tail : {L" --device-test", L" --device-test ", L" \t\"--device-test\" \t"})
            run(tail, code);
    }
    if (option == L"--with-audio") {
        run(L"", 0, Normal);
        run(L" \t  ", 0, Normal);
        for (auto tail : {L" --audio-trace", L" --audio-trace ", L" \t\"--audio-trace\" \t"})
            run(tail, 0, Trace);
    }
    fs::remove_all(root);
    std::printf("Win32 launches: %d passed, %d failed\n", count - failed, failed);
    return failed ? 1 : 0;
}

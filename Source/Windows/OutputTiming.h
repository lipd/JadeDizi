#pragma once
#include <windows.h>
#include <avrt.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace jade::win {
// Acquire and release the scheduling task on the feeder itself. Never
// change process priority or the system timer resolution.
class AudioPriority {
    HMODULE module = nullptr;
    HANDLE task = nullptr;
    decltype(&AvRevertMmThreadCharacteristics) revert = nullptr;
    template <class T> T symbol(const char* name) {
        auto proc = GetProcAddress(module, name);
        T fn;
        static_assert(sizeof(proc) == sizeof(fn));
        std::memcpy(&fn, &proc, sizeof(fn));
        return fn;
    }

  public:
    int mode = 0;
    AudioPriority() {
        module = LoadLibraryExW(L"avrt.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (module) {
            auto join = symbol<decltype(&AvSetMmThreadCharacteristicsW)>("AvSetMmThreadCharacteristicsW");
            auto priority = symbol<decltype(&AvSetMmThreadPriority)>("AvSetMmThreadPriority");
            revert = symbol<decltype(revert)>("AvRevertMmThreadCharacteristics");
            if (join && revert) {
                DWORD id = 0;
                task = join(L"Pro Audio", &id);
                if (!task) {
                    id = 0;
                    task = join(L"Audio", &id);
                }
            }
            if (task) {
                mode = priority && priority(task, AVRT_PRIORITY_HIGH) ? 3 : 2;
                return;
            }
        }
        if (SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST))
            mode = 1;
    }
    ~AudioPriority() {
        if (task)
            revert(task);
        if (module)
            FreeLibrary(module);
    }
};

// Optional, preallocated on the UI thread. One writer, read after join.
// No audio, note data, device names or wall-clock dates.
struct OutputTiming {
    struct Batch {
        uint64_t wake, first, finish;
        int stream, mode, timeout, before, done, written, playing, reset;
    };
    std::array<Batch, 32768> log{};
    size_t cursor = 0;
    uint64_t origin = 0;
    void add(Batch batch) { log[cursor++ % log.size()] = batch; }
    bool save(uint64_t hz) const {
        wchar_t name[128];
        std::swprintf(name, std::size(name), L"JadeDizi-Audio-%lu-%llu.csv", GetCurrentProcessId(),
                      GetTickCount64());
        HANDLE file = CreateFileW(name, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        auto write = [&](const char* line, DWORD length) {
            DWORD bytes = 0;
            return WriteFile(file, line, length, &bytes, nullptr) && bytes == length;
        };
        constexpr char header[] = "batch,stream,mode,timeout,wake_us,before,done,written,first_us,total_us,playing,reset\r\n";
        bool ok = write(header, sizeof(header) - 1);
        auto us = [hz](uint64_t ticks) { return static_cast<unsigned long long>(ticks * (1.e6 / hz) + .5); };
        for (size_t i = cursor > log.size() ? cursor - log.size() : 0; ok && i < cursor; ++i) {
            const auto& b = log[i % log.size()];
            char line[192];
            int n = std::snprintf(line, sizeof(line), "%zu,%d,%d,%d,%llu,%d,%d,%d,%llu,%llu,%d,%d\r\n",
                                  i, b.stream, b.mode, b.timeout, us(b.wake - origin), b.before, b.done,
                                  b.written, us(b.first - b.wake), us(b.finish - b.wake), b.playing, b.reset);
            ok = n > 0 && size_t(n) < sizeof(line) && write(line, DWORD(n));
        }
        return CloseHandle(file) && ok;
    }
};
} // namespace jade::win

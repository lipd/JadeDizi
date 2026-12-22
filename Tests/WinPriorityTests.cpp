// Force missing services, partial exports and registration failures without
// changing multimedia scheduling on the test machine.
#include <windows.h>
#include <avrt.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace mock {
enum Scenario { NoLibrary, NoRevert, Declined, AudioOnly, Normal, High, NoPriority };
Scenario current;
int joins, releases, frees, fallback;
HMODULE load(LPCWSTR name, HANDLE, DWORD flags) {
    assert(!std::wcscmp(name, L"avrt.dll") && flags == LOAD_LIBRARY_SEARCH_SYSTEM32);
    return current == NoLibrary ? nullptr : reinterpret_cast<HMODULE>(&current);
}
HANDLE WINAPI join(LPCWSTR name, LPDWORD id) {
    assert(*id == 0 && !std::wcscmp(name, joins ? L"Audio" : L"Pro Audio"));
    *id = ++joins;
    if (current == Declined || current == NoPriority || (current == AudioOnly && joins == 1))
        return nullptr;
    return &current;
}
BOOL WINAPI priority(HANDLE h, AVRT_PRIORITY p) {
    assert(h == &current && p == AVRT_PRIORITY_HIGH);
    return current != Normal;
}
BOOL WINAPI revert(HANDLE h) {
    assert(h == &current && !frees && !releases);
    ++releases;
    return TRUE;
}
template <class T> FARPROC proc(T fn) {
    FARPROC result;
    static_assert(sizeof(result) == sizeof(fn));
    std::memcpy(&result, &fn, sizeof(fn));
    return result;
}
FARPROC lookup(HMODULE, const char* name) {
    if (!std::strcmp(name, "AvSetMmThreadCharacteristicsW"))
        return proc(&join);
    if (!std::strcmp(name, "AvSetMmThreadPriority"))
        return proc(&priority);
    assert(!std::strcmp(name, "AvRevertMmThreadCharacteristics"));
    return current == NoRevert ? nullptr : proc(&revert);
}
BOOL normal(HANDLE, int p) {
    assert(p == THREAD_PRIORITY_HIGHEST);
    ++fallback;
    return current != NoPriority;
}
void unload(HMODULE) { ++frees; }
} // namespace mock

#define LoadLibraryExW mock::load
#define GetProcAddress mock::lookup
#define SetThreadPriority mock::normal
#define FreeLibrary mock::unload
#include "OutputTiming.h"

int main() {
    using namespace mock;
    auto check = [](Scenario scenario, int mode, int attempts) {
        current = scenario;
        joins = releases = frees = fallback = 0;
        {
            jade::win::AudioPriority priority;
            assert(priority.mode == mode && joins == attempts);
        }
        assert(releases == (mode >= 2) && fallback == (mode < 2) && frees == (scenario != NoLibrary));
    };
    check(NoLibrary, 1, 0);
    check(NoRevert, 1, 0);
    check(Declined, 1, 2);
    check(AudioOnly, 3, 2);
    check(Normal, 2, 1);
    check(High, 3, 1);
    check(NoPriority, 0, 2);
    std::puts("PASS  MMCSS registration, fallback and cleanup in seven scenarios");
}

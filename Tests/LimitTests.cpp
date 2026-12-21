// Optional large fixtures exercise the file-size and event-count boundaries.
#include "Sequence.h"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace jade;

int main() {
    const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path =
        std::filesystem::temp_directory_path() / ("JadeDizi-limits-" + std::to_string(id) + ".mid");
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
    } cleanup{path};
    std::string error;
    Settings setup{};
    Sound restored;
    auto check = [&](bool success, const char* description) {
        if (!success)
            std::cerr << description << "  " << error << '\n';
        return success;
    };

    // A free-time take adds one tempo event. EOT is a marker and takes no slot.
    constexpr std::size_t limit = 2'000'000;
    {
        Sequence notes(limit - 1, Event{0, 0xb0, 2, 80});
        if (!check(saveMidi(path.string(), notes, error, setup.data()), "Cannot save at the event limit"))
            return 1;
        notes.push_back({0, 0x80, 60, 0});
        if (!check(!saveMidi(path.string(), notes, error, setup.data()), "Saved an unreadable timeline"))
            return 1;
    }
    {
        Sequence copy;
        MidiMap map;
        if (!check(loadMidi(path.string(), copy, error, 0, &restored, &map) && restored &&
                       *restored == setup && copy.size() == limit - 1 && map.messages.size() == 1,
                   "Cannot read back the full timeline"))
            return 1;
        map.messages.push_back({0, 6, 0, {'a'}});
        if (!check(!saveMidi(path.string(), copy, error, nullptr, &map), "Metadata exceeded event limit"))
            return 1;
    }
    const auto size = std::filesystem::file_size(path);
    MidiMap huge;
    huge.division = 480;
    huge.messages.push_back({0, 1, 0, std::vector<std::uint8_t>(64 * 1024 * 1024, 'a')});
    if (!check(!saveMidi(path.string(), {{0, 0x90, 72, 90}}, error, nullptr, &huge) &&
                   std::filesystem::file_size(path) == size,
               "Oversized metadata replaced a valid file"))
        return 1;
    std::cout << "PASS  MIDI event and size limits, full round-trip and atomic rejection\n";
}

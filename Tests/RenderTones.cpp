#include "ToneFixtures.h"
#include <filesystem>
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    using namespace jade;
    const bool pipes = argc == 3 && std::string_view(argv[2]) == "--pipes";
    if (argc < 2 || argc > 3 || (argc == 3 && !pipes && std::string_view(argv[2]) != "--all")) {
        std::cerr << "Usage: test-tones OUTPUT_DIRECTORY [--all|--pipes]\n";
        return 2;
    }
    const std::filesystem::path dir(argv[1]);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        std::cerr << dir << "  " << ec.message() << '\n';
        return 1;
    }
    const int count = pipes ? kPipeCount : argc == 3 ? int(ArtCount) : 1;
    for (int i = 0; i < count; ++i) {
        const int note = kLowestPipe + i;
        const auto base = (dir / (pipes ? pipeProbeName(note) : probeName(i))).string();
        const int preset = pipes ? pipePreset : probePreset(i);
        auto patch = tonePatch(preset);
        auto events = pipes ? pipeProbe(note, patch) : testTone(preset, i);
        std::string error;
        Sound reloaded;
        if (!saveMidi(base + ".mid", events, error, patch.data()) ||
            !loadMidi(base + ".mid", events, error, 0, &reloaded) || !reloaded || *reloaded != patch ||
            !renderWav(base + ".wav", events, patch.data(), 48000, error)) {
            std::cerr << base << "  " << error << '\n';
            return 1;
        }
        std::cout << base << "  " << (pipes ? "MIDI " + std::to_string(note + kThirdHole) : kArtNames[i]) << '\n';
    }
}

#include "Controls.h"
#include "Sequence.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
using namespace jade;

void usage() {
    std::cout
        << "Jade Dizi · MIDI 转 24 位立体声 WAV\n"
        << "jade-render input.mid output.wav [--stage chamber|hall] [--channel N] [--rate HZ] [--preset N] [--pipe KEY] [--param INDEX=VALUE] ...\n"
        << "  --stage   用一对话筒模拟拾音。chamber 为小厅，hall 为音乐厅。替代空间参数和 CC91。\n"
        << "  --channel 0 合并所有通道，1 至 16 选择单个通道。默认值为 0。\n"
        << "  --rate    22050 至 192000 Hz。默认值为 48000。\n"
        << "  --preset  选择预设，编号从 1 开始。省略时读取文件内的竹影音色。\n"
        << "  --pipe    按第三孔实音选笛，从 C4 到 C6。例如低音 G 用 G4，D 调曲笛用 D5。\n"
        << "  --param   设置单个参数，编号从 0 开始。可重复使用，参数优先于预设。\n"
        << "  --list    列出预设和参数。\n";
}

std::string pipeKey(int base, bool flats = false) {
    constexpr const char* sharpNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    constexpr const char* flatNames[] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    int key = base + kThirdHole;
    return (flats ? flatNames : sharpNames)[key % 12] + std::to_string(key / 12 - 1);
}

PipeSetting parsePipe(const std::string& s) {
    for (int base = kLowestPipe; base <= kHighestPipe; ++base)
        if (s == pipeKey(base) || s == pipeKey(base, true))
            return pipeForBase(base);
    throw std::invalid_argument("笛调无效。请用 --list 查看 C4 到 C6 的笛调名称。");
}

void listParameters() {
    std::cout << "预设\n";
    for (const auto& name : kPresetNames)
        std::cout << "  " << name << '\n';
    std::cout << "笛调  ·  第三孔实音 / 筒音 MIDI\n";
    for (int base = kLowestPipe; base <= kHighestPipe; ++base) {
        std::cout << "  " << pipeKey(base);
        if (pipeKey(base) != pipeKey(base, true))
            std::cout << " / " << pipeKey(base, true);
        std::cout << "    " << base << '\n';
    }
    std::cout << "参数\n";
    for (int i = 0; i < kParamCount; ++i) {
        auto info = kParams[i];
        std::cout << "  " << i << "  " << info.name << "  [0.." << info.maximum << "]  " << info.initial;
        if (info.maximum > 1)
            for (int v = 0; v <= static_cast<int>(info.maximum); ++v)
                std::cout << "  " << v << "=" << valueLabel(i, v);
        std::cout << '\n';
    }
}

int parseInt(const std::string& arg, int min, int max) {
    char* end = nullptr;
    errno = 0;
    long n = std::strtol(arg.c_str(), &end, 10);
    if (arg.empty() || errno || *end || n < min || n > max)
        throw std::invalid_argument("整数无效或超出范围：" + arg);
    return static_cast<int>(n);
}

int run(int argc, char** argv) {
    if (argc == 1) {
        usage();
        return 0;
    }
    int channel = 0, rate = 48000, preset = -1;
    Venue venue = Venue::Internal;
    float params[kParamCount];
    std::fill_n(params, kParamCount, -1.f);
    std::vector<std::string> paths;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next = [&]() -> std::string {
            if (++i == argc)
                throw std::invalid_argument("选项缺少数值：" + arg);
            return argv[i];
        };
        if (arg == "--help" || arg == "-h") {
            usage();
            return 0;
        }
        if (arg == "--list") {
            listParameters();
            return 0;
        }
        if (arg == "--stage") {
            const auto room = next();
            if (room == "hall")
                venue = Venue::Hall;
            else if (room == "chamber")
                venue = Venue::Chamber;
            else
                throw std::invalid_argument("请选择 chamber 或 hall。");
        } else if (arg == "--channel")
            channel = parseInt(next(), 0, 16);
        else if (arg == "--rate")
            rate = parseInt(next(), 22050, 192000);
        else if (arg == "--preset")
            preset = parseInt(next(), 1, kPresetCount) - 1;
        else if (arg == "--pipe") {
            auto pipe = parsePipe(next());
            params[Body] = pipe.body;
            params[PipeShift] = pipe.shift;
        } else if (arg == "--param") {
            const auto spec = next();
            const auto equal = spec.find('=');
            if (equal == std::string::npos || equal + 1 == spec.size())
                throw std::invalid_argument("参数需要 INDEX=VALUE 格式。");
            const int index = parseInt(spec.substr(0, equal), 0, kParamCount - 1);
            const auto value = spec.substr(equal + 1);
            char* end = nullptr;
            errno = 0;
            const double x = std::strtod(value.c_str(), &end);
            if (errno || end == value.c_str() || *end || !isValidParameter(index, x))
                throw std::invalid_argument("参数值无效或超出范围：" + spec);
            params[index] = static_cast<float>(x);
        } else if (!arg.empty() && arg[0] == '-') {
            throw std::invalid_argument("未知选项：" + arg);
        } else
            paths.push_back(arg);
    }
    if (paths.size() != 2) {
        usage();
        return 2;
    }
    std::error_code ec;
    if (paths[0] == paths[1] || std::filesystem::equivalent(paths[0], paths[1], ec))
        throw std::invalid_argument("输入和输出必须是不同的文件。");
    std::string error;
    Sequence seq;
    Sound patch;
    if (!loadMidi(paths[0], seq, error, channel, &patch))
        throw std::runtime_error(error);
    applyWindEdit(seq, patch, params[Air]);
    for (int i = 0; i < kParamCount; ++i)
        if (params[i] < 0)
            params[i] = preset >= 0 ? presetValue(preset, i) : patch ? (*patch)[i] : kParams[i].initial;
    if (std::none_of(seq.begin(), seq.end(), [](const Event& e) {
            return (e.status & 0xf0) == 0x90 && e.data2 != 0 && e.data1 >= kMinNote && e.data1 <= kMaxNote;
        }))
        throw std::runtime_error("所选通道没有可演奏的音符。MIDI 音高范围为 " + std::to_string(kMinNote) +
                                 " 至 " + std::to_string(kMaxNote) + "。");
    if (!renderWav(paths[1], seq, params, rate, error, venue))
        throw std::runtime_error(error);
    std::cout << paths[1] << "  ·  " << rate << " Hz / 24 bit / stereo"
              << (venue == Venue::Chamber ? " / 小厅"
                  : venue == Venue::Hall  ? " / 音乐厅"
                                          : "")
              << '\n';
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "jade-render: " << e.what() << '\n';
        return 1;
    }
}

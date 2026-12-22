#pragma once

#include "Sequence.h"
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#ifdef _WIN32
#include <filesystem>
#include <windows.h>
#endif

namespace jade::io {
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
using Error = std::runtime_error;
inline constexpr std::size_t kEventLimit = 2'000'000;

template <class Fn> bool attempt(std::string& error, Fn operation) {
    error.clear();
    try {
        operation();
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

// Write beside the requested path, and replace it only after a clean close.
class Output {
    std::string path, temp;
#ifdef _WIN32
    std::wstring wideTemp;
#endif
    std::FILE* file = nullptr;

  public:
    explicit Output(const std::string& destination) : path(destination) {
        static std::atomic<unsigned> next{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int n = 0; n < 10; ++n) {
            temp = path + ".tmp-" + std::to_string(stamp) + "-" + std::to_string(next++);
#ifdef _WIN32
            wideTemp = std::filesystem::u8path(temp).wstring();
            file = _wfopen(wideTemp.c_str(), L"wbx");
#else
            file = std::fopen(temp.c_str(), "wbx");
#endif
            if (file)
                return;
            if (errno != EEXIST)
                break;
        }
        throw Error("无法创建输出文件。请检查路径和写入权限。");
    }
    Output(const Output&) = delete;
    Output& operator=(const Output&) = delete;
    ~Output() {
        if (file)
            std::fclose(file);
        if (!temp.empty())
#ifdef _WIN32
            DeleteFileW(wideTemp.c_str());
#else
            std::remove(temp.c_str());
#endif
    }
    void write(const Byte* data, std::size_t size) {
        if (std::fwrite(data, 1, size, file) != size)
            throw Error("写入失败。请检查剩余磁盘空间。");
    }
    void finish() {
        int result = std::fclose(file);
        file = nullptr;
#ifdef _WIN32
        if (result || !MoveFileExW(wideTemp.c_str(), std::filesystem::u8path(path).c_str(),
                                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
#else
        if (result || std::rename(temp.c_str(), path.c_str()) != 0)
#endif
            throw Error("无法保存输出文件。请检查路径和写入权限。");
        temp.clear();
    }
};

inline void validate(const Sequence& seq, const float* params) {
    if (params) {
        for (int i = 0; i < kParamCount; ++i)
            if (!isValidParameter(i, params[i]))
                throw Error("音源参数超出范围，离散参数必须取整数。");
    }
    if (seq.empty())
        throw Error("没有可用的 MIDI 事件。");
    if (seq.size() > kEventLimit)
        throw Error("MIDI 事件数过多。");
    double previous = 0;
    for (const auto& e : seq) {
        if (!std::isfinite(e.seconds) || e.seconds < previous || e.seconds > 1e12)
            throw Error("MIDI 事件的时间无效或没有按时间排序。");
        if (e.status < 128 || e.status >= 240 || e.data1 < 0 || e.data1 > 127 || e.data2 < 0 || e.data2 > 127)
            throw Error("MIDI 事件数据无效。");
        previous = e.seconds;
    }
}

} // namespace jade::io

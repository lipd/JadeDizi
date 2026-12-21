#pragma once
#include "VstBindings.h"
#include <array>
#include <cmath>

namespace jade::vst {
using State = std::array<double, numSaved>;
// State is a fixed, little-endian binary64 record on both macOS
// architectures. A short or corrupt record cannot change a single dial.
struct Record {
    static constexpr uint32 signature = 0x3256444a; // JDV2
    uint32 tag = signature, version = 2;
    State params{};
    uint32 checksum = 0, reserved = 0;
    uint32 hash(size_t size = sizeof(State)) const {
        const auto* bytes = reinterpret_cast<const unsigned char*>(&params);
        uint32 h = 2166136261u;
        for (size_t i = 0; i < size; ++i)
            h = (h ^ bytes[i]) * 16777619u;
        return h;
    }
    bool read(IBStream* stream) {
        auto take = [&](void* dest, int32 size) {
            int32 n = 0;
            return stream && stream->read(dest, size, &n) == kResultOk && n == size;
        };
        if (!take(&tag, sizeof(tag)) || tag != signature || !take(&version, sizeof(version)) ||
            (version != 1 && version != 2))
            return false;
        // Version 1 ended with the program and bypass after 18 controls.
        // Validate its original bytes before inserting the new neutral value.
        constexpr int original = PipeShift + 2;
        const int32 size = version == 1 ? original * sizeof(double) : sizeof(State);
        if (!take(params.data(), size) || !take(&checksum, sizeof(checksum)) ||
            !take(&reserved, sizeof(reserved)) || reserved || checksum != hash(size))
            return false;
        if (version == 1) {
            params[ixBypass] = params[original - 1];
            params[ixProgram] = params[original - 2];
            params[PipeShift] = initial(PipeShift);
        }
        for (auto v : params)
            if (!std::isfinite(v) || v < 0 || v > 1)
                return false;
        return true;
    }
    bool write(IBStream* stream) {
        version = 2;
        checksum = hash();
        int32 n = 0;
        return stream && stream->write(this, sizeof(*this), &n) == kResultOk && n == sizeof(*this);
    }
};
static_assert(sizeof(Record) == sizeof(State) + 16);
} // namespace jade::vst

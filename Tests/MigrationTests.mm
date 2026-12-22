// Run once per version in separate processes. Avoid loading both copies of
// an identically named Cocoa class or scanning an installed plug-in.
#import <Cocoa/Cocoa.h>
#include <AudioToolbox/AudioToolbox.h>
#include <dlfcn.h>
#include "VstHost.h"

namespace {
std::string transfer(const char* file, const std::string& bytes, bool write) {
    if (write) {
        std::ofstream out(file, std::ios::binary);
        out.write(bytes.data(), bytes.size());
        CHECK(out.good());
        return {};
    }
    std::ifstream in(file, std::ios::binary);
    CHECK(in.good());
    return std::string(std::istreambuf_iterator<char>(in), {});
}
void migrateVst(const std::string& root, bool write) {
    auto* lib = dlopen((root + "/Jade Dizi.vst3/Contents/MacOS/Jade Dizi").c_str(), RTLD_LOCAL | RTLD_NOW);
    CHECK(lib);
    auto entry = (bool (*)(CFBundleRef))dlsym(lib, "bundleEntry");
    auto get = (IPluginFactory * (*)()) dlsym(lib, "GetPluginFactory");
    auto finish = (bool (*)())dlsym(lib, "bundleExit");
    CHECK(entry && get && finish && entry(nullptr));
    auto* factory = get();
    CHECK(factory);
    {
        Host h(factory);
        Stream stream;
        if (write) {
            h.preset(10);
            h.start();
            Block b(512);
            float left[512]{}, right[512]{};
            float* channels[] = {left, right};
            b.output.channelBuffers32 = channels;
            b.push(h.map, 1, 0x90, 76, 92);
            b.pc.add(Level, 177, .56);
            b.pc.add(Tune, 311, .45);
            OK(h.processor->process(b.data));
            h.stop();
            OK(h.component->getState(&stream));
            transfer("Build/migrate-vst.bin", stream.bytes, true);
        } else {
            stream.bytes = transfer("Build/migrate-vst.bin", {}, false);
            OK(h.component->setState(&stream));
            stream.pos = 0;
            OK(h.editor->setComponentState(&stream));
        }
        CHECK(h.editor->getParamNormalized(program) == 10. / 11);
        CHECK(h.editor->getParamNormalized(Level) == .56 && h.editor->getParamNormalized(Tune) == .45);
        for (int j = 0; j < kParamCount; ++j)
            if (j != Level && j != Tune)
                CHECK(dial(j, h.editor->getParamNormalized(j)) == presetValue(10, j));
    }
    CHECK(!factory->release() && finish());
}
void auState(const std::string& root, bool write) {
    auto* lib =
        dlopen((root + "/Jade Dizi.component/Contents/MacOS/JadeDizi").c_str(), RTLD_LOCAL | RTLD_NOW);
    CHECK(lib);
    auto fn = reinterpret_cast<AudioComponentFactoryFunction>(dlsym(lib, "JadeDiziFactory"));
    CHECK(fn);
    AudioComponentDescription desc{'aumu', 'JdR2', 'Jade', kAudioComponentFlag_SandboxSafe, 0};
    auto comp = AudioComponentRegister(&desc, CFSTR("Jade: Jade Dizi"), write ? 65536 : 65792, fn);
    AudioUnit unit = nullptr;
    CHECK(comp && !AudioComponentInstanceNew(comp, &unit));
    constexpr auto scope = kAudioUnitScope_Global;
    if (write) {
        AUPreset patch{11, nullptr};
        CHECK(!AudioUnitSetProperty(unit, kAudioUnitProperty_PresentPreset, scope, 0, &patch, sizeof(patch)));
        CHECK(!AudioUnitSetParameter(unit, Breath, scope, 0, .613f, 0));
        CHECK(!AudioUnitSetParameter(unit, PipeShift, scope, 0, 5, 0));
        CFPropertyListRef state = nullptr;
        UInt32 size = sizeof(state);
        CHECK(!AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, scope, 0, &state, &size) && state);
        auto data = CFPropertyListCreateData(nullptr, state, kCFPropertyListBinaryFormat_v1_0, 0, nullptr);
        CHECK(data);
        transfer("Build/migrate-au.bin",
                 {reinterpret_cast<const char*>(CFDataGetBytePtr(data)), size_t(CFDataGetLength(data))},
                 true);
        CFRelease(data);
        CFRelease(state);
    } else {
        auto bytes = transfer("Build/migrate-au.bin", {}, false);
        auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(bytes.data()), bytes.size());
        auto state = CFPropertyListCreateWithData(nullptr, data, kCFPropertyListImmutable, nullptr, nullptr);
        CHECK(state &&
              !AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo, scope, 0, &state, sizeof(state)));
        CFRelease(state);
        CFRelease(data);
    }
    for (int i = 0; i < kParamCount; ++i) {
        float value = 0;
        CHECK(!AudioUnitGetParameter(unit, i, scope, 0, &value));
        CHECK(value == (i == Breath ? .613f : i == PipeShift ? 5.f : presetValue(11, i)));
    }
    CHECK(!AudioComponentInstanceDispose(unit));
}
} // namespace
int main(int argc, const char** argv) {
    @autoreleasepool {
        CHECK(argc == 3);
        const bool save = !std::strcmp(argv[1], "save");
        CHECK(save || !std::strcmp(argv[1], "restore"));
        migrateVst(argv[2], save);
        auState(argv[2], save);
        std::puts(save ? "PASS  saved AU + VST3 from old package"
                       : "PASS  restored AU + VST3 in new process");
    }
}

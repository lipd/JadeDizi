# Third-party notices

The original Jade Dizi code, presets, documentation and tests use
the [MIT License](LICENSE). Include the copyright and permission notices in
all copies or substantial portions of the software.
The following upstream files remain under their own license.

## VST® 3 interfaces

The files under [ThirdParty/VST3/pluginterfaces](ThirdParty/VST3/pluginterfaces)
come from Steinberg's [VST 3 plug-in interfaces](https://github.com/steinbergmedia/vst3_pluginterfaces/tree/v3.8.1_build_84)
version `v3.8.1_build_84` (69 files preserved verbatim).
Copyright (c) 2026 Steinberg Media Technologies GmbH. Distributed under the
[upstream MIT license](ThirdParty/VST3/pluginterfaces/LICENSE.txt).
The VST3 bundle includes a copy as `VST3-MIT.txt`.

VST is a registered trademark of Steinberg Media Technologies GmbH.

## Cross-compiled binaries

The Windows and static Linux build scripts use [Zig 0.14.1](https://ziglang.org/download/)
and the runtime sources from its [versioned library tree](https://github.com/ziglang/zig/tree/0.14.1/lib).
The compiler is a build tool. Binary archives include the following notices for the runtimes.

- `Zig.txt` contains the MIT license from the Zig distribution.
- `libcxx.txt`, `libcxxabi.txt` and `libunwind.txt` preserve the LLVM project license files, including the Apache License 2.0 with LLVM exceptions and the upstream notices.
- Windows includes `MinGW.txt` from `lib/libc/mingw/COPYING` (ZPL 2.1 and stated exceptions) and `MinGW-notices.txt` with separate runtime copyright and permission notices, including winpthreads and gdtoa. The plug-in also carries these files in `Contents/Resources`.
- Linux includes `musl.txt` from `lib/libc/musl/COPYRIGHT` with the musl license and additional notices.

Windows uses Win32, GDI+, WinMM and fonts supplied by the operating system. The icon is generated from Jade Dizi's own `Tools/icon.mm`. No font files, external UI framework or test environment are included. Keep all applicable notices when redistributing the binaries.

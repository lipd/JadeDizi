"""Build the standalone, plug-in, and an independent native test host. Python 3.9+, Zig 0.14.1."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
os.chdir(ROOT)
sys.path.insert(0, str(ROOT / "Tests"))
from LocalizationTests import LANGUAGES, read
from source_archive import check_file

OUT = Path("Build/windows")
META = json.loads(Path("Resources/moduleinfo.json").read_text(encoding="utf-8"))
VERSION = META["Version"]
NAME = f"JadeDizi-{VERSION}-Windows-x64"
DIST = OUT / NAME
CONTENTS = DIST / "Jade Dizi.vst3/Contents"
BIN = CONTENTS / "x86_64-win/Jade Dizi.vst3"
APP = DIST / "Jade Dizi.exe"
RES = CONTENTS / "Resources"
ZIG = os.environ.get("ZIG", "zig")
CID = "EFAFFFA1BA2950ADA016043A0C4E2FFC"
FLAGS = ["c++", "-target", "x86_64-windows-gnu", "-std=c++17", "-O2", "-s", "-DNOMINMAX", "-DUNICODE",
         "-D_UNICODE", "-D_WIN32_WINNT=0x0a00", "-Wall", "-Wextra", "-ffp-contract=off",
         "-IThirdParty/VST3", "-ITests", "-I" + str(OUT)]
FLAGS.extend("-ISource/" + d for d in ("IO", "Engine", "VST3", "UI", "Standalone", "Windows"))


def run(*args):
    print(" ".join(map(str, args)), flush=True)
    subprocess.run(args, check=True)


def catalog():
    tables = [read(code) for code in LANGUAGES]
    assert all(tables[0].keys() == table.keys() for table in tables)
    lines = ["#pragma once", "// Generated from the same four catalogs as Cocoa.",
             "constexpr struct Translation { const char* key; const wchar_t* text[4]; } catalog[] = {"]
    for key in sorted(tables[0]):
        values = ", ".join("L" + json.dumps(t[key].replace("⌥", "Alt"), ensure_ascii=False) for t in tables)
        lines.append("    {" + json.dumps(key, ensure_ascii=False) + ", {" + values + "}},")
    lines.append("};")
    (OUT / "JadeCatalog.h").write_text("\n".join(lines) + "\n", encoding="utf-8")


def resources():
    # A .res consists of aligned records with ordinal names. Reuse the
    # public Mac icon and opt only the standalone into per-monitor DPI.
    def record(kind, ident, data):
        header = struct.pack("<IIHHHHIHHII", len(data), 32, 0xffff, kind, 0xffff, ident,
                             0, 0x1030 if kind else 0, 0, 0, 0)
        return header + data + b"\0" * (-len(data) % 4)
    icon = Path("Resources/JadeIcon.png").read_bytes()
    check_file("Resources/JadeIcon.png", icon)
    group = struct.pack("<HHHBBBBHHIH", 0, 1, 1, 128, 128, 0, 0, 1, 32, len(icon), 1)
    manifest = b"""<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
  <application xmlns="urn:schemas-microsoft-com:asm.v3">
    <windowsSettings>
      <dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2</dpiAwareness>
    </windowsSettings>
  </application>
</assembly>"""
    dest = OUT / "Jade.res"
    dest.write_bytes(record(0, 0, b"") + record(3, 1, icon) + record(14, 1, group) + record(24, 1, manifest))
    return dest


def inspect(path, plugin):
    # Read the PE32+ file header, section table and named imports/exports directly.
    data = path.read_bytes()
    def val(i, fmt="I"):
        return struct.unpack_from("<" + fmt, data, i)[0]
    pe = val(0x3c)
    assert data[pe:pe + 4] == b"PE\0\0" and val(pe + 4, "H") == 0x8664
    opt = pe + 24
    assert val(opt, "H") == 0x20b and bool(val(pe + 22, "H") & 0x2000) == plugin
    if not plugin:
        assert val(opt + 68, "H") == 2 and val(opt + 128)  # GUI subsystem and resources
        assert b"PerMonitorV2" in data and Path("Resources/JadeIcon.png").read_bytes() in data
    sections = opt + val(pe + 20, "H")
    def offset(addr):
        for i in range(val(pe + 6, "H")):
            start, size, base = struct.unpack_from("<III", data, sections + 40*i + 12)
            if start <= addr < start + size:
                return base + addr - start
        raise ValueError("bad PE address")
    def name(addr):
        i = offset(addr)
        return data[i:data.index(0, i)].decode("ascii")
    exports = []
    if val(opt + 112):
        directory = offset(val(opt + 112))
        names = offset(val(directory + 32))
        exports = [name(val(names + 4*i)) for i in range(val(directory + 24))]
    imports = []
    i = offset(val(opt + 120))
    while val(i + 12):
        imports.append(name(val(i + 12)).lower())
        i += 20
    print(path, "PE32+ AMD64", exports, sorted(imports))
    if plugin:
        assert sorted(exports) == ["ExitDll", "GetPluginFactory", "InitDll"]
    for item in imports:
        assert item in {"kernel32.dll", "ntdll.dll", "gdi32.dll", "gdiplus.dll", "user32.dll",
                        "msvcrt.dll", "ucrtbase.dll", "advapi32.dll", "ole32.dll", "winmm.dll",
                        "shell32.dll", "comdlg32.dll", "bcrypt.dll"} or item.startswith("api-ms-win-"), item
    for encoding in ("utf-8", "utf-16le"):
        assert str(ROOT).encode(encoding) not in data


def runtime_notices(mingw):
    # The top-level COPYING does not include separate per-file notices.
    # Preserve the original license blocks verbatim, including winpthreads.
    groups = {}
    for folder in ("winpthreads", "gdtoa", "math", "stdio", "crt", "misc", "string", "complex"):
        for src in sorted((mingw / folder).rglob("*")):
            if src.suffix not in (".c", ".h", ".S"):
                continue
            for block in re.findall(rb"/\*.*?\*/", src.read_bytes(), re.S):
                if re.search(rb"Copyright (?:\([cC]\)|[0-9]{4})", block):
                    groups.setdefault(block, []).append(src.relative_to(mingw).as_posix())
    out = OUT / "MinGW-notices.txt"
    data = b"".join(", ".join(files).encode() + b"\n" + block + b"\n\n"
                    for block, files in groups.items())
    assert b"winpthreads/thread.c" in data and b"gdtoa/gdtoa.c" in data
    out.write_bytes(data)
    return out


def package():
    inspect(BIN, True)
    inspect(APP, False)
    assert META["Classes"][0]["CID"] == CID and META["Classes"][0]["Version"] == VERSION
    lib = Path(json.loads(subprocess.check_output([ZIG, "env"]))["lib_dir"])
    files = {"README.md": "docs/Windows.md", "VST3-MIT.txt": "ThirdParty/VST3/pluginterfaces/LICENSE.txt",
             "Zig.txt": lib.parent / "LICENSE", "MinGW.txt": lib / "libc/mingw/COPYING"}
    files["MinGW-notices.txt"] = runtime_notices(lib / "libc/mingw")
    for name in ["libcxx", "libcxxabi", "libunwind"]:
        files[name + ".txt"] = lib / name / "LICENSE.TXT"
    for name in ["LICENSE", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md"]:
        files[name] = name
    paths = [APP, BIN]
    def copy(src, dst):
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
        paths.append(dst)
    for name, src in files.items():
        copy(src, DIST / name)
        if name not in {"README.md", "CHANGELOG.md"}:
            copy(src, RES / name)
    copy("Resources/moduleinfo.json", RES / "moduleinfo.json")
    snapshot = META["Classes"][0]["Snapshots"][0]["Path"]
    check_file("Resources/Panel.png", Path("Resources/Panel.png").read_bytes())
    copy("Resources/Panel.png", CONTENTS.parent / snapshot)
    presets = sorted(Path("Presets/VST3").glob("*.vstpreset"))
    assert len(presets) == 4
    for src in presets:
        check_file(src.as_posix(), src.read_bytes())
        copy(src, DIST / src)
    archive = Path("Build/Packages") / (NAME + ".zip")
    archive.parent.mkdir(exist_ok=True)
    with ZipFile(archive, "w", ZIP_DEFLATED) as z:
        # Use the source snapshot date and fixed modes for reproducible archives.
        for path in sorted(paths, key=lambda p: p.as_posix()):
            entry = ZipInfo(path.relative_to(OUT).as_posix(), (2026, 12, 23, 0, 0, 0))
            entry.create_system = 3
            entry.external_attr = (0o100755 if path in (APP, BIN) else 0o100644) << 16
            z.writestr(entry, path.read_bytes(), compress_type=ZIP_DEFLATED)
    with ZipFile(archive) as z:
        assert len(z.namelist()) == len(paths)
        for path in paths:
            assert z.read(path.relative_to(OUT).as_posix()) == path.read_bytes()
    print(hashlib.sha256(archive.read_bytes()).hexdigest(), archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--test", action="store_true", help="run the Win64 smoke tests on Windows")
    parser.add_argument("--package", action="store_true", help="make a verified ZIP")
    parser.add_argument("--catalog-only", action="store_true", help="generate strings for layout tests")
    args = parser.parse_args()
    if args.catalog_only:
        OUT.mkdir(parents=True, exist_ok=True)
        catalog()
        return
    if subprocess.check_output([ZIG, "version"]).strip() != b"0.14.1":
        sys.exit("Use Zig 0.14.1. Set ZIG to the executable path.")
    BIN.parent.mkdir(parents=True, exist_ok=True)
    catalog()
    def obj(name):
        dest = OUT / (Path(name).stem + ".o")
        run(ZIG, *FLAGS, "-c", name, "-o", dest)
        return dest
    engine = obj("Source/Engine/Dizi.cpp")
    core = [engine, obj("Source/IO/Sequence.cpp"), obj("Source/IO/Wav.cpp")]
    panel = obj("Source/Windows/Window.cpp")
    ui = [panel, "-luser32", "-lgdi32", "-lgdiplus"]
    module = OUT / "Jade.dll"
    run(ZIG, *FLAGS, "-shared", "Source/Windows/Plugin.cpp", engine, *ui, "-o", module)
    shutil.copyfile(module, BIN)
    run(ZIG, *FLAGS, "-municode", "Source/Windows/Studio.cpp", resources(), *core, *ui, "-lwinmm", "-lcomdlg32",
        "-ladvapi32", "-Wl,--subsystem,windows", "-o", APP)
    host = OUT / "Host.exe"
    tones = OUT / "Tones.exe"
    run(ZIG, *FLAGS, "Tests/WindowsHost.cpp", *core, "-luser32", "-lgdi32", "-o", host)
    run(ZIG, *FLAGS, "Tests/RenderTones.cpp", *core, "-o", tones)
    if args.package:
        package()
    else:
        inspect(BIN, True)
        inspect(APP, False)
    if args.test:
        priority = OUT / "WinPriorityTests.exe"
        run(ZIG, *FLAGS, "-UNDEBUG", "Tests/WinPriorityTests.cpp", "-o", priority)
        run(priority)
        queue = OUT / "WinMMTests.exe"
        run(ZIG, *FLAGS, "-UNDEBUG", "Tests/WinMMTests.cpp", *core, "-lwinmm", "-o", queue)
        run(queue)
        probes = OUT / "Probes"
        for mode in ["--all", "--pipes"]:
            run(tones, probes, mode)
        run(host, BIN, probes)
        run(APP, "--self-test")
        run(APP, "--snapshot-test")
        arguments = OUT / "WinArguments.exe"
        run(ZIG, *FLAGS, "-municode", "Tests/WinArguments.cpp", "-luser32", "-o", arguments)
        run(arguments, APP)


if __name__ == "__main__":
    main()

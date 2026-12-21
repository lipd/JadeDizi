"""Build a local distribution from the three signed Mac bundles, never from an installed plug-in."""

import hashlib
import json
from pathlib import Path
import plistlib
import re
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

from source_archive import ASSETS, ROOT, check_file

BUILD = ROOT / "Build"
FORMATS = ("app", "component", "vst3")
STEINBERG = "ThirdParty/VST3/pluginterfaces/LICENSE.txt"
NOTICES = ("LICENSE", "THIRD_PARTY_NOTICES.md")
CATALOGS = [f"{c}.lproj/Localizable.strings" for c in ("zh-Hans", "en", "ja", "ko")]


def products(root):
    return [root / f"Jade Dizi.{ext}" for ext in FORMATS]


def verify(bundle, version):
    contents = bundle / "Contents"
    info = plistlib.loads((contents / "Info.plist").read_bytes())
    if info["CFBundleShortVersionString"] != version:
        raise ValueError(f"{bundle.name}: version mismatch")
    if bundle.suffix == ".component":
        major, minor, patch = map(int, version.split("."))
        if info["AudioComponents"][0]["version"] != (major << 16 | minor << 8 | patch):
            raise ValueError("AU component version mismatch")
    resources = contents / "Resources"
    for name in NOTICES + tuple(CATALOGS):
        reference = ROOT / name if name in NOTICES else ROOT / "Resources" / name
        if (resources / name).read_bytes() != reference.read_bytes():
            raise ValueError(f"{bundle.name}: stale resource {name}")
    if bundle.suffix == ".vst3":
        meta = json.loads((resources / "moduleinfo.json").read_text(encoding="utf-8"))
        if meta["Version"] != version or meta["Classes"][0]["Version"] != version:
            raise ValueError("VST3 module version mismatch")
        if (resources / "VST3-MIT.txt").read_bytes() != (ROOT / STEINBERG).read_bytes():
            raise ValueError("missing VST3 interface license")
    binary = contents / "MacOS" / info["CFBundleExecutable"]
    for arch in ("arm64", "x86_64"):
        subprocess.run(["lipo", binary, "-verify_arch", arch], check=True)
    subprocess.run(["codesign", "--verify", "--strict", bundle], check=True)


def collect():
    files = {name: ROOT / name for name in (*NOTICES, STEINBERG, "CHANGELOG.md")}
    files["README.md"] = ROOT / "docs/Mac.md"
    for ext in ("aupreset", "vstpreset"):
        presets = sorted((ROOT / "Presets").glob(f"*/*.{ext}"))
        if len(presets) != 4:
            raise ValueError(f"expected four .{ext} files")
        for path in presets:
            name = path.relative_to(ROOT).as_posix()
            if name not in ASSETS:
                raise ValueError(f"unknown preset {name}")
            check_file(name, path.read_bytes())
            files[name] = path
    for bundle in products(BUILD):
        for path in bundle.rglob("*"):
            if path.is_symlink():
                raise ValueError("unexpected symlink in bundle")
            if path.is_file():
                files[path.relative_to(BUILD).as_posix()] = path
    return files


def main():
    version = plistlib.loads((ROOT / "Resources/AppInfo.plist").read_bytes())["CFBundleShortVersionString"]
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise ValueError("invalid bundle version")
    folder = f"JadeDizi-{version}-macOS"
    output = BUILD / "Packages"
    output.mkdir(parents=True, exist_ok=True)
    for bundle in products(BUILD):
        verify(bundle, version)
    files = collect()
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        archive = Path(tmp) / (folder + ".zip")
        with ZipFile(archive, "w", compression=ZIP_DEFLATED) as package:
            for name, path in sorted(files.items()):
                package.write(path, f"{folder}/{name}")
        # Exercise macOS extraction, including Unicode filenames and executable bits.
        subprocess.run(["ditto", "-x", "-k", archive, tmp], check=True)
        extracted = Path(tmp) / folder
        for name, path in files.items():
            if (extracted / name).read_bytes() != path.read_bytes():
                raise ValueError(f"{name} changed during packaging")
        for bundle in products(extracted):
            verify(bundle, version)
        final = archive.replace(output / archive.name)
    print(f"{hashlib.sha256(final.read_bytes()).hexdigest()}  {final.relative_to(ROOT)}")


if __name__ == "__main__":
    main()

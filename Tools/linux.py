"""Optional static Linux CLI packages. The normal native build is make render."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[1]
os.chdir(ROOT)
zig = os.environ.get("ZIG", "zig")
env = json.loads(subprocess.check_output([zig, "env"]))
if env["version"] != "0.14.1":
    raise SystemExit("Use Zig 0.14.1")
lib = Path(env["lib_dir"])
version = json.loads(Path("Resources/moduleinfo.json").read_text(encoding="utf-8"))["Version"]
name = f"JadeDizi-{version}-Linux"
output = Path("Build/linux")
output.mkdir(exist_ok=True, parents=True)
files = {f: Path(f) for f in ("LICENSE", "THIRD_PARTY_NOTICES.md")}
files.update({"README.md": Path("docs/Linux.md"), "Zig.txt": lib.parent / "LICENSE",
              "musl.txt": lib / "libc/musl/COPYRIGHT"})
for component in ("libcxx", "libcxxabi", "libunwind"):
    files[component + ".txt"] = lib / component / "LICENSE.TXT"
for cpu, machine in (("aarch64", 183), ("x86_64", 62)):
    executable = output / ("jade-render-" + cpu)
    subprocess.run([zig, "c++", "-O2", "-s", "-target", cpu + "-linux-musl", "-std=c++17",
                    "-ISource/Engine", "-ISource/IO", "Source/Engine/Dizi.cpp", "Source/IO/Sequence.cpp",
                    "Source/IO/Wav.cpp", "Source/CLI/Render.cpp", "-o", executable], check=True)
    data = executable.read_bytes()
    assert data[:6] == b"\x7fELF\x02\x01" and data[18:20] == machine.to_bytes(2, "little")
    assert bytes(ROOT) not in data
    files[cpu + "/jade-render"] = executable

archive = Path("Build/Packages") / (name + ".tar.gz")
archive.parent.mkdir(exist_ok=True)
with tarfile.open(archive, "w:gz") as stream:
    for entry, path in sorted(files.items()):
        info = tarfile.TarInfo(name + "/" + entry)
        info.size = path.stat().st_size
        info.mode = 0o755 if entry.endswith("/jade-render") else 0o644
        with path.open("rb") as source:
            stream.addfile(info, source)
with tarfile.open(archive) as stream:
    for entry, path in files.items():
        assert stream.extractfile(name + "/" + entry).read() == path.read_bytes()
print(hashlib.sha256(archive.read_bytes()).hexdigest(), archive)

"""Check the index and reachable history. Optionally archive the exact HEAD tree."""

import argparse
import functools
import hashlib
import os
from pathlib import Path, PurePosixPath
import plistlib
import re
import subprocess
import tarfile
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
LICENSES = {"LICENSE", "THIRD_PARTY_NOTICES.md", "ThirdParty/VST3/pluginterfaces/LICENSE.txt"}
# Standard MIT text with the project copyright, ignoring whitespace differences.
MIT_SHA256 = "5eec4f30ffcfa0b41f1ace88a386f28630aa93d895ea177b0de70cf476e550d8"
TOP = {".clang-format", ".editorconfig", ".gitattributes", ".gitignore", "LICENSE", "Makefile"}
TYPES = {
    ".github/workflows": {".yml", ".yaml"},
    "docs": {".md"},
    "Resources": {".json", ".plist"},
    "Source": {".cpp", ".h", ".mm"},
    "Tests": {".cpp", ".h", ".mm", ".py", ".sh"},
    "ThirdParty/VST3/pluginterfaces": {".cpp", ".h", ".md", ".txt"},
    "Tools": {".mk", ".mm", ".py", ".sh"},
}
# Reviewed artwork and plug-in states. Keep earlier digests when replacing an asset.
ASSETS = {
    # 128 px artwork rendered by the project's Tools/icon.mm.
    "Resources/JadeIcon.png": {"346f8b5c804da2f571a5b4f4ba4f28d25308127b1e3eb96291909bb4172a14e1"},
    "Presets/AU/11 温暖悠扬 · 干声.aupreset": {"4172f25ba71ed320e5803e53ed0b57cd6bf9b0fd317aae1d6d63489c36dbdf02"},
    "Presets/AU/11 温暖悠扬.aupreset": {"5c82102799a9bd49aa036c34cf524ea49d7c25c9dbb6a210343c3e17ca2d80bf"},
    "Presets/AU/12 穿透力强 · 干声.aupreset": {"7abe95cee01449025bcea860e1c37a6ffcef5284cfa9e96475a09552edadb0a0"},
    "Presets/AU/12 穿透力强.aupreset": {"2bf83d9de698a2c717029ba184de17402734dc40a26eca9516edf94fd46d565d"},
    "Presets/VST3/11 温暖悠扬 · 干声.vstpreset": {"db248e36b24913cf33f63d640f2957e2be2400518931ac38918e0b443e4e1849"},
    "Presets/VST3/11 温暖悠扬.vstpreset": {"04e8e539b572ea4338af618d08ee15b9b20e48716e7eb55024186d2976d3e1a8"},
    "Presets/VST3/12 穿透力强 · 干声.vstpreset": {"d096d360a9352b3010ba640c77dc85250791d7923e0a13172f36e59b4e3d4f2b"},
    "Presets/VST3/12 穿透力强.vstpreset": {"75920b504f1ab36b9f4d853902b7e163d47f5e0f2b23a434378deb2423030810"},
    "Resources/Panel.png": {"b8b9b24a85cdf9491bb237c4f84ff2fbcced0b1f6b635dfbffe28bf90b68c4b4"},
    "docs/images/Panel-en.png": {"ce363d6b97da4a6d08cb7fd10142468bfaa412b2775cafd6e1861125590556bc"},
    "docs/images/Panel-ja.png": {"aafa76131464f19a46f1c750997ad2fa90c7d204b2b148fcace19ebcc238fa6d"},
    "docs/images/Panel-ko.png": {"f939d29fc28164ccd7d5e9cc606c6e26817d0b19f43f4f129722543d7a52d540"},
}
PRIVATE = re.compile(
    rb"(?:/(?:Users|home)/[^/\s]+/|[a-z]:\\Users\\[^\\\s]+\\|"
    rb"-----BEGIN (?:[A-Z0-9]+ )*PRIVATE KEY-----|"
    rb"https?://[^/\s:@]+:[^/\s@]+@|github_pat_[a-z0-9_]{30,}|gh[pousr]_[a-z0-9]{30,})",
    re.I,
)


def git(*args):
    return subprocess.check_output(["git", "--no-replace-objects", *args], cwd=ROOT)


@functools.lru_cache(maxsize=None)
def blob(oid):
    return git("cat-file", "blob", oid)


def check_file(name, data):
    if name in ASSETS:
        if hashlib.sha256(data).hexdigest() not in ASSETS[name]:
            raise ValueError("unreviewed asset")
        return
    p = PurePosixPath(name)
    catalog = re.fullmatch(r"Resources/(?:zh-Hans|en|ja|ko)\.lproj/Localizable\.strings", name)
    if not (catalog or (len(p.parts) == 1 and (name in TOP or p.suffix == ".md")) or
            any(p.is_relative_to(d) and p.suffix in exts for d, exts in TYPES.items())):
        raise ValueError("unexpected source path")
    if b"\0" in data or data.startswith(b"version https://git-lfs.github.com/spec/"):
        raise ValueError("binary content or LFS pointer")
    data.decode("utf-8")
    if PRIVATE.search(data):
        raise ValueError("possible personal path or credential")


def inspect_tree(rev=None):
    raw = git("ls-tree", "-rz", rev) if rev else git("ls-files", "--stage", "-z")
    files = {}
    for record in raw.split(b"\0"):
        if not record:
            continue
        fields, path = record.split(b"\t", 1)
        mode, middle, last = fields.split()
        name = path.decode("utf-8")
        oid = last if rev else middle
        try:
            if mode not in (b"100644", b"100755") or (not rev and last != b"0"):
                raise ValueError("link, submodule or unresolved conflict")
            check_file(name, blob(oid))
        except ValueError as error:
            raise ValueError(f"{rev or 'index'} {name!r}: {error}") from error
        files[name] = (mode, oid)
    missing = LICENSES - files.keys()
    if missing:
        raise ValueError(f"{rev or 'index'} missing notices: {sorted(missing)}")
    license_text = b" ".join(blob(files["LICENSE"][1]).split())
    if hashlib.sha256(license_text).hexdigest() != MIT_SHA256:
        raise ValueError(f"{rev or 'index'}: expected MIT License with the project copyright")
    return files


def check_refs():
    # rev-list only walks commits. A tag can also point directly to a file,
    # and annotated tags carry their own messages.
    for record in git("for-each-ref", "--format=%(objecttype) %(objectname) %(refname)").splitlines():
        kind, oid, name = record.split(b" ", 2)
        if PRIVATE.search(name):
            raise ValueError("possible private information in ref name")
        while kind == b"tag":
            tag = git("cat-file", "tag", oid)
            if PRIVATE.search(tag):
                raise ValueError("possible personal path or credential in tag")
            target, objtype = tag.splitlines()[:2]
            oid = target.split()[1]
            kind = objtype.split()[1]
        if kind != b"commit":
            raise ValueError("reference outside commit history")


def check():
    if Path(os.fsdecode(git("rev-parse", "--show-toplevel").strip())) != ROOT:
        raise ValueError("run from a checkout of this project")
    if git("rev-parse", "--is-shallow-repository").strip() != b"false":
        raise ValueError("full history required, fetch the remaining commits first")
    head = git("rev-parse", "--verify", "HEAD").strip().decode("ascii")
    check_refs()
    staged = inspect_tree()
    commits = git("rev-list", "--all", head).decode("ascii").splitlines()
    for rev in commits:
        if PRIVATE.search(git("cat-file", "commit", rev)):
            raise ValueError(f"{rev} possible personal path or credential in commit")
        files = inspect_tree(rev)
        if rev == head:
            current = files
    print(f"Checked {len(commits)} commits, {len(staged)} index entries and {blob.cache_info().currsize} blobs.")
    return head, current, staged


PREFIX = "JadeDizi/"


def check_entries(entries, files):
    seen = set()
    for path, mode, data in entries:
        name = path.removeprefix(PREFIX)
        if not path.startswith(PREFIX) or name not in files or name in seen:
            raise ValueError(f"{path}: unexpected or duplicate archive entry")
        expected, oid = files[name]
        if mode != int(expected, 8) or data != blob(oid):
            raise ValueError(f"{name}: mode or contents differ from Git")
        seen.add(name)
    if seen != files.keys():
        raise ValueError("archive differs from the checked file list")


def zip_entries(archive):
    for entry in archive.infolist():
        if not entry.is_dir():
            # Git omits Unix mode bits for ordinary, non-executable ZIP entries.
            mode = (entry.external_attr >> 16) or 0o100644
            yield entry.filename, mode, archive.read(entry)


def tar_entries(archive):
    for entry in archive:
        if entry.isdir():
            continue
        if not entry.isreg():
            raise ValueError(f"{entry.name}: expected regular file")
        with archive.extractfile(entry) as stream:
            yield entry.name, 0o100000 | entry.mode, stream.read()


def archive(head, files, formats):
    info = plistlib.loads(blob(files["Resources/AppInfo.plist"][1]))
    version = info["CFBundleShortVersionString"]
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise ValueError("invalid bundle version")
    out = ROOT / "Build" / "Packages"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as scratch:
        pending = []
        for fmt in formats:
            tmp = Path(scratch) / f"JadeDizi-{version}-{head[:12]}-Source.{fmt}"
            git("-c", "tar.umask=0022", "archive", f"--format={fmt}", "--prefix=" + PREFIX,
                f"--output={tmp}", head)
            if fmt == "zip":
                with ZipFile(tmp) as package:
                    check_entries(zip_entries(package), files)
            else:
                with tarfile.open(tmp, "r:gz") as package:
                    check_entries(tar_entries(package), files)
            pending.append(tmp)
        for tmp in pending:
            dest = tmp.replace(out / tmp.name)
            print(f"{hashlib.sha256(dest.read_bytes()).hexdigest()}  {dest.relative_to(ROOT)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zip", action="store_true", help="also write a source ZIP in Build/Packages")
    parser.add_argument("--tar", action="store_true", help="also write a source tar.gz in Build/Packages")
    args = parser.parse_args()
    head, files, staged = check()
    formats = [fmt for fmt, enabled in (("zip", args.zip), ("tar.gz", args.tar)) if enabled]
    if formats:
        if files != staged or git("diff", "--name-only", "--no-ext-diff", head):
            raise ValueError("commit or set aside tracked changes before packaging HEAD")
        archive(head, files, formats)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, subprocess.CalledProcessError, OSError) as error:
        raise SystemExit(f"Source check failed: {error}")

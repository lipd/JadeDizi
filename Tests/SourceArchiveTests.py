"""Source distribution checks in a throwaway repository. Requires only Git and Python."""

from pathlib import Path
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
from zipfile import ZipFile


class SourceArchiveTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        # Keep the fixture independent of the caller's Git identity, hooks and index.
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
        self.env.update(GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1")
        self.git("init", "-q", "-b", "main")
        self.git("config", "user.name", "Test")
        self.git("config", "user.email", "test@example.invalid")
        project = Path(__file__).resolve().parents[1]
        for path in ("LICENSE", "THIRD_PARTY_NOTICES.md", "ThirdParty/VST3/pluginterfaces/LICENSE.txt",
                     "Resources/AppInfo.plist", "Tools/source_archive.py", ".gitignore"):
            dest = self.root / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(project / path, dest)
        self.git("add", ".")
        self.git("commit", "-qm", "Initial files")

    def git(self, *args):
        subprocess.run(["git", *args], env=self.env, cwd=self.root, check=True)

    def check_source(self, error=None, package=False):
        args = [sys.executable, "-B", "Tools/source_archive.py"]
        if package:
            args.extend(("--zip", "--tar"))
        proc = subprocess.run(args, cwd=self.root, env=self.env, capture_output=True, text=True)
        if error:
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn(error, proc.stderr)
        else:
            self.assertEqual(proc.returncode, 0, proc.stderr)

    def test_archives_use_the_committed_tree(self):
        command = self.root / "Tools/示例.sh"
        command.write_bytes(b"#!/bin/sh\nexit 0\n")
        command.chmod(0o755)
        self.git("add", "--chmod=+x", "Tools/示例.sh")
        self.git("commit", "-qm", "Executable with a Unicode path")
        (self.root / "local.mid").write_bytes(b"local")
        self.check_source(package=True)
        with ZipFile(next((self.root / "Build/Packages").glob("*.zip"))) as z:
            self.assertIn("JadeDizi/LICENSE", z.namelist())
            self.assertFalse(any("local.mid" in name for name in z.namelist()))
            self.assertEqual(z.read("JadeDizi/Tools/示例.sh"), command.read_bytes())
            self.assertTrue(z.getinfo("JadeDizi/Tools/示例.sh").external_attr >> 16 & 0o111)
        with tarfile.open(next((self.root / "Build/Packages").glob("*.tar.gz"))) as tar:
            self.assertNotIn("JadeDizi/local.mid", tar.getnames())
            entry = tar.getmember("JadeDizi/Tools/示例.sh")
            self.assertEqual(entry.mode, 0o755)
            with tar.extractfile(entry) as stream:
                self.assertEqual(stream.read(), command.read_bytes())
        (self.root / "LICENSE").write_text("changed")
        self.check_source("tracked changes", package=True)

    def test_deleting_the_file_does_not_clean_history(self):
        (self.root / "music.mid").write_bytes(b"example")
        self.git("add", "-f", "music.mid")
        self.check_source("index 'music.mid'")
        self.git("commit", "-qm", "Add file")
        self.git("rm", "-q", "music.mid")
        self.git("commit", "-qm", "Drop file")
        self.check_source("unexpected source path")

    def test_other_branches_and_messages(self):
        self.git("checkout", "-qb", "other")
        self.git("commit", "--allow-empty", "-qm", "Local path " + "/home" + "/example/file")
        self.git("checkout", "-q", "main")
        self.check_source("credential in commit")

    def test_tags(self):
        self.git("tag", "-a", "version", "-m", "Release")
        self.check_source()
        self.git("tag", "-a", "local", "-m", "Path " + "/home" + "/example/file")
        self.check_source("credential in tag")
        self.git("tag", "-d", "local")
        self.git("tag", "file", "HEAD:LICENSE")
        self.check_source("outside commit history")

    def test_disguised_binary_and_modified_asset(self):
        path = self.root / "docs/notes.md"
        path.parent.mkdir()
        path.write_bytes(b"file\0")
        self.git("add", ".")
        self.check_source("binary content")
        path.write_text("text")
        (self.root / "Resources/Panel.png").write_bytes(b"changed")
        self.git("add", ".")
        self.check_source("unreviewed asset")

    def test_mit_license_in_index_and_history(self):
        path = self.root / "LICENSE"
        original = path.read_bytes()
        path.write_bytes(original + b"Extra terms")
        self.git("add", "LICENSE")
        self.check_source("expected MIT License")
        self.git("commit", "-qm", "Change license")
        path.write_bytes(original)
        self.git("add", "LICENSE")
        self.git("commit", "-qm", "Restore license")
        self.check_source("expected MIT License")

    def test_only_supported_catalog_paths(self):
        for folder in ("en", "ja", "zh-Hans", "ko", "unknown"):
            path = self.root / "Resources" / (folder + ".lproj") / "Localizable.strings"
            path.parent.mkdir()
            path.write_text('"sound" = "test";', encoding="utf-8")
            self.git("add", ".")
            self.check_source("unexpected source path" if folder == "unknown" else None)

    def test_missing_notice(self):
        self.git("rm", "-q", "ThirdParty/VST3/pluginterfaces/LICENSE.txt")
        self.check_source("missing notices")


if __name__ == "__main__":
    unittest.main()

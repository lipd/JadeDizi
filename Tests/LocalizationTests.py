"""Check each Localizable.strings file using only the Python standard library."""

import json
import os
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = ("zh-Hans", "en", "ja", "ko")
ENTRY = re.compile(r'("(?:[^"\\]|\\.)*") = ("(?:[^"\\]|\\.)*");')
ARGUMENT = re.compile(r"%(?:@|d|02d|zu|\.0f|%)")


def read(code):
    file = ROOT / "Resources" / (code + ".lproj") / "Localizable.strings"
    entries = {}
    for n, line in enumerate(file.read_text(encoding="utf-8").splitlines(), start=1):
        if not line or (line.startswith("/* ") and line.endswith(" */")):
            continue
        match = ENTRY.fullmatch(line)
        if not match:
            raise ValueError(f"{file.name} ({code}:{n}): invalid strings entry")
        key, value = map(json.loads, match.groups())
        if key in entries or not value.strip():
            raise ValueError(f"{code}:{n}: duplicate key or empty translation for {key}")
        entries[key] = value
    return entries


class LanguageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tables = {code: read(code) for code in LANGUAGES}

    def test_keys_and_argument_types(self):
        reference = self.tables["zh-Hans"]
        for code, table in self.tables.items():
            self.assertEqual(reference.keys(), table.keys(), code)
            for key, value in table.items():
                self.assertNotIn("%", ARGUMENT.sub("", value), (code, key))
                self.assertEqual(ARGUMENT.findall(reference[key]), ARGUMENT.findall(value), (code, key))
                self.assertEqual(re.findall(r"CC\d+", reference[key]), re.findall(r"CC\d+", value), (code, key))

    def test_editor_controls(self):
        keys = self.tables["en"].keys()
        for prefix, identifiers in [
            ("preset", range(1, 13)), ("art", range(24, 48)), ("artTip", range(24, 48)),
            ("knob", range(15)), ("knobTip", range(15)), ("profile", range(3)), ("bend", range(3)),
            ("detail", (9, 82, 14, 3, 85, 81, 19, 83, 15, 16, 17, 18)),
            ("detailTip", (9, 82, 14, 3, 85, 81, 19, 83, 15, 16, 17, 18)),
        ]:
            self.assertEqual({f"{prefix}.{n}" for n in identifiers},
                             {k for k in keys if k.startswith(prefix + ".") and k.split(".")[-1].isdigit()})
        for code, table in self.tables.items():
            for prefix, ids in (("art", range(24, 48)), ("preset", range(1, 13))):
                self.assertEqual(len(ids), len({table[f"{prefix}.{n}"] for n in ids}), (code, prefix))

    def test_string_references(self):
        # Fixed UI keys and dynamic family / transport choices.
        keys = self.tables["en"].keys()
        for src in ("UI/Panel.mm", "Standalone/App.mm", "Standalone/App.h"):
            source = (ROOT / "Source" / src).read_text(encoding="utf-8")
            literals = re.findall(r'(?:_tr\(|\btr\(|\[self tr:)\s*@"([^"]+)"', source)
            literals += re.findall(r'"((?:pipe|transport|tone)\.[a-zA-Z]+)"', source)
            self.assertTrue(literals)
            self.assertFalse(set(literals) - keys, (src, set(literals) - keys))

    def test_windows_controls(self):
        for name in ("Surface.h", "Studio.cpp"):
            source = (ROOT / "Source" / "Windows" / name).read_text(encoding="utf-8")
            literals = re.findall(r'\b(?:tr|message)\("([\w.-]+)"\)', source)
            literals += re.findall(r'"((?:win|device|io|transport|tone)\.[a-zA-Z]+)"', source)
            self.assertTrue(literals)
            for key in literals:
                self.assertIn(key, self.tables["en"], name)

    def test_readme_tables(self):
        pages = ("README.md", "docs/i18n/README.en.md", "docs/i18n/README.ja.md", "docs/i18n/README.ko.md")
        self.assertEqual([p.name for p in ROOT.glob("README*.md")], ["README.md"])
        for code, page in zip(LANGUAGES, pages):
            content = (ROOT / page).read_text(encoding="utf-8")
            for link in set(pages) - {page}:
                relative = os.path.relpath(ROOT / link, (ROOT / page).parent).replace(os.sep, "/")
                self.assertIn(f"]({relative})", content, page)
            for i in range(1, 13):
                self.assertIn(f"| {i:02d} {self.tables[code][f'preset.{i}']} |", content, page)
            for i in range(24, 48):
                self.assertIn(f"| {i} | {self.tables[code][f'art.{i}']} |", content, page)
            relative = os.path.relpath(ROOT / "LICENSE", (ROOT / page).parent).replace(os.sep, "/")
            self.assertIn(f"[MIT]({relative})", content, page)
            self.assertIn("https://github.com/lipd/JadeDizi/releases/latest", content, page)

    def test_local_links(self):
        for path in [*ROOT.glob("*.md"), *(ROOT / "docs").rglob("*.md")]:
            for target in re.findall(r"\]\(([^)]+)\)", path.read_text(encoding="utf-8")):
                if "://" not in target:
                    self.assertTrue((path.parent / target.split("#")[0]).exists(), (path, target))

    def test_portable_io_messages(self):
        # The public C++ API returns UTF-8 descriptions. The app translates them on the main thread.
        messages = set()
        for file in (ROOT / "Source" / "IO").glob("*"):
            if file.suffix in (".h", ".cpp"):
                messages.update(re.findall(r'throw Error\("([^"]+)"\)', file.read_text(encoding="utf-8")))
        self.assertTrue(messages)
        self.assertEqual(messages, {k for k in self.tables["en"] if not k.isascii()})


if __name__ == "__main__":
    unittest.main()

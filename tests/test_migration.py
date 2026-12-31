"""CET-6 v2.0/v2.1 progress compatibility, using synthetic progress only."""

import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

from tools.build_cet6_map import fingerprint, mapping

ROOT = Path(__file__).resolve().parents[1]
OLD_FP = 0xB35A00C4
OLD_COUNT = 2973


def pack_progress(marks, cursor):
    packed = bytearray((len(marks) + 3) // 4)
    for index, mark in enumerate(marks):
        packed[index // 4] |= mark << (2 * (index % 4))
    return struct.pack("<5I", 1, OLD_FP, len(marks), cursor, fingerprint(packed) ^ cursor) + packed


class UpgradeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.runner = Path(tmp.name) / "migration_runner"
        subprocess.run([
            os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-Itests/stubs", "-I.", "wm_progress.c", "-x", "c", "tests/migration_runner.c.in",
            "-o", str(cls.runner),
        ], cwd=ROOT, check=True)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.folder = self.root / "data/progress"
        self.folder.mkdir(parents=True)
        (self.root / "files").mkdir()
        self.keys = {}
        for key in ("cet6", "cet4"):
            file = Path(f"files/dicts/{key}.txt")
            data = (ROOT / file).read_bytes()
            self.keys[key] = (file.as_posix(), len(data.splitlines()), fingerprint(data))
            if key != "cet4":
                shutil.copy(ROOT / f"files/{key}.map", self.root / "files")
        self.keys["legacy"] = ("data/dicts/CET6-v21.txt", OLD_COUNT, OLD_FP)
        old_path = fingerprint(b"files/dicts/cet6.txt")
        self.old = self.folder / f"{old_path:08x}-{OLD_FP:08x}.bin"

    def session(self, key, command="save"):
        path, size, fp = self.keys[key]
        output = subprocess.check_output(
            [self.runner, path, str(size), f"{fp:x}", command], cwd=self.root, text=True,
        )
        if command != "invalid":
            header, marks = output.splitlines()
            cursor, known, again, dirty = map(int, header.split())
            self.assertEqual((len(marks), marks.count("1"), marks.count("2")), (size, known, again))
            return cursor, marks, dirty

    def test_map_builder_normalizes_spelling_and_preserves_positions(self):
        table, size, matches = mapping(
            "# old\nAbsent|甲\nＭore|乙\nlost|丙\n".encode(),
            "more|乙\nabsent|甲\nnew|丙\n".encode())
        self.assertEqual((size, matches), (3, 2))
        self.assertEqual(struct.unpack("<3H", table[24:]), (2, 1, 0))
        with self.assertRaises(ValueError):
            mapping(b"word|abc", b"A|a\na|b")

    def test_each_destination_inherits_only_once_and_keeps_original(self):
        marks = [0] * OLD_COUNT
        # Old 4: abstract, 17: addict, 1: abandonment (removed).
        marks[3], marks[16], marks[0] = 1, 2, 2
        original = pack_progress(marks, 16)
        self.old.write_bytes(original)
        full = ["0"] * 5407
        full[11], full[50] = "1", "2"
        self.assertEqual(self.session("cet6"), (50, "".join(full), 1))
        self.assertEqual(self.session("cet6", "clear"), (50, "".join(full), 0))
        self.assertEqual(self.session("cet6"), (0, "0" * 5407, 0))
        self.assertEqual(self.session("legacy"), (16, "".join(map(str, marks)), 1))
        self.assertEqual(self.old.read_bytes(), original)

    def test_fallback_save_retry_and_non_cet6_isolation(self):
        self.old.write_bytes(pack_progress([1] * OLD_COUNT, 7))
        self.assertEqual(self.session("cet4"), (0, "0" * 3849, 0))
        self.assertEqual(self.session("cet6", "fail")[0], 33)
        self.assertEqual(list(self.folder.iterdir()), [self.old])
        cursor, marks, dirty = self.session("cet6")
        self.assertEqual((cursor, marks.count("1"), dirty), (33, 2575, 1))

    def test_broken_maps_and_bad_old_file_cannot_create_progress(self):
        path = self.root / "files/cet6.map"
        clean = path.read_bytes()
        self.old.write_bytes(pack_progress([2] * OLD_COUNT, 0))
        for bad in (clean[:-1], b"?" + clean[1:], clean[:-2] + b"\x01\x00", clean[:-2] + b"\xff\xff"):
            path.write_bytes(bad)
            self.session("cet6", "invalid")
        path.write_bytes(clean)
        self.old.write_bytes(pack_progress([3] * OLD_COUNT, 0))
        self.session("cet6", "invalid")
        self.assertEqual(list(self.folder.iterdir()), [self.old])

    def test_damaged_current_save_never_falls_back_to_legacy_marks(self):
        self.old.write_bytes(pack_progress([1] * OLD_COUNT, 7))
        self.session("cet6")
        current, = (file for file in self.folder.iterdir() if file != self.old)
        broken = current.read_bytes()[:-1]
        current.write_bytes(broken)
        self.session("cet6", "invalid")
        self.assertEqual(current.read_bytes(), broken)
        self.assertEqual(self.old.read_bytes(), pack_progress([1] * OLD_COUNT, 7))

    def test_fresh_install_does_not_create_progress(self):
        for key in self.keys:
            _, size, _ = self.keys[key]
            self.assertEqual(self.session(key), (0, "0" * size, 0))
        self.assertEqual(list(self.folder.iterdir()), [])

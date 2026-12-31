"""Drive the app with short, long and repeated key events on a temporary SD tree."""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class InteractionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.runner = Path(tmp.name) / "interaction_runner"
        subprocess.run([
            os.environ.get("CC", "cc"), "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-Itests/stubs", "-I.", "wm_deck.c", "wm_progress.c", "wm_font.c",
            "-x", "c", "tests/interaction_runner.c.in", "-o", str(cls.runner),
        ], cwd=ROOT, check=True)

    def scenario(self, name):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "files").symlink_to(ROOT / "files", target_is_directory=True)
            lists = root / "data/dicts"
            lists.mkdir(parents=True)
            (lists / ".hidden.txt").touch()
            (lists / "ignore.csv").touch()
            (lists / "folder.txt").mkdir()
            if name in ("capacity", "overflow"):
                files = [f"list{i:02}.txt" for i in range(31)] + ["词" * 30 + "z.txt"]
                if name == "overflow":
                    files.append("extra.tsv")
                for filename in reversed(files):
                    (lists / filename).write_text(filename + "|测试\n", encoding="utf-8")
            elif name == "jump":
                (lists / "large.txt").write_bytes(b"word|entry\n" * 1100)
            elif name != "bundled":
                (lists / "c.txt").write_bytes(b"bad row\n")
                (lists / "b.TSV").write_text("bad row\nbird\t小鸟\r\n", encoding="utf-8")
                (lists / "A.txt").write_text(
                    "#" + "x" * 3000 + "\n" + "a" * 42 + "|" + "释义" * 20 +
                    "\nwater|水\napple|苹果\nbook|书\n", encoding="utf-8"
                )
            return subprocess.check_output([self.runner, name], cwd=root, timeout=5, text=True)

    def test_every_bundled_file_can_be_opened_from_the_menu(self):
        opened = [row.split("\t") for row in self.scenario("bundled").splitlines()]
        expected = {}
        for path in (ROOT / "files/dicts").glob("*.txt"):
            rows = path.read_text(encoding="utf-8-sig").splitlines()
            expected[path.relative_to(ROOT).as_posix()] = str(sum(
                1 for row in rows if row.strip() and not row.lstrip().startswith("#")
            ))
        self.assertEqual(len(opened), len(expected))
        self.assertEqual(dict(opened), expected)
        if "files/dicts/cet4.txt" in expected:
            self.assertEqual(opened[0][0], "files/dicts/cet4.txt")

    def test_full_custom_menu_keeps_all_32_slots(self):
        self.scenario("capacity")

    def test_extra_custom_file_warns_and_keeps_menu_navigable(self):
        self.scenario("overflow")

    def test_library_cancel_scan_and_bad_rows(self):
        self.scenario("library")

    def test_left_shortcut_between_bundled_and_personal_lists(self):
        self.scenario("shortcut")

    def test_paginate_mark_resume_and_confirm_clear(self):
        self.scenario("study")

    def test_review_and_unseen_return_to_normal_cursor(self):
        self.scenario("filters")

    def test_jump_preview_repeat_cancel_and_accept(self):
        self.scenario("jump")

    def test_save_retry_and_long_back(self):
        self.scenario("save")


if __name__ == "__main__":
    unittest.main()

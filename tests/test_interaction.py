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
            (lists / "c.txt").write_bytes(b"bad row\n")
            (lists / "b.TSV").write_text("bad row\nbird\t小鸟\r\n", encoding="utf-8")
            (lists / "A.txt").write_text(
                "#" + "x" * 3000 + "\n" + "a" * 42 + "|" + "释义" * 20 +
                "\nwater|水\napple|苹果\nbook|书\n", encoding="utf-8"
            )
            subprocess.run([self.runner, name], cwd=root, check=True, timeout=5)

    def test_library_cancel_scan_and_bad_rows(self):
        self.scenario("library")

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

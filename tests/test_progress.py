"""Run separate device sessions against a temporary directory standing in for SD."""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ProgressTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.runner = Path(tmp.name) / "progress_runner"
        subprocess.run([
            os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-Itests/stubs", "-I.", "wm_deck.c", "wm_progress.c",
            "-x", "c", "tests/progress_runner.c.in", "-o", str(cls.runner),
        ], cwd=ROOT, check=True)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        (self.root / "data").mkdir()
        self.deck = self.root / "words.txt"
        self.deck.write_text("".join(f"word{i}|释义{i}\n" for i in range(9)), encoding="utf-8")

    def session(self, action, name="words.txt"):
        subprocess.run([self.runner, action, name], cwd=self.root, check=True, timeout=10)

    def test_marks_filters_resume_clear(self):
        self.session("seed")
        self.session("resume")
        self.session("clear")
        self.session("fresh")

    def test_deck_identity(self):
        self.session("seed")
        original = self.deck.read_bytes()
        (self.root / "other.txt").write_bytes(original)
        self.session("fresh", "other.txt")
        self.deck.write_bytes(original.replace(b"word0", b"word9"))
        self.session("fresh")
        self.deck.write_bytes(original)
        self.session("resume")

    def test_read_failure(self):
        self.session("seed")
        self.session("read_errors")
        self.session("resume")

    def test_failed_save_preserves_previous_and_retry_replaces(self):
        self.session("seed")
        self.session("write_errors")
        self.session("clear")
        self.session("fresh")

    def test_corrupt_progress(self):
        self.session("seed")
        path, = (self.root / "data/progress").glob("*.bin")
        raw = path.read_bytes()
        for altered in (b"", raw[:-1], raw + b"extra"):
            path.write_bytes(altered)
            self.session("corrupt")
        for i in range(len(raw)):
            altered = bytearray(raw)
            altered[i] ^= 1
            path.write_bytes(altered)
            self.session("corrupt")
            self.assertEqual(path.read_bytes(), altered)

    def test_maximum(self):
        self.deck.write_bytes(b"word|meaning\n" * 16384)
        self.session("full")


if __name__ == "__main__":
    unittest.main()

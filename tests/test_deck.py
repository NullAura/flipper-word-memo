"""Compile the actual device parser and exercise it through a host SD file shim."""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DeckTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.deck = Path(tmp.name) / "deck.txt"
        cls.runner = Path(tmp.name) / "deck_runner"
        subprocess.run([
            os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-Itests/stubs", "-I.", "wm_deck.c", "-x", "c", "tests/deck_runner.c.in",
            "-o", str(cls.runner),
        ], cwd=ROOT, check=True)

    def run_deck(self, raw):
        self.deck.write_bytes(raw)
        return subprocess.check_output([self.runner, self.deck]).decode("utf-8").splitlines()

    def verify(self, raw, expected, skipped=0):
        fingerprint = 2166136261
        for byte in raw:
            fingerprint = ((fingerprint ^ byte) * 16777619) & 0xFFFFFFFF
        rows = self.run_deck(raw)
        self.assertEqual(rows[0], f"{len(expected)} {skipped} {fingerprint}")
        self.assertEqual(rows[1:], expected + expected[::-17])

    def test_empty(self):
        self.verify(b"", [])
        self.verify(b"# heading\r\n\n  \t\n", [])
        self.verify(b"bad", [], skipped=1)

    def test_utf8_fields_comments_and_malformed_rows(self):
        raw = ("\ufeff  café  | 咖啡 | café  \r\n  # comment\n\n test \t  测试  \n"
               " |blank\nblank|  \nmissing\nfox|🦊\n").encode()
        raw += (b"word|n\0ul\n\xe4\xb8|bad\na|\xe6\nb|\xc1\x80\nc|\xed\xbf\xbf\n"
                b"a|a\rb\n\tmissing\tword\nlast|final")
        self.verify(raw, ["café|咖啡 | café", "test|测试", "fox|🦊", "last|final"], 10)

    def test_across_blocks(self):
        # The UTF-8 scalar begins on the last byte of the first SD block.
        raw = b"#" + b"x" * 2043 + b"\na|" + "甲\r\n".encode()
        raw += b"x" * 8192 + b"tail|not a card\n"
        raw += b"w" * 96 + b"|too long\nword|" + b"m" * 512 + b"\n"
        largest = "w" * 95 + "|" + "读" * 170 + "a"
        raw += (largest + "\r\n").encode()
        rows = [f"word {i}|义项 {i}" for i in range(100)]
        raw += "\n# comment\ninvalid\n".join(rows).encode()
        self.verify(raw, ["a|甲", largest] + rows, 3 + len(rows) - 1)

    def test_empty_visible_field(self):
        self.verify("　|blank\nword| 　\nok|对的".encode(), ["ok|对的"], 2)

    def test_limit(self):
        rows = [f"{i}|ok" for i in range(16384)]
        raw = "\n".join(rows).encode()
        self.verify(raw, rows)
        self.assertEqual(self.run_deck(raw + b"\nextra|too many\n"), ["full"])

    def test_bundled(self):
        for path in (ROOT / "files/dicts").glob("*.txt"):
            with self.subTest(path=path.name):
                raw = path.read_bytes()
                rows = [line for line in raw.decode("utf-8-sig").splitlines()
                        if line.strip() and not line.lstrip().startswith("#")]
                expected = ["|".join(x.strip() for x in row.split("|", 1)) for row in rows]
                self.verify(raw, expected)


if __name__ == "__main__":
    unittest.main()

"""Render real C pages on the host and compare every bit with the SD font."""

import io
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from tools.build_ecdict import SIZES
from tools.generate_zh_font import glyph_offset, load_font


ROOT = Path(__file__).resolve().parents[1]


class LayoutTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.runner = Path(tmp.name) / "layout_runner"
        subprocess.run([
            os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-Itests/stubs", "-I.", "wm_font.c", "-x", "c", "tests/layout_runner.c.in",
            "-o", str(cls.runner),
        ], cwd=ROOT, check=True)
        cls.font = load_font()

    def read_rows(self, stream):
        rows = []
        while (length := stream.read(1)) and length != b"\xff":
            size = length[0] * 16
            pixels = stream.read(size)
            self.assertEqual(len(pixels), size)
            rows.append(pixels)
        return rows

    def render(self, *args, cwd=ROOT):
        result = subprocess.check_output([self.runner, *args], cwd=cwd, timeout=5)
        return self.read_rows(io.BytesIO(result))

    def pixels(self, text):
        # The expected rows below use Latin, IPA and ellipsis as narrow glyphs.
        rows = [bytearray() for _ in range(16)]
        for char in text:
            start = glyph_offset(ord(char))
            width = 1 if ord(char) < 0x300 or char == "…" else 2
            for y, row in enumerate(rows):
                pos = start + 2 * y
                row.extend(self.font[pos:pos + width])
        return b"".join(rows)

    def expect_pages(self, text, rows):
        expected = [self.pixels(row) for row in rows]
        if len(rows) % 2:
            expected.append(b"")
        self.assertEqual(self.render("pages", text), expected)

    def test_wrapping_and_mixed_pixels(self):
        self.expect_pages("", [])
        self.expect_pages(" \t\u00A0\u3000", [])
        self.expect_pages(" A中，æ/ɜＱ9", ["A中，æ/ɜＱ9"])
        self.expect_pages("一二三四五六七八，九", ["一二三四五六七", "八，九"])
        self.expect_pages("一二三四五六hello", ["一二三四五六", "hello"])
        self.expect_pages("一二三四五六七[apple]", ["一二三四五六七", "[apple]"])
        self.expect_pages("learned Chinese word", ["learned Chinese", "word"])
        self.expect_pages("abcdefghijklmno中", ["abcdefghijklmno", "中"])

    def test_pagination_through_last_byte_and_cache_replacement(self):
        # 170 distinct glyphs exceed the device cache. The last byte is ASCII.
        text = "".join(chr(0x4E00 + i) for i in range(170)) + "Z"
        self.assertEqual(len(text.encode()), 511)
        self.expect_pages(text, [text[i:i + 8] for i in range(0, len(text), 8)])
        token = "x" * 510 + "Z"
        self.expect_pages(token, [token[i:i + 16] for i in range(0, len(token), 16)])

    def test_labels_use_whole_scalars(self):
        for text, cells, expected in [
            ("甲", 0, ""), ("甲", 1, "…"), ("甲", 2, "甲"),
            ("abc中单", 5, "abc…"), ("abc中单", 6, "abc中…"),
            ("纸" * 10, 64, "纸" * 7 + "…"),
        ]:
            with self.subTest(text=text, cells=cells):
                self.assertEqual(self.render("label", text, str(cells)), [self.pixels(expected)])

    def test_missing_and_incomplete_utf8(self):
        missing = self.render("pages", "🦊")[0]
        self.assertEqual(len(missing), 32)
        self.assertTrue(any(missing))
        self.assertEqual(self.render("pages", "\uFFEF"), [missing, b""])
        self.assertEqual(self.render("pages", b"\xe4"), [missing, b""])
        self.expect_pages("a" * 16 + "汉字", ["a" * 16, "汉字"])
        self.assertEqual(self.render("pages", "一二三四五六七🦊末")[1], self.pixels("末"))

    def test_cache_and_read_failures(self):
        self.render("cache")
        for op in ("fail_seek", "fail_read"):
            self.assertTrue(any(self.render(op)[0]))

    def test_short_read_does_not_corrupt_cached_glyphs(self):
        text = "".join(chr(0x4E00 + i) for i in range(96))
        missing, *rows = self.render("short_read", text)
        self.assertEqual(len(rows), 12)
        for start, row in enumerate(rows):
            self.assertEqual(len(row), 256)
            for col, char in enumerate(text[8 * start:8 * start + 8]):
                block = b"".join(row[i:i + 2] for i in range(2 * col, len(row), 16))
                self.assertIn(block, (self.pixels(char), missing))

    def test_all_bundled_fields_reach_the_screen(self):
        fields = []
        compact = set()
        for path in (ROOT / "files" / "dicts").glob("*.txt"):
            for line in path.read_text(encoding="utf-8").splitlines():
                if line and not line.startswith("#"):
                    fields.extend(line.split("|", 1))
                    if path.stem in SIZES:
                        compact.add(len(fields) - 1)
        self.assertTrue(fields)
        raw = subprocess.check_output(
            [self.runner, "bulk"], input="\n".join(fields).encode(), cwd=ROOT, timeout=15,
        )
        stream = io.BytesIO(raw)
        # Compare every 8x16 column with ink, ignoring whitespace at line breaks.
        glyphs = {}
        for char in set("".join(fields)):
            start = glyph_offset(ord(char))
            glyphs[char] = [self.font[start + x:start + 32:2] for x in (0, 1)]
        for index, text in enumerate(fields):
            expected = [col for char in text for col in glyphs[char] if any(col)]
            actual = []
            rows = self.read_rows(stream)
            if index in compact:
                self.assertEqual(len(rows), 2, text)
            for row in rows:
                cells = len(row) // 16
                for x in range(cells):
                    col = row[x::cells]
                    if any(col):
                        actual.append(col)
            self.assertEqual(actual, expected, text)
        self.assertFalse(stream.read(1))

    def test_bad_assets(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "files" / "font.bin"
            path.parent.mkdir()
            self.render("bad_asset", cwd=temp)
            for data in (self.font[:-1], b"X" + self.font[1:]):
                path.write_bytes(data)
                self.render("bad_asset", cwd=temp)

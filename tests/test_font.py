import hashlib
import tempfile
import unittest
from pathlib import Path

from tools import generate_zh_font as font


class BitmapTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = font.load_font()

    def test_reproducible_asset(self):
        self.assertEqual(len(self.data), 1_022_472)
        self.assertEqual(self.data[:8], b"WMFONT01")
        self.assertEqual(
            hashlib.sha256(self.data).hexdigest(),
            "b8bd5a70a83f6b94819948881d7fb29edc5428c7e7d15920476f3da1c477a434",
        )

    def test_offsets(self):
        boundaries = (0x20, 0x2000, 0x3000, 0xFF00, 0xFFEF)
        self.assertEqual(
            [font.glyph_offset(cp) for cp in boundaries],
            [8, 39944, 97288, 1014792, 1022440],
        )
        for cp in (0x1F, 0x500, 0x2700, 0xA000, 0xFFF0, 0x1F389):
            self.assertIsNone(font.glyph_offset(cp))

    def test_row_order_and_stride(self):
        self.assertEqual(font.xbm_bitmap(b"\x80" * 16), b"\x01\x00" * 16)
        self.assertEqual(font.xbm_bitmap(b"\x80\x01" * 16), b"\x01\x80" * 16)
        offset = font.glyph_offset(ord("一"))
        self.assertEqual(self.data[offset:offset + 32], bytes(14) + b"\xff\x7f" + bytes(16))

    def test_coverage(self):
        for ch in "词典漢字㐀龘，。？！əɜʊˌÉΩアA 012":
            self.assertTrue(font.supports_char(self.data, ch), ch)
        for ch in "\x00\u0080\u0378\u200B\uE072\uFFEF𠀀🦊":
            self.assertFalse(font.supports_char(self.data, ch), ch)

    def test_bundled_dictionaries(self):
        for path in (font.DEFAULT_FONT.parent / "dicts").glob("*.txt"):
            lines = path.read_text(encoding="utf-8").splitlines()
            chars = set("".join(line for line in lines if not line.startswith("#")))
            missing = {ch for ch in chars if not font.supports_char(self.data, ch)}
            self.assertEqual(missing, set(), path.name)

    def test_basic_and_extension_a_ideographs(self):
        for start, stop in ((0x3400, 0x4DC0), (0x4E00, 0xA000)):
            missing = [cp for cp in range(start, stop) if not font.supports_char(self.data, chr(cp))]
            self.assertEqual(missing, [])

    def test_bad_source_or_asset(self):
        with self.assertRaises(ValueError):
            font.generate(b"bad HEX")
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "font.bin"
            for data in (self.data[:-1], b"X" + self.data[1:]):
                path.write_bytes(data)
                with self.assertRaises(ValueError):
                    font.load_font(path)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Build the Word Memo Bitmap 16 asset from the pinned GNU Unifont HEX file."""

from __future__ import annotations

import argparse
import gzip
import hashlib
import zlib
from pathlib import Path
from typing import Optional


DEFAULT_FONT = Path(__file__).resolve().parents[1] / "files" / "font.bin"
SOURCE_SHA256 = "4c69f0b8eaa326ff60604a12f41dea810941be7b6458737162df44d8de8d5f1a"
MAGIC = b"WMFONT01"
RANGES = ((0x0020, 0x04FF), (0x2000, 0x26FF), (0x3000, 0x9FFF), (0xFF00, 0xFFEF))
GLYPH_BYTES = 32
FONT_BYTES = len(MAGIC) + sum(end - start + 1 for start, end in RANGES) * GLYPH_BYTES
REVERSE_BITS = bytes(int(f"{n:08b}"[::-1], 2) for n in range(256))


def glyph_offset(codepoint: int) -> Optional[int]:
    """Return the byte offset in the packed file. Range endpoints are inclusive."""
    offset = len(MAGIC)
    for start, end in RANGES:
        if start <= codepoint <= end:
            return offset + (codepoint - start) * GLYPH_BYTES
        offset += (end - start + 1) * GLYPH_BYTES
    return None


def load_font(path: Path = DEFAULT_FONT) -> bytes:
    data = path.read_bytes()
    if len(data) != FONT_BYTES or not data.startswith(MAGIC):
        raise ValueError(f"Invalid Word Memo bitmap font: {path}")
    return data


def supports_char(font: bytes, char: str) -> bool:
    offset = glyph_offset(ord(char))
    if offset is None:
        return False
    return char in " \u00a0\u3000" or any(font[offset:offset + GLYPH_BYTES])


def xbm_bitmap(bitmap: bytes) -> bytes:
    # Unifont stores the leftmost pixel in the MSB. XBM stores it in the LSB.
    data = bitmap.translate(REVERSE_BITS)
    if len(data) == 16:
        padded = bytearray(GLYPH_BYTES)
        padded[::2] = data
        return bytes(padded)
    if len(data) != GLYPH_BYTES:
        raise ValueError(f"Unexpected glyph length: {len(data)}")
    return data


def generate(source: bytes) -> bytes:
    if hashlib.sha256(source).hexdigest() != SOURCE_SHA256:
        raise ValueError("Expected unifont-18.0.02.hex. See FONT.md for the source and SHA-256.")
    output = bytearray(FONT_BYTES)
    output[:len(MAGIC)] = MAGIC
    for line in source.decode("ascii").splitlines():
        code, bitmap = line.split(":")
        offset = glyph_offset(int(code, 16))
        if offset is None:
            continue
        # This release draws boxed hex values for unassigned points and dotted
        # boxes for controls. Keep their slots empty so imports can report them.
        # Checking the fixed source avoids dependence on Python's Unicode version.
        if (
            bitmap.startswith("00007FFE")
            and bitmap[28:36] == "7FFE7FFE"
            and bitmap.endswith("7FFE0000")
        ):
            continue
        if bitmap.startswith("AAAA0001") and bitmap.endswith("5555"):
            continue
        output[offset:offset + GLYPH_BYTES] = xbm_bitmap(bytes.fromhex(bitmap))
    return bytes(output)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--font", required=True, type=Path, help="unifont-18.0.02.hex.gz or its extracted .hex"
    )
    parser.add_argument(
        "--output", type=Path, default=DEFAULT_FONT, help="Output path (default: files/font.bin)"
    )
    args = parser.parse_args()
    if args.font.resolve() == args.output.resolve():
        parser.error("Output would overwrite the source.")
    try:
        data = args.font.read_bytes()
        if data.startswith(b"\x1f\x8b"):
            data = gzip.decompress(data)
        result = generate(data)
        args.output.write_bytes(result)
    except (OSError, EOFError, ValueError, zlib.error) as exc:
        parser.error(str(exc))
    print(f"{args.output}: {len(result)} bytes, SHA-256 {hashlib.sha256(result).hexdigest()}")


if __name__ == "__main__":
    main()

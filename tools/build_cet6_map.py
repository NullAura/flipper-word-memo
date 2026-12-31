#!/usr/bin/env python3
"""Build the small index map used on first open after a v2.0/v2.1 upgrade."""

import argparse
import hashlib
from pathlib import Path
import struct
import unicodedata

ROOT = Path(__file__).resolve().parents[1]
OLD_SHA256 = "38a88fdd660351d7c2ffa83ea08b8a9c0b7f8e7ae3755986cebd8c6fbcdbfab6"


def fingerprint(data):
    value = 2166136261
    for byte in data:
        value = (value ^ byte) * 16777619 & 0xFFFFFFFF
    return value


def headwords(raw):
    words = [
        unicodedata.normalize("NFKC", row.split("|", 1)[0].strip()).casefold()
        for row in raw.decode("utf-8-sig").splitlines()
        if row.strip() and not row.lstrip().startswith("#")
    ]
    if len(words) != len(set(words)) or not all(words):
        raise ValueError("Duplicate or empty headword in CET-6 input")
    return words


def mapping(old, new):
    # One little-endian 16-bit position per legacy word. Zero means no match.
    source = headwords(old)
    target = headwords(new)
    positions = {word: i for i, word in enumerate(target, 1)}
    indexes = [positions.get(word, 0) for word in source]
    table = struct.pack(f"<{len(indexes)}H", *indexes)
    header = struct.pack("<4s5I", b"C6M1", fingerprint(old), len(source),
                         fingerprint(new), len(target), fingerprint(table))
    return header + table, len(target), sum(i != 0 for i in indexes)


def generate(legacy, files):
    old = legacy.read_bytes()
    if hashlib.sha256(old).hexdigest() != OLD_SHA256:
        raise ValueError("Expected unmodified files/dicts/cet6.txt from v2.1.0")
    data, count, matched = mapping(old, (files / "dicts/cet6.txt").read_bytes())
    if (count, matched) != (5407, 2575):
        raise ValueError(f"Check cet6: {count} cards, {matched} matches")
    (files / "cet6.map").write_bytes(data)
    print(f"cet6: {matched} legacy words matched")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("legacy", type=Path, help="v2.1.0 CET-6 TXT file")
    parser.add_argument("--files", type=Path, default=ROOT / "files")
    args = parser.parse_args()
    generate(args.legacy, args.files)

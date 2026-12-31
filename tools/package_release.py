#!/usr/bin/env python3
"""Assemble the offline installer and release ZIP from verified, pre-built FAPs."""

import argparse
import base64
import hashlib
import json
from pathlib import Path
import struct
import zipfile

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT / "tools/web"
VERSION = "2.2.0"
MAJOR, MINOR, _ = map(int, VERSION.split("."))
# The API pair and app version are checked against the actual ELF manifest.
BUILDS = (
    ("official-1.5.1", "官方固件 1.5.1", "official", (88, 2), "word_memo.fap"),
    ("mntm-012", "Momentum 012", "mntm-012", (87, 1), "word_memo-mntm-012.fap"),
    ("mntm-009", "Momentum 009 / 009CN", ".", (79, 2), "word_memo-mntm-009.fap"),
)


def b64(data):
    return base64.b64encode(data).decode("ascii")


def unpack_fap(binary, api):
    if binary[:6] != b"\x7fELF\x01\x01":
        raise ValueError("Expected a little-endian ELF32 FAP")
    start, = struct.unpack_from("<I", binary, 32)
    stride, count, index = struct.unpack_from("<HHH", binary, 46)
    table = [struct.unpack_from("<10I", binary, start + i * stride) for i in range(count)]
    strings = binary[table[index][4]:]
    offsets = {strings[row[0]:].split(b"\0", 1)[0]: row[4:6] for row in table}
    meta, _ = offsets[b".fapmeta"]
    magic, version, sdk, target, stack, app, name = struct.unpack_from("<IIIHHI32s", binary, meta)
    if (magic, version, sdk >> 16, sdk & 0xFFFF, target, app, name.rstrip(b"\0")) != (
        0x52474448, 1, *api, 7, (MAJOR << 16) | MINOR, b"Word Memo"
    ):
        raise ValueError(f"Expected Word Memo {MAJOR}.{MINOR} for f7 API {api}")
    pos, size = offsets[b".fapassets"]
    return binary[:pos], binary[pos:pos + size], binary[pos + size:]


def payload(builds):
    # Keep the shared dictionaries and bitmap font only once in the HTML.
    common = None
    items = []
    for label, title, api, binary in builds:
        prefix, assets, suffix = unpack_fap(binary, api)
        if common is not None and assets != common:
            raise ValueError(f"Inconsistent assets in {label}")
        common = assets
        items.append(dict(
            id=label, title=title, major=api[0], minor=api[1],
            md5=hashlib.md5(binary, usedforsecurity=False).hexdigest(),
            sha256=hashlib.sha256(binary).hexdigest(), prefix=b64(prefix), suffix=b64(suffix),
        ))
    for path in sorted((ROOT / "files").rglob("*")):
        if path.is_file() and not path.name.startswith(".") and path.read_bytes() not in common:
            raise ValueError(f"Missing or stale asset {path.name}")
    return dict(
        builds=items, assets=b64(common), fontOffset=common.index((ROOT / "files/font.bin").read_bytes()),
        example=(ROOT / "words.txt.example").read_text(encoding="utf-8"),
    )


def installer(data):
    html = (WEB / "index.html").read_text(encoding="utf-8")
    for path in ["style.css", "dictionary.js", "device.js", "app.js"]:
        html = html.replace("@@" + path + "@@", (WEB / path).read_text(encoding="utf-8"))
    html = html.replace("@@body@@", b64((WEB / "flipper.svg").read_bytes()))
    for screen in ("sensible", "library", "question", "answer"):
        html = html.replace(f"@@{screen}@@", b64((ROOT / f"docs/{screen}.png").read_bytes()))
    html = html.replace("@@version@@", VERSION)
    decks = sorted((ROOT / "files/dicts").glob("*.txt"))
    html = html.replace("@@deck_count@@", str(len(decks)))
    total = 0
    for deck in decks:
        marker = f"@@{deck.stem}@@"
        if marker not in html:
            raise ValueError(f"Missing installer entry for {deck.name}")
        count = sum(1 for row in deck.read_text(encoding="utf-8-sig").splitlines()
                    if row.strip() and not row.lstrip().startswith("#"))
        html = html.replace(marker, f"{count:,}")
        total += count
    html = html.replace("@@total@@", f"{total:,}")
    if "@@" in html.replace("@@payload@@", ""):
        raise ValueError("Unresolved installer template variable")
    encoded = json.dumps(data, separators=(",", ":"), ensure_ascii=False).replace("<", r"\u003c")
    return html.replace("@@payload@@", encoded).encode("utf-8")


def package(build_dir, out):
    out.mkdir(parents=True, exist_ok=True)
    builds, artifacts, archive = [], {}, {}
    for label, title, folder, api, name in BUILDS:
        binary = (build_dir / folder / "word_memo.fap").read_bytes()
        builds.append((label, title, api, binary))
        artifacts[name] = binary
        archive[f"sd/{label}/apps/Tools/word_memo.fap"] = binary
    html = installer(payload(builds))
    archive["Word-Memo.html"] = artifacts["Word-Memo.html"] = html
    archive["START-HERE.txt"] = (WEB / "START-HERE.txt").read_bytes()
    for path in (
        "tools/import_dict.py", "tools/generate_zh_font.py", "tools/send_dict.py",
        "files/font.bin", "files/FONT-LICENSE.txt", "files/ECDICT-LICENSE.txt",
        "FONT.md", "words.txt.example",
        "导入词典.command",
    ):
        archive[path] = (ROOT / path).read_bytes()
    for name, content in artifacts.items():
        (out / name).write_bytes(content)
    bundle = out / f"Word-Memo-{VERSION}.zip"
    with zipfile.ZipFile(bundle, "w", compression=zipfile.ZIP_DEFLATED) as z:
        for name, content in archive.items():
            item = zipfile.ZipInfo(f"Word-Memo-{VERSION}/{name}", (2026, 1, 1, 0, 0, 0))
            item.create_system = 3
            item.external_attr = (0o100755 if name.endswith(".command") else 0o100644) << 16
            z.writestr(item, content, compress_type=zipfile.ZIP_DEFLATED)
    artifacts[bundle.name] = bundle.read_bytes()
    sums = "".join(f"{hashlib.sha256(data).hexdigest()}  {name}\n" for name, data in sorted(artifacts.items()))
    (out / "SHA256SUMS.txt").write_bytes(sums.encode("ascii"))
    print(sums, end="")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "dist")
    parser.add_argument("--out", type=Path, default=ROOT / "dist/release")
    args = parser.parse_args()
    package(args.build_dir, args.out)

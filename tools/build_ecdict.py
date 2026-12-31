#!/usr/bin/env python3
"""Build the compact decks from the pinned ECDICT CSV (see README)."""

import argparse
import csv
import hashlib
import json
from pathlib import Path
import re

if __package__:
    from .generate_zh_font import load_font, supports_char
    from .import_dict import Deck, merge_row
else:
    from generate_zh_font import load_font, supports_char
    from import_dict import Deck, merge_row


ROOT = Path(__file__).resolve().parents[1]
CSV_SHA256 = "d1ecbdf9ee2b920afb6f430ca6b6bb9f559588cf0dff86e04bd255f9390843cc"
SIZES = {
    "cet4": 3849, "cet6": 5407, "toefl": 6974,
    "gre": 7504, "gk": 3677, "zk": 1603, "common": 1000,
}
EXAMS = set(SIZES) - {"common"}
BASIC = {"zk", "gk", "cet4"}
POS = re.compile(r"^(?:[a-z]+\.)+\s*")
DOMAIN = re.compile(r"^(?:\[[^]]+\]|<[^<>]+>)\s*")
SPLIT = re.compile(r"[,;，；](?![^()]*\))")


def short_gloss(text):
    """Prefer common senses across parts of speech to trailing technical glosses."""
    general, technical = [], []
    for line in text.replace(r"\r", "").replace(r"\n", "\n").splitlines():
        line = POS.sub("", line.strip())
        groups = technical if DOMAIN.match(line) else general
        line = DOMAIN.sub("", line).replace("...", "…").replace("<<", "《").replace(">>", "》")
        senses = [part.strip() for part in SPLIT.split(line) if part.strip()]
        if senses:
            groups.append(senses)

    # Keep whole senses. One screen has two rows of eight full-width characters.
    groups = general or technical
    selected = []
    for i in range(max(map(len, groups), default=0)):
        for senses in groups:
            if i >= len(senses) or senses[i] in selected:
                continue
            if len("；".join(selected + [senses[i]])) > 15:
                continue
            selected.append(senses[i])
            if len(selected) == 3:
                return "；".join(selected)
    return "；".join(selected)


def build(rows, corrections, limit=1000):
    decks = {key: {} for key in SIZES}
    # Separate overrides avoid changing the fingerprints of older, shared decks.
    six_only = corrections.get("_cet6", {})
    unused_six = set(six_only)
    ranked = []
    seen = set()
    for row in rows:
        tags = set(row["tag"].split()) & EXAMS
        if not tags:
            continue
        word = row["word"]
        if word in seen:
            raise ValueError(f"重复词头 {word}")
        seen.add(word)
        gloss = corrections[word] if word in corrections else short_gloss(row["translation"])
        if "cet6" in tags:
            unused_six.discard(word)
        for key in tags:
            meaning = six_only.get(word, gloss) if key == "cet6" else gloss
            if not re.search("[一-鿿]", meaning) or len(meaning) > 15 or "|" in meaning:
                raise ValueError(f"{key} 释义不合规 {word} {meaning}")
            merge_row(decks[key], [word, meaning], False)
        if tags & BASIC and int(row["bnc"] or 0) > 0:
            ranked.append((int(row["bnc"]), word, gloss))

    for _, word, gloss in sorted(ranked)[:limit]:
        merge_row(decks["common"], [word, gloss], False)
    unknown = (corrections.keys() - seen - {"_cet6"}) | unused_six
    if unknown:
        raise ValueError(f"校对表中有未知词头 {sorted(unknown)}")
    return {
        key: [f"{word}|{'；'.join(senses)}" for word, senses in data.values()]
        for key, data in decks.items()
    }


def generate(source, output):
    digest = hashlib.sha256()
    with source.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    if digest.hexdigest() != CSV_SHA256:
        raise ValueError("ECDICT 版本不符，请使用 README 中固定版本的 ecdict.csv")
    fixes = Path(__file__).with_name("ecdict_corrections.json")
    corrections = json.loads(fixes.read_text(encoding="utf-8"))
    with source.open(encoding="utf-8-sig", newline="") as stream:
        decks = build(csv.DictReader(stream), corrections)

    font = load_font()
    for key, lines in decks.items():
        if len(lines) != SIZES[key]:
            raise ValueError(f"{key} 词条数不符，共 {len(lines)} 词")
        missing = {c for c in set("".join(lines)) if not supports_char(font, c)}
        if missing:
            raise ValueError(f"{key} 字库缺字 {sorted(missing)}")
    for key, lines in decks.items():
        path = output / f"{key}.txt"
        if not path.is_file() or path.read_bytes() != ("\n".join(lines) + "\n").encode():
            Deck([source], lines).write(path)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="从 ECDICT 重建英语四级、英语六级、托福、GRE、高考、中考和高频千词")
    parser.add_argument("source", type=Path, help="ecdict.csv")
    parser.add_argument("--output-dir", type=Path, default=ROOT / "files/dicts")
    args = parser.parse_args()
    try:
        generate(args.source, args.output_dir)
    except (OSError, ValueError, csv.Error) as error:
        parser.exit(1, f"生成失败，{error}\n")

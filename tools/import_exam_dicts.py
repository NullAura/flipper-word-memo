#!/usr/bin/env python3

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path


DICT_SPECS = [
    ("cet6", "CET6_T.json"),
    ("kaoyan", "KaoYan_3_T.json"),
    ("ielts", "IELTS_3_T.json"),
]

MEANING_SPLIT_RE = re.compile(r"[，；;、,。/：:（）()\[\]【】\s]+")
UI_BASE_CHARS = "词库单词显示隐藏上下一个下一个已会重学选择打开返回"


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Convert bundled exam dictionaries for Word Memo.")
    parser.add_argument(
        "--source-dir",
        default="/tmp/qwerty-learner/public/dicts",
        help="Directory containing source JSON dictionaries.",
    )
    parser.add_argument(
        "--output-dir",
        default="files/dicts",
        help="Directory where converted txt files will be written.",
    )
    parser.add_argument(
        "--charset-output",
        default="tools/word_memo_zh_charset.txt",
        help="Charset file for the Chinese bitmap font generator.",
    )
    return parser.parse_args()


def simplify_meaning(translations: list[str]) -> str:
    merged = " ".join(filter(None, translations)).strip()
    parts = [part for part in MEANING_SPLIT_RE.split(merged) if part]

    if not parts:
        return "词义"

    candidate = parts[0]
    if (len(candidate) < 2) and (len(parts) > 1):
        candidate = "".join(parts[:2])

    chinese_only = "".join(ch for ch in candidate if "\u4e00" <= ch <= "\u9fff")
    if not chinese_only:
        for part in parts[1:]:
            chinese_only = "".join(ch for ch in part if "\u4e00" <= ch <= "\u9fff")
            if chinese_only:
                break

    if not chinese_only:
        return "词义"

    return chinese_only[:8]


def convert_dictionary(source_path: Path) -> list[tuple[str, str]]:
    data = json.loads(source_path.read_text(encoding="utf-8"))
    converted = []

    for item in data:
        word = str(item.get("name", "")).strip()
        meaning = simplify_meaning(item.get("trans") or [])

        if not word or not meaning:
            continue

        word = word.replace("|", "/").replace("\n", " ").strip()
        meaning = meaning.replace("|", "/").replace("\n", " ").strip()
        if not word or not meaning:
            continue

        converted.append((word, meaning))

    return converted


def main() -> None:
    args = parse_args()
    source_dir = Path(args.source_dir)
    output_dir = Path(args.output_dir)
    charset_output = Path(args.charset_output)

    output_dir.mkdir(parents=True, exist_ok=True)

    charset = set(UI_BASE_CHARS)

    for dict_id, source_name in DICT_SPECS:
        converted = convert_dictionary(source_dir / source_name)
        output_path = output_dir / f"{dict_id}.txt"

        lines = [f"# Source: {source_name}"]
        for word, meaning in converted:
            lines.append(f"{word}|{meaning}")
            charset.update(meaning)

        output_path.write_text("\n".join(lines) + "\n", encoding="utf-8")

    charset_lines = [
        "# Auto-generated charset for bundled dictionaries",
        "".join(sorted(ch for ch in charset if "\u4e00" <= ch <= "\u9fff")),
    ]
    charset_output.write_text("\n".join(charset_lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

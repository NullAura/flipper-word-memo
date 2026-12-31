#!/usr/bin/env python3
"""Rebuild the three exam dictionaries using the regular Word Memo importer."""

import argparse
from pathlib import Path

if __package__:
    from .import_dict import convert
else:
    from import_dict import convert


DICT_SPECS = [
    ("cet6", "CET6_T.json"),
    ("kaoyan", "KaoYan_3_T.json"),
    ("ielts", "IELTS_3_T.json"),
]


def main():
    parser = argparse.ArgumentParser(description="从 Qwerty Learner 的 JSON 文件重建内置考试词库")
    parser.add_argument("--source-dir", type=Path, default=Path("/tmp/qwerty-learner/public/dicts"))
    parser.add_argument("--output-dir", type=Path, default=Path("files/dicts"))
    args = parser.parse_args()

    try:
        # Validate all three sources before replacing any bundled data.
        decks = {
            name: convert([args.source_dir / source], strict=True)
            for name, source in DICT_SPECS
        }
        for name, deck in decks.items():
            deck.write(args.output_dir / f"{name}.txt")
    except (OSError, ValueError) as error:
        parser.exit(1, f"导入失败，{error}\n")


if __name__ == "__main__":
    main()

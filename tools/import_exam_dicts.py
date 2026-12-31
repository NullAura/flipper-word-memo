#!/usr/bin/env python3
"""Rebuild the Kaoyan and IELTS decks. CET-4 and CET-6 come from build_ecdict.py."""

import argparse
from pathlib import Path

if __package__:
    from .import_dict import convert
else:
    from import_dict import convert


DICT_SPECS = [
    ("kaoyan", "KaoYan_3_T.json"),
    ("ielts", "IELTS_3_T.json"),
]


def main():
    parser = argparse.ArgumentParser(description="从 Qwerty Learner 的 JSON 文件重建考研和雅思词库")
    parser.add_argument("--source-dir", type=Path, default=Path("/tmp/qwerty-learner/public/dicts"))
    parser.add_argument("--output-dir", type=Path, default=Path("files/dicts"))
    args = parser.parse_args()

    try:
        # Validate both sources before replacing either file.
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

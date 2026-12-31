#!/usr/bin/env python3
"""Convert one or more vocabulary files to a Word Memo dictionary."""

from __future__ import annotations

import argparse
import csv
import io
import json
import sys
import tempfile
import unicodedata
from dataclasses import dataclass
from pathlib import Path

MAX_WORD_BYTES = 95
MAX_MEANING_BYTES = 511
MAX_ENTRIES = 16384
WORD_KEYS = ("word", "name", "term", "headword", "front", "单词", "词条", "英文", "词头")
MEANING_KEYS = (
    "meaning", "translation", "trans", "translations", "释义", "中文", "中文释义",
    "翻译", "词义", "definition", "back",
)


def columns(keys):
    """Find the two fields in a spreadsheet header or a JSON record."""
    positions = {key.strip().casefold(): i for i, key in enumerate(keys)}
    word = next((positions[k] for k in WORD_KEYS if k in positions), None)
    meaning = next((positions[k] for k in MEANING_KEYS if k in positions), None)
    if word is not None and meaning is not None:
        return word, meaning
    return None


def json_rows(text):
    def unique_keys(pairs):
        # json.loads normally discards all but the last value of a repeated key.
        obj = {}
        for key, value in pairs:
            if key in obj:
                raise ValueError(f"JSON 对象中存在重复键 {key!r}，多个释义请使用数组")
            obj[key] = value
        return obj

    data = json.loads(text, object_pairs_hook=unique_keys)
    if isinstance(data, dict):
        if columns(data):
            data = [data]
        else:
            for key in ("words", "entries", "data", "items"):
                items = data.get(key)
                if isinstance(items, list) and (not items or isinstance(items[0], (dict, list))):
                    data = items
                    break
            else:
                data = list(data.items())  # {"apple": "苹果", "pear": "梨"}
    if not isinstance(data, list):
        raise ValueError("JSON 顶层需要数组或对象")
    for i, row in enumerate(data, 1):
        if isinstance(row, dict):
            indices = columns(row)
            values = list(row.values())
            row = [values[j] for j in indices] if indices else []
        yield f"第 {i} 条", row if isinstance(row, (list, tuple)) else []


def table_rows(text, fmt):
    stream = io.StringIO(text)
    if fmt == "txt":
        rows = (line.split("|", 1) for line in stream)
    else:
        rows = csv.reader(
            stream, delimiter="," if fmt == "csv" else "\t", strict=True, skipinitialspace=True
        )
    start = 1
    first = True
    indices = None
    header_size = 0
    try:
        for row in rows:
            line = start
            start = start + 1 if fmt == "txt" else rows.line_num + 1
            if not row or (len(row) == 1 and not row[0].strip()) or row[0].lstrip().startswith("#"):
                continue
            if first:
                first = False
                indices = columns(row)
                if indices:
                    header_size = len(row)
                    continue
            # Extra, unlabelled columns may be an unquoted comma inside a translation.
            # Pass them to merge_row as malformed instead of silently dropping text.
            if indices and len(row) <= header_size:
                row = [row[i] for i in indices if i < len(row)]
            yield str(line), row
    except csv.Error as error:
        raise ValueError(f"第 {start} 行解析失败，{error}") from error


def detect_format(path, text):
    known = {".csv": "csv", ".tsv": "tsv", ".json": "json"}
    if path.suffix.lower() in known:
        return known[path.suffix.lower()]
    # Unknown extensions and .txt are common for both pipe- and tab-separated exports.
    for line in io.StringIO(text):
        if line.lstrip().startswith("#"):
            continue
        for c in line:
            if c in "|\t":
                return "txt" if c == "|" else "tsv"
        if "," in line:
            return "csv"
    return "txt"


def read_rows(path, fmt, encoding):
    try:
        text = path.read_text(encoding=encoding).removeprefix("\ufeff")
        if fmt == "auto":
            fmt = detect_format(path, text)
        yield from json_rows(text) if fmt == "json" else table_rows(text, fmt)
    except (UnicodeDecodeError, LookupError) as error:
        raise ValueError(f"{path} 无法按 {encoding} 解码，请使用 --encoding 指定编码 ({error})") from error
    except ValueError as error:
        raise ValueError(f"{path} {error}") from error


def clean(value, form="NFC"):
    if not isinstance(value, str):
        raise ValueError("单词及释义必须为文本")
    value = " ".join(unicodedata.normalize(form, value).split())
    if any(unicodedata.category(c) in ("Cc", "Cs", "Cf") for c in value):
        raise ValueError("含控制字符或不可见格式字符")
    return value


def merge_row(entries, row, ignore_case):
    if len(row) > 2:
        raise ValueError("列数过多，多列文件请加表头，CSV 中含逗号的释义需用双引号包围")
    if len(row) != 2:
        raise ValueError("缺少单词或释义列")
    word = clean(row[0], "NFKC")
    if not word or word.startswith("#") or "|" in word:
        raise ValueError("单词不能为空、以 # 开头或包含 |")
    if len(word.encode()) > MAX_WORD_BYTES:
        raise ValueError(f"单词超过 {MAX_WORD_BYTES} 字节")

    raw = row[1] if isinstance(row[1], list) else [row[1]]
    senses = [s.strip() for item in raw for s in clean(item).split("；")]
    if not any(senses):
        raise ValueError("释义为空")

    key = word.casefold() if ignore_case else word
    spelling, previous = entries.get(key, (word, []))
    # Do not mutate a previously accepted entry if the merged row would be too long.
    merged = list(dict.fromkeys(previous + [s for s in senses if s]))
    if len("；".join(merged).encode()) > MAX_MEANING_BYTES:
        raise ValueError(f"合并后的释义超过 {MAX_MEANING_BYTES} 字节")
    entries[key] = (spelling, merged)
    return bool(previous)


def check_font(lines):
    if __package__:
        from .generate_zh_font import load_font, supports_char
    else:
        from generate_zh_font import load_font, supports_char

    try:
        font = load_font()
    except FileNotFoundError:
        print("警告：找不到 files/font.bin，未检查字形", file=sys.stderr)
        return
    missing = sorted(c for c in set("".join(lines)) if not supports_char(font, c))
    if missing:
        print(f"警告：字库缺少 {len(missing)} 种字符，仍保留原文。", file=sys.stderr)
        for c in missing[:10]:
            first = next(i for i, line in enumerate(lines, 1) if c in line)
            print(f"  {c!r} (U+{ord(c):04X}) 首次出现于合并后第 {first} 词", file=sys.stderr)


@dataclass
class Deck:
    sources: list[Path]
    lines: list[str]

    def write(self, output):
        if output.suffix.lower() != ".txt" or len(output.name.encode()) > 95:
            raise ValueError("输出文件必须为 .txt，文件名含扩展名最多 95 字节")
        if output.name.startswith(".") or any(c in '<>:"/\\|?*' or ord(c) < 32 for c in output.name):
            raise ValueError(f"SD 卡不支持该文件名 {output.name!r}")
        if any(
            source.resolve() == output.resolve() or (output.exists() and source.samefile(output))
            for source in self.sources
        ):
            raise ValueError(f"不可覆盖输入文件 {output}")
        output.parent.mkdir(parents=True, exist_ok=True)
        # A partial write (e.g. out of space on the SD card) must not replace a good list.
        tmp = tempfile.NamedTemporaryFile(dir=output.parent, delete=False)
        try:
            with tmp:
                tmp.write(("\n".join(self.lines) + "\n").encode())
            Path(tmp.name).replace(output)
        finally:
            Path(tmp.name).unlink(missing_ok=True)
        print(f"已生成 {output}，可复制到 /ext/apps_data/word_memo/dicts/")


def convert(sources, *, fmt="auto", encoding="utf-8", ignore_case=False, strict=False):
    entries = {}
    duplicates = skipped = 0
    for path in sources:
        for location, row in read_rows(path, fmt, encoding):
            try:
                duplicates += merge_row(entries, row, ignore_case)
            except ValueError as error:
                print(f"{path}:{location} 跳过，{error}", file=sys.stderr)
                skipped += 1
            if len(entries) > MAX_ENTRIES:
                raise ValueError(f"{path}:{location} 超过 {MAX_ENTRIES} 词，请拆分词库")

    print(f"共 {len(entries)} 词，合并重复词 {duplicates} 条，跳过 {skipped} 条")
    if not entries:
        raise ValueError("没有可导入的词条")
    lines = [f"{word}|{'；'.join(senses)}" for word, senses in entries.values()]
    check_font(lines)
    if strict and skipped:
        raise ValueError("存在无效词条，未写入文件")
    return Deck(sources, lines)


def main():
    parser = argparse.ArgumentParser(description="将一个或多个词表合并为 Flipper Zero 的 Word Memo 词库")
    parser.add_argument("sources", nargs="+", type=Path, help="输入文件，按给定顺序合并")
    parser.add_argument("-o", "--output", type=Path, help="输出 .txt 路径")
    parser.add_argument("--format", choices=["auto", "txt", "csv", "tsv", "json"], default="auto",
                        help="指定所有输入的格式，默认逐个识别")
    parser.add_argument("--encoding", default="utf-8", help="输入编码，默认 UTF-8，可指定 gb18030 等")
    parser.add_argument("--ignore-case", action="store_true", help="忽略大小写去重，保留首次拼写")
    parser.add_argument("--strict", action="store_true", help="发现无效词条就取消写入")
    parser.add_argument("--check", action="store_true", help="仅预检，有无效词条时返回非零状态")
    args = parser.parse_args()
    if not args.output and not args.check:
        parser.error("需要指定 -o 输出路径或 --check")
    try:
        deck = convert(args.sources, fmt=args.format, encoding=args.encoding,
                       ignore_case=args.ignore_case, strict=args.strict or args.check)
        if not args.check:
            deck.write(args.output)
    except (OSError, ValueError) as error:
        parser.exit(1, f"导入失败，{error}\n")


if __name__ == "__main__":
    main()

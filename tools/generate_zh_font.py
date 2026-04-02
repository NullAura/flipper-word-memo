#!/usr/bin/env python3

from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


GLYPH_WIDTH = 12
GLYPH_HEIGHT = 12
ROW_BYTES = (GLYPH_WIDTH + 7) // 8
GLYPH_BYTES = GLYPH_HEIGHT * ROW_BYTES


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Generate a small bitmap Chinese font for the Word Memo Flipper app."
    )
    parser.add_argument("--font", required=True, help="Path to a TTF/OTF font file.")
    parser.add_argument(
        "--charset",
        default="tools/word_memo_zh_charset.txt",
        help="Text file containing the glyph subset to include.",
    )
    parser.add_argument(
        "--output",
        default="word_memo_zh_font.c",
        help="Output C file path.",
    )
    parser.add_argument(
        "--size",
        type=int,
        default=12,
        help="Font pixel size used during rasterization.",
    )
    parser.add_argument(
        "--source-name",
        default="custom font",
        help="Human-readable font source name for generated comments.",
    )
    return parser.parse_args()


def load_charset(path: Path) -> list[str]:
    charset = []
    seen = set()

    for raw_line in path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue

        for char in line:
            if char.isspace() or char in seen:
                continue
            seen.add(char)
            charset.append(char)

    charset.sort(key=lambda char: ord(char))
    return charset


def rasterize_glyph(font: ImageFont.FreeTypeFont, char: str) -> list[int]:
    image = Image.new("L", (GLYPH_WIDTH, GLYPH_HEIGHT), 0)
    draw = ImageDraw.Draw(image)

    bbox = draw.textbbox((0, 0), char, font=font)
    glyph_width = bbox[2] - bbox[0]
    glyph_height = bbox[3] - bbox[1]

    x = (GLYPH_WIDTH - glyph_width) // 2 - bbox[0]
    y = (GLYPH_HEIGHT - glyph_height) // 2 - bbox[1]

    draw.text((x, y), char, fill=255, font=font)

    bitmap = [0] * GLYPH_BYTES
    for row in range(GLYPH_HEIGHT):
        for column in range(GLYPH_WIDTH):
            if image.getpixel((column, row)) >= 128:
                bitmap[row * ROW_BYTES + (column // 8)] |= 1 << (column % 8)

    return bitmap


def format_bitmap(bitmap: list[int]) -> str:
    return ", ".join(f"0x{value:02X}" for value in bitmap)


def render_output(chars: list[str], bitmaps: list[list[int]], source_name: str) -> str:
    lines = [
        "#include \"word_memo_zh_font.h\"",
        "",
        "#include <stdbool.h>",
        "#include <stdint.h>",
        "",
        "#define WORD_MEMO_ZH_GLYPH_WIDTH   12U",
        "#define WORD_MEMO_ZH_GLYPH_HEIGHT  12U",
        "#define WORD_MEMO_ZH_GLYPH_ADVANCE 12U",
        "#define WORD_MEMO_ZH_SPACE_WIDTH   4U",
        "#define WORD_MEMO_ZH_ROW_BYTES     2U",
        "#define WORD_MEMO_ZH_GLYPH_BYTES   24U",
        "",
        "typedef struct {",
        "    uint32_t codepoint;",
        "    uint8_t bitmap[WORD_MEMO_ZH_GLYPH_BYTES];",
        "} WordMemoZhGlyph;",
        "",
        f"/* Generated from {source_name}. */",
        "static const WordMemoZhGlyph word_memo_zh_glyphs[] = {",
    ]

    for char, bitmap in zip(chars, bitmaps):
        lines.append(
            f"    {{0x{ord(char):04X}, {{{format_bitmap(bitmap)}}}}}, /* {char} */"
        )

    lines.extend(
        [
            "};",
            "",
            "static uint32_t word_memo_zh_decode_utf8(const char** cursor) {",
            "    const uint8_t* text = (const uint8_t*)(*cursor);",
            "    uint32_t codepoint = 0;",
            "",
            "    if(text[0] < 0x80) {",
            "        *cursor += 1;",
            "        return text[0];",
            "    }",
            "",
            "    if((text[0] & 0xE0) == 0xC0) {",
            "        codepoint = ((uint32_t)(text[0] & 0x1F) << 6) | (uint32_t)(text[1] & 0x3F);",
            "        *cursor += 2;",
            "        return codepoint;",
            "    }",
            "",
            "    if((text[0] & 0xF0) == 0xE0) {",
            "        codepoint = ((uint32_t)(text[0] & 0x0F) << 12) |",
            "                    ((uint32_t)(text[1] & 0x3F) << 6) |",
            "                    (uint32_t)(text[2] & 0x3F);",
            "        *cursor += 3;",
            "        return codepoint;",
            "    }",
            "",
            "    if((text[0] & 0xF8) == 0xF0) {",
            "        codepoint = ((uint32_t)(text[0] & 0x07) << 18) |",
            "                    ((uint32_t)(text[1] & 0x3F) << 12) |",
            "                    ((uint32_t)(text[2] & 0x3F) << 6) |",
            "                    (uint32_t)(text[3] & 0x3F);",
            "        *cursor += 4;",
            "        return codepoint;",
            "    }",
            "",
            "    *cursor += 1;",
            "    return '?';",
            "}",
            "",
            "static const WordMemoZhGlyph* word_memo_zh_find_glyph(uint32_t codepoint) {",
            "    size_t left = 0;",
            "    size_t right = sizeof(word_memo_zh_glyphs) / sizeof(word_memo_zh_glyphs[0]);",
            "",
            "    while(left < right) {",
            "        size_t middle = left + ((right - left) / 2);",
            "        uint32_t middle_codepoint = word_memo_zh_glyphs[middle].codepoint;",
            "",
            "        if(middle_codepoint == codepoint) return &word_memo_zh_glyphs[middle];",
            "        if(middle_codepoint < codepoint) {",
            "            left = middle + 1;",
            "        } else {",
            "            right = middle;",
            "        }",
            "    }",
            "",
            "    return NULL;",
            "}",
            "",
            "bool word_memo_zh_can_render(const char* text) {",
            "    const char* cursor = text;",
            "",
            "    while(*cursor != '\\0') {",
            "        uint32_t codepoint = word_memo_zh_decode_utf8(&cursor);",
            "",
            "        if((codepoint == ' ') || (codepoint == '\\n')) continue;",
            "        if(codepoint < 0x80) return false;",
            "        if(word_memo_zh_find_glyph(codepoint) == NULL) return false;",
            "    }",
            "",
            "    return true;",
            "}",
            "",
            "size_t word_memo_zh_text_width(const char* text) {",
            "    const char* cursor = text;",
            "    size_t width = 0;",
            "",
            "    while(*cursor != '\\0') {",
            "        uint32_t codepoint = word_memo_zh_decode_utf8(&cursor);",
            "",
            "        if(codepoint == ' ') {",
            "            width += WORD_MEMO_ZH_SPACE_WIDTH;",
            "        } else if(codepoint == '\\n') {",
            "            break;",
            "        } else {",
            "            width += WORD_MEMO_ZH_GLYPH_ADVANCE;",
            "        }",
            "    }",
            "",
            "    return width;",
            "}",
            "",
            "size_t word_memo_zh_line_height(void) {",
            "    return WORD_MEMO_ZH_GLYPH_HEIGHT;",
            "}",
            "",
            "void word_memo_zh_draw(Canvas* canvas, int32_t x, int32_t y, const char* text) {",
            "    const char* cursor = text;",
            "",
            "    while(*cursor != '\\0') {",
            "        uint32_t codepoint = word_memo_zh_decode_utf8(&cursor);",
            "",
            "        if(codepoint == ' ') {",
            "            x += WORD_MEMO_ZH_SPACE_WIDTH;",
            "            continue;",
            "        }",
            "",
            "        if(codepoint == '\\n') break;",
            "",
            "        const WordMemoZhGlyph* glyph = word_memo_zh_find_glyph(codepoint);",
            "        if(glyph != NULL) {",
            "            canvas_draw_xbm(",
            "                canvas,",
            "                x,",
            "                y,",
            "                WORD_MEMO_ZH_GLYPH_WIDTH,",
            "                WORD_MEMO_ZH_GLYPH_HEIGHT,",
            "                glyph->bitmap);",
            "        } else {",
            "            canvas_draw_frame(canvas, x + 1, y + 1, 10, 10);",
            "            canvas_draw_line(canvas, x + 1, y + 1, x + 10, y + 10);",
            "            canvas_draw_line(canvas, x + 10, y + 1, x + 1, y + 10);",
            "        }",
            "",
            "        x += WORD_MEMO_ZH_GLYPH_ADVANCE;",
            "    }",
            "}",
            "",
            "void word_memo_zh_draw_centered(Canvas* canvas, int32_t center_x, int32_t y, const char* text) {",
            "    const size_t width = word_memo_zh_text_width(text);",
            "    const int32_t start_x = center_x - (int32_t)(width / 2);",
            "    word_memo_zh_draw(canvas, start_x, y, text);",
            "}",
            "",
        ]
    )

    return "\n".join(lines)


def main() -> None:
    args = parse_args()
    charset_path = Path(args.charset)
    output_path = Path(args.output)

    chars = load_charset(charset_path)
    font = ImageFont.truetype(args.font, args.size)
    bitmaps = [rasterize_glyph(font, char) for char in chars]

    output_path.write_text(
        render_output(chars, bitmaps, args.source_name),
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()

#pragma once

#include <gui/canvas.h>

#include <stdbool.h>
#include <stddef.h>

bool word_memo_zh_can_render(const char* text);
size_t word_memo_zh_text_width(const char* text);
size_t word_memo_zh_line_height(void);
void word_memo_zh_draw(Canvas* canvas, int32_t x, int32_t y, const char* text);
void word_memo_zh_draw_centered(Canvas* canvas, int32_t center_x, int32_t y, const char* text);
void word_memo_zh_truncate(char* text, size_t max_width);

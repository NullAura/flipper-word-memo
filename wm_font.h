#pragma once

#include <storage/storage.h>
#include <stddef.h>
#include <stdint.h>

#define WM_COLUMNS 16U

typedef struct WmFont WmFont;

/* Packed XBM, one byte per 8-pixel cell, rows have exactly 'cells' bytes. */
typedef struct {
    uint8_t cells;
    uint8_t bits[WM_COLUMNS * 16];
} WmLine;

WmFont* wm_font_open(Storage* storage);
void wm_font_free(WmFont* font);
bool wm_font_ok(const WmFont* font);

/* Labels are ellipsized. Study text is always available in full, two lines per page. */
void wm_label(WmFont* font, WmLine* line, const char* text, size_t cells);
size_t wm_pages(const char* text);
void wm_page(WmFont* font, WmLine lines[2], const char* text, size_t page);

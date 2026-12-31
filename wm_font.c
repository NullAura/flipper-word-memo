#include "wm_font.h"
#include "wm_utf8.h"

#include <stdlib.h>
#include <string.h>

#define FONT_MAGIC       "WMFONT01"
#define FONT_HEADER_SIZE (sizeof(FONT_MAGIC) - 1)
#define GLYPH_BYTES      32U

typedef struct {
    uint32_t cp;
    uint8_t bitmap[GLYPH_BYTES];
} Glyph;

struct WmFont {
    File* file;
    Glyph cache[96];
    size_t next;
    bool ok;
};

/* Same order as tools/generate_zh_font.py. No index or font is loaded into RAM. */
static const uint16_t ranges[][2] =
    {{0x0020, 0x04FF}, {0x2000, 0x26FF}, {0x3000, 0x9FFF}, {0xFF00, 0xFFEF}};

static uint32_t glyph_offset(uint32_t cp) {
    uint32_t offset = FONT_HEADER_SIZE;
    for(size_t i = 0; i < sizeof(ranges) / sizeof(ranges[0]); ++i) {
        uint32_t first = ranges[i][0], last = ranges[i][1];
        if(cp >= first && cp <= last) return offset + GLYPH_BYTES * (cp - first);
        offset += GLYPH_BYTES * (last - first + 1);
    }
    return 0;
}

WmFont* wm_font_open(Storage* storage) {
    WmFont* font = calloc(1, sizeof(WmFont));
    font->file = storage_file_alloc(storage);
    char header[FONT_HEADER_SIZE];
    font->ok = storage_file_open(
                   font->file, APP_ASSETS_PATH("font.bin"), FSAM_READ, FSOM_OPEN_EXISTING) &&
               storage_file_size(font->file) == glyph_offset(0xFFEF) + GLYPH_BYTES &&
               storage_file_read(font->file, header, sizeof(header)) == sizeof(header) &&
               !memcmp(header, FONT_MAGIC, sizeof(header));
    return font;
}

void wm_font_free(WmFont* font) {
    storage_file_close(font->file);
    storage_file_free(font->file);
    free(font);
}

bool wm_font_ok(const WmFont* font) {
    return font->ok;
}

static bool space(uint32_t cp) {
    return cp == ' ' || cp == '\t' || cp == 0xA0 || cp == 0x3000;
}

/* Width is determined without touching the card, including on pages not yet shown. */
static size_t width(uint32_t cp) {
    if((cp >= 0x35C && cp <= 0x362) || cp == 0x488 || cp == 0x489 || cp == 0x2057) return 2;
    if(cp < 0x500 || (cp >= 0x2000 && cp < 0x2060) || cp == 0x303F ||
       (cp >= 0xFF61 && cp <= 0xFFDC) || (cp >= 0xFFE8 && cp <= 0xFFEE))
        return 1;
    return 2;
}

static const uint8_t* glyph(WmFont* font, uint32_t cp) {
    static const uint8_t blank[GLYPH_BYTES] = {0};
    static const uint8_t missing[GLYPH_BYTES] = {0,    0, 0,    0, 0x7E, 0, 0x42, 0,
                                                 0x5A, 0, 0x52, 0, 0x52, 0, 0x4A, 0,
                                                 0x4A, 0, 0x42, 0, 0x4A, 0, 0x42, 0,
                                                 0x7E, 0, 0,    0, 0,    0, 0,    0};
    if(space(cp)) return blank;
    for(size_t i = 0; i < sizeof(font->cache) / sizeof(Glyph); ++i) {
        if(font->cache[i].cp == cp) return font->cache[i].bitmap;
    }
    uint32_t offset = glyph_offset(cp);
    if(!offset || !font->ok) return missing;
    Glyph* item = &font->cache[font->next];
    item->cp = 0;
    font->next = (font->next + 1) % (sizeof(font->cache) / sizeof(Glyph));
    if(!storage_file_seek(font->file, offset, true) ||
       storage_file_read(font->file, item->bitmap, GLYPH_BYTES) != GLYPH_BYTES) {
        font->ok = false;
        return missing;
    }
    item->cp = cp;
    if(!memcmp(item->bitmap, blank, GLYPH_BYTES)) memcpy(item->bitmap, missing, GLYPH_BYTES);
    return item->bitmap;
}

static void paint(WmFont* font, WmLine* line, const char* start, const char* end, bool ellipsis) {
    size_t column = 0;
    while(start < end || ellipsis) {
        uint32_t cp = 0x2026;
        if(start < end) {
            cp = wm_utf8_next(&start);
        } else {
            ellipsis = false;
        }
        const uint8_t* bitmap = glyph(font, cp);
        size_t cells = width(cp);
        for(size_t y = 0; y < 16; ++y) {
            memcpy(line->bits + y * line->cells + column, bitmap + y * 2, cells);
        }
        column += cells;
    }
}

void wm_label(WmFont* font, WmLine* line, const char* text, size_t cells) {
    if(cells > WM_COLUMNS) cells = WM_COLUMNS;
    line->cells = 0;
    if(!cells) return;
    const char* end = text;
    const char* prev = text;
    size_t prev_cells = 0;
    while(*end) {
        const char* next = end;
        size_t w = width(wm_utf8_next(&next));
        if(line->cells + w > cells) {
            if(line->cells == cells) {
                end = prev;
                line->cells = prev_cells;
            }
            line->cells++;
            paint(font, line, text, end, true);
            return;
        }
        prev = end;
        prev_cells = line->cells;
        line->cells += w;
        end = next;
    }
    paint(font, line, text, end, false);
}

static bool latin(uint32_t cp) {
    return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9') ||
           (cp >= 0xC0 && cp < 0x300) || cp == '\'';
}

static bool opening(uint32_t cp) {
    return cp == '[' || cp == '(' || cp == 0x3010 || cp == 0xFF08 || cp == 0x300A || cp == 0x201C;
}

static bool closing(uint32_t cp) {
    return cp == 0xFF0C || cp == 0x3001 || cp == 0x3002 || cp == 0xFF1B || cp == 0xFF09 ||
           cp == 0x3011 || cp == 0xFF01 || cp == 0xFF1F || cp == 0x300B || cp == 0x201D ||
           cp == ',' || cp == '.' || cp == ';' || cp == ')' || cp == ']';
}

static const char* skip_spaces(const char* p) {
    while(*p) {
        const char* next = p;
        if(!space(wm_utf8_next(&next))) break;
        p = next;
    }
    return p;
}

/* Prefer breaking before a Latin token or after Chinese punctuation. Long
 * tokens still advance by at least one full Unicode scalar on every line. */
static const char* wrap(const char* start, WmFont* font, WmLine* line) {
    const char *p = start, *boundary = start;
    size_t cells = 0;
    uint32_t last = 0;
    while(*p) {
        const char* next = p;
        uint32_t cp = wm_utf8_next(&next);
        if(!opening(last) && !closing(cp) && !(latin(last) && latin(cp))) {
            boundary = p;
        }
        if(cells + width(cp) > WM_COLUMNS) {
            if(boundary > start) p = boundary;
            break;
        }
        p = next;
        cells += width(cp);
        last = cp;
    }
    if(line) {
        const char* end = start;
        size_t used = 0;
        line->cells = 0;
        for(const char* q = start; q < p;) {
            uint32_t cp = wm_utf8_next(&q);
            used += width(cp);
            if(!space(cp)) {
                end = q;
                line->cells = used;
            }
        }
        paint(font, line, start, end, false);
    }
    return skip_spaces(p);
}

size_t wm_pages(const char* text) {
    size_t rows = 0;
    for(text = skip_spaces(text); *text; rows++)
        text = wrap(text, NULL, NULL);
    return (rows + 1) / 2;
}

void wm_page(WmFont* font, WmLine lines[2], const char* text, size_t page) {
    text = skip_spaces(text);
    while(page-- && *text) {
        text = wrap(text, NULL, NULL);
        text = wrap(text, NULL, NULL);
    }
    text = wrap(text, font, &lines[0]);
    wrap(text, font, &lines[1]);
}

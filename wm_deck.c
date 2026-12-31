#include "wm_deck.h"
#include "wm_utf8.h"

#include <stdlib.h>
#include <string.h>

/* Keep a 4 KiB index even for the largest decks. Each lookup starts at the
 * previous anchor and reuses the last SD block for neighboring cards. */
#define WM_STRIDE 16U

struct WmDeck {
    File* file;
    bool opened;
    WmScanResult status;
    uint32_t fingerprint;
    uint32_t size;
    size_t count;
    size_t skipped;
    uint32_t offsets[WM_DECK_MAX / WM_STRIDE];

    uint8_t block[2048];
    uint32_t begin;
    uint32_t end;

    /* Both fields, the separator, BOM, CR, padding and a terminator. */
    char line[sizeof(WmEntry) + 32];
    uint32_t line_start;
    size_t length;
    bool invalid;
};

typedef enum {
    RowPending,
    RowIgnore,
    RowInvalid,
    RowValid,
} RowResult;

static char* trim(char* text) {
    while(*text == ' ' || *text == '\t')
        text++;
    size_t n = strlen(text);
    while(n && (text[n - 1] == ' ' || text[n - 1] == '\t'))
        text[--n] = '\0';
    return text;
}

static bool valid_text(const char* text, size_t capacity) {
    if(!*text || strlen(text) >= capacity) return false;
    bool visible = false;
    while(*text) {
        uint32_t cp = wm_utf8_next(&text);
        if(cp == UINT32_MAX || cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) return false;
        if(cp != ' ' && cp != 0xA0 && cp != 0x3000) visible = true;
    }
    return visible;
}

/* Parsing must be identical when building the sparse index and when walking
 * from an anchor. Only the requested card needs to be copied. */
static RowResult parse_line(WmDeck* deck, WmEntry* entry) {
    char* line = deck->line;
    if(!deck->line_start && strncmp(line, "\xEF\xBB\xBF", 3) == 0) line += 3;

    char* first = line;
    while(*first == ' ' || *first == '\t')
        first++;
    if(*first == '#') return RowIgnore;
    if(deck->invalid) return RowInvalid;
    if(!*first) return RowIgnore;

    char* separator = line;
    while(*separator && *separator != '|' && *separator != '\t')
        separator++;
    if(!*separator) return RowInvalid;
    *separator = '\0';
    char* word = trim(line);
    char* meaning = trim(separator + 1);
    for(char* p = meaning; *p; p++) {
        if(*p == '\t') *p = ' ';
    }
    if(!valid_text(word, sizeof(entry->word)) || !valid_text(meaning, sizeof(entry->meaning))) {
        return RowInvalid;
    }
    if(entry) {
        memcpy(entry->word, word, strlen(word) + 1);
        memcpy(entry->meaning, meaning, strlen(meaning) + 1);
    }
    return RowValid;
}

static RowResult consume(WmDeck* deck, uint32_t pos, uint8_t ch, WmEntry* entry) {
    if(ch != '\n') {
        if(!ch || deck->length >= sizeof(deck->line) - 1) {
            /* Discard through LF, never turn the tail into another record. */
            deck->invalid = true;
        } else {
            deck->line[deck->length++] = (char)ch;
        }
        if(pos + 1 < deck->size) return RowPending;
    }
    if(deck->length && deck->line[deck->length - 1] == '\r') deck->length--;
    deck->line[deck->length] = '\0';
    RowResult result = parse_line(deck, entry);
    deck->length = 0;
    deck->invalid = false;
    return result;
}

static bool read_block(WmDeck* deck, uint32_t pos) {
    size_t bytes = deck->size - pos;
    if(bytes > sizeof(deck->block)) bytes = sizeof(deck->block);
    deck->begin = deck->end = pos;
    size_t read = storage_file_read(deck->file, deck->block, bytes);
    if(!read || storage_file_get_error(deck->file) != FSE_OK) return false;
    deck->end += read;
    return true;
}

WmDeck* wm_deck_alloc(Storage* storage) {
    WmDeck* deck = calloc(1, sizeof(WmDeck));
    if(!deck) return NULL;
    deck->file = storage_file_alloc(storage);
    if(!deck->file) {
        free(deck);
        return NULL;
    }
    deck->status = WmScanError;
    return deck;
}

void wm_deck_free(WmDeck* deck) {
    if(!deck) return;
    wm_deck_close(deck);
    storage_file_free(deck->file);
    free(deck);
}

void wm_deck_close(WmDeck* deck) {
    if(deck->opened) storage_file_close(deck->file);
    deck->opened = false;
    deck->status = WmScanError;
    deck->begin = deck->end = deck->size = 0;
    deck->line_start = deck->length = 0;
    deck->invalid = false;
    deck->count = deck->skipped = 0;
}

bool wm_deck_open(WmDeck* deck, const char* path) {
    wm_deck_close(deck);
    if(!storage_file_open(deck->file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_close(deck->file);
        return false;
    }
    deck->opened = true;
    uint64_t size = storage_file_size(deck->file);
    if(size > UINT32_MAX || storage_file_get_error(deck->file) != FSE_OK) {
        wm_deck_close(deck);
        return false;
    }
    deck->size = (uint32_t)size;
    deck->fingerprint = 2166136261U; /* FNV-1a over original bytes, including comments */
    deck->status = WmScanMore;
    return true;
}

WmScanResult wm_deck_scan(WmDeck* deck) {
    if(deck->status != WmScanMore) return deck->status;
    if(!deck->size) {
        deck->status = WmScanDone;
    } else if(!read_block(deck, deck->end)) {
        deck->status = WmScanError;
    } else {
        for(uint32_t pos = deck->begin; pos < deck->end; pos++) {
            uint8_t ch = deck->block[pos - deck->begin];
            deck->fingerprint = (deck->fingerprint ^ ch) * 16777619U;
            RowResult result = consume(deck, pos, ch, NULL);
            if(result == RowPending) continue;
            if(result == RowValid) {
                if(deck->count == WM_DECK_MAX) {
                    deck->status = WmScanFull;
                    return deck->status;
                }
                if(deck->count % WM_STRIDE == 0) {
                    deck->offsets[deck->count / WM_STRIDE] = deck->line_start;
                }
                deck->count++;
            } else if(result == RowInvalid) {
                deck->skipped++;
            }
            deck->line_start = pos + 1;
        }
        if(deck->end == deck->size) deck->status = WmScanDone;
    }
    return deck->status;
}

uint8_t wm_deck_percent(WmDeck* deck) {
    if(deck->status == WmScanDone) return 100;
    return deck->size ? (uint64_t)deck->end * 100 / deck->size : 0;
}

uint32_t wm_deck_fingerprint(WmDeck* deck) {
    return deck->status == WmScanDone ? deck->fingerprint : 0;
}

size_t wm_deck_count(WmDeck* deck) {
    return deck->count;
}

size_t wm_deck_skipped(WmDeck* deck) {
    return deck->skipped;
}

bool wm_deck_read(WmDeck* deck, size_t index, WmEntry* entry) {
    if(deck->status != WmScanDone || index >= deck->count || !entry) return false;
    size_t remaining = index % WM_STRIDE;
    uint32_t pos = deck->offsets[index / WM_STRIDE];
    deck->line_start = pos;
    deck->length = 0;
    deck->invalid = false;

    if(pos < deck->begin || pos >= deck->end) {
        if(!storage_file_seek(deck->file, pos, true) || !read_block(deck, pos)) return false;
    }
    while(pos < deck->size) {
        if(pos == deck->end && !read_block(deck, pos)) return false;
        uint8_t ch = deck->block[pos - deck->begin];
        RowResult result = consume(deck, pos++, ch, remaining ? NULL : entry);
        if(result == RowPending) continue;
        deck->line_start = pos;
        if(result == RowValid) {
            if(!remaining) return true;
            remaining--;
        }
    }
    return false;
}

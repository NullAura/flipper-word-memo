#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <storage/storage.h>

#define WM_DECK_MAX 16384U

typedef struct {
    char word[96];
    char meaning[512];
} WmEntry;

typedef struct WmDeck WmDeck;

typedef enum {
    WmScanMore,
    WmScanDone,
    WmScanError,
    WmScanFull,
} WmScanResult;

WmDeck* wm_deck_alloc(Storage* storage);
void wm_deck_free(WmDeck* deck);
bool wm_deck_open(WmDeck* deck, const char* path);
void wm_deck_close(WmDeck* deck);

/* Advance one block at a time. Close the deck at any point to cancel.
 * Only WmScanDone makes the fingerprint and random access available. */
WmScanResult wm_deck_scan(WmDeck* deck);
uint8_t wm_deck_percent(WmDeck* deck);
uint32_t wm_deck_fingerprint(WmDeck* deck);
size_t wm_deck_count(WmDeck* deck);
size_t wm_deck_skipped(WmDeck* deck);
bool wm_deck_read(WmDeck* deck, size_t index, WmEntry* entry);

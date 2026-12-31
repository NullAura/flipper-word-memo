#pragma once

#include "wm_deck.h"

typedef enum {
    WmNew,
    WmKnown,
    WmAgain,
    WmAll, /* Filter only */
} WmMark;

typedef struct {
    uint32_t count;
    uint32_t cursor; /* Keep the normal position while reviewing a filtered list. */
    uint32_t fingerprint;
    uint32_t known;
    uint32_t again;
    bool dirty;
    uint8_t marks[WM_DECK_MAX / 4];
    char path[64];
} WmProgress;

bool wm_progress_load(
    WmProgress* progress,
    Storage* storage,
    const char* deck_path,
    uint32_t fingerprint,
    size_t count);
bool wm_progress_save(WmProgress* progress, Storage* storage);
void wm_progress_clear(WmProgress* progress);
WmMark wm_get_mark(const WmProgress* progress, size_t index);
void wm_set_mark(WmProgress* progress, size_t index, WmMark mark);
size_t wm_total(const WmProgress* progress, WmMark filter);
/* Returns count when the selected filter is empty. */
size_t wm_step(const WmProgress* progress, size_t index, WmMark filter, bool forward);

#pragma once

#include "wm_font.h"
#include <gui/canvas.h>

typedef enum {
    WmLibrary,
    WmLoading,
    WmImport,
    WmJump,
    WmQuestion,
    WmAnswer,
    WmOptions,
    WmNotice,
    WmConfirm,
} WmScreen;

/* A published frame contains no pointers to mutable app state. */
typedef struct {
    WmScreen screen;
    char title[32];
    char ascii_word[32];
    char right[24];
    char message[32];
    char action[32];
    char badge[3][12];
    size_t scroll;
    size_t selected;
    size_t progress;
    WmLine rows[3];
} WmFrame;

void wm_draw(Canvas* canvas, const WmFrame* frame);

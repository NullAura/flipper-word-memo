#include "wm_ui.h"

static void center(Canvas* c, int y, const char* text) {
    canvas_draw_str_aligned(c, 64, y, AlignCenter, AlignBottom, text);
}

static void right(Canvas* c, int x, int y, const char* text) {
    canvas_draw_str_aligned(c, x, y, AlignRight, AlignBottom, text);
}

static void line(Canvas* c, const WmLine* row, int x, int y) {
    if(!row->cells) return;
    int w = row->cells * 8;
    if(x < 0) x = (128 - w) / 2;
    canvas_draw_xbm(c, x, y, w, 16, row->bits);
}

static void heading(Canvas* c, const WmFrame* f) {
    canvas_set_font(c, FontSecondary);
    if(f->screen == WmLibrary) {
        /* Open book, 13 x 9. */
        canvas_draw_frame(c, 2, 2, 7, 9);
        canvas_draw_frame(c, 8, 2, 7, 9);
        canvas_draw_box(c, 4, 5, 3, 1);
        canvas_draw_box(c, 10, 5, 3, 1);
        canvas_draw_box(c, 4, 7, 3, 1);
        canvas_draw_box(c, 10, 7, 3, 1);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 19, 10, "Word Memo");
        canvas_set_font(c, FontSecondary);
        right(c, 104, 9, f->right);
        canvas_draw_str(c, 108, 9, "SD");
        for(int j = 0; j < 4; ++j)
            canvas_draw_box(c, 123 + j, 3 + j, 1, 7 - 2 * j);
    } else {
        canvas_draw_str(c, 2, 9, f->title);
        right(c, 126, 9, f->right);
    }
    if(f->screen == WmLibrary || f->screen == WmOptions) return;
    canvas_draw_line(c, 0, 12, 127, 12);
    if(f->progress) canvas_draw_box(c, 0, 10, f->progress, 2);
}

static void draw_list(Canvas* c, const WmFrame* f) {
    heading(c, f);
    if(f->scroll) {
        for(int y = 16; y < 63; y += 2)
            canvas_draw_dot(c, 126, y);
        canvas_draw_box(c, 125, 14 + f->scroll, 3, 10);
    }
    for(size_t i = 0; i < 3; ++i) {
        int y = 13 + 17 * i;
        bool active = i == f->selected;
        if(active) {
            canvas_draw_rbox(c, 0, y - 1, f->scroll ? 123 : 128, 18, 3);
            canvas_set_color(c, ColorWhite);
            for(int j = 0; j < 4; ++j)
                canvas_draw_box(c, 3 + j, y + 5 + j, 1, 7 - 2 * j);
        }
        line(c, &f->rows[i], 10, y);
        right(c, f->scroll ? 120 : 124, y + 11, f->badge[i]);
        canvas_set_color(c, ColorBlack);
    }
}

static void draw_action(Canvas* c, const char* action) {
    canvas_set_font(c, FontSecondary);
    int w = canvas_string_width(c, action) + 10;
    canvas_draw_rbox(c, 64 - w / 2, 51, w, 13, 3);
    canvas_set_color(c, ColorWhite);
    center(c, 61, action);
    canvas_set_color(c, ColorBlack);
}

static bool draw_compact_word(Canvas* c, const WmFrame* f, int y) {
    if(!f->ascii_word[0]) return false;
    canvas_set_font(c, FontPrimary);
    if(canvas_string_width(c, f->ascii_word) > 126) canvas_set_font(c, FontSecondary);
    if(canvas_string_width(c, f->ascii_word) > 126) return false;
    center(c, y, f->ascii_word);
    return true;
}

static void draw_study(Canvas* c, const WmFrame* f) {
    if(f->screen == WmAnswer) {
        if(draw_compact_word(c, f, 11)) {
            canvas_draw_line(c, 0, 14, 127, 14);
        } else {
            line(c, &f->rows[0], -1, 0);
        }
        line(c, &f->rows[1], -1, f->rows[2].cells ? 17 : 25);
        line(c, &f->rows[2], -1, 34);
    } else {
        heading(c, f);
        bool compact = f->rows[2].cells && draw_compact_word(c, f, 28);
        if(f->rows[2].cells && !compact) {
            line(c, &f->rows[1], -1, 15);
            line(c, &f->rows[2], -1, 32);
        } else {
            if(!compact) line(c, &f->rows[1], -1, 17);
            canvas_set_font(c, FontSecondary);
            if(f->message[0]) {
                int w = canvas_string_width(c, f->message) + 12;
                canvas_draw_rframe(c, 64 - w / 2, 34, w, 15, 4);
                center(c, 45, f->message);
            } else {
                center(c, 45, "Hold  OK  for  menu");
            }
            for(int j = 0; j < 4; ++j) {
                canvas_draw_box(c, 3 + j, 40 - j, 1, 2 * j + 1);
                canvas_draw_box(c, 124 - j, 40 - j, 1, 2 * j + 1);
            }
        }
    }
    draw_action(c, f->action);
    for(int j = 0; j < 4; ++j) {
        canvas_draw_box(c, 5 - j, 54 + j, 2 * j + 1, 1);
        canvas_draw_box(c, 122 - j, 60 - j, 2 * j + 1, 1);
    }
    canvas_draw_box(c, 5, 58, 1, 3);
    canvas_draw_box(c, 122, 54, 1, 3);
    canvas_draw_str(c, 12, 61, "Known");
    right(c, 116, 61, "Again");
}

void wm_draw(Canvas* c, const WmFrame* f) {
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    canvas_set_bitmap_mode(c, true);
    switch(f->screen) {
    case WmLibrary:
    case WmOptions:
        draw_list(c, f);
        break;
    case WmQuestion:
    case WmAnswer:
        draw_study(c, f);
        break;
    case WmImport:
        canvas_set_font(c, FontPrimary);
        center(c, 10, "Add  TXT  or  TSV");
        canvas_draw_line(c, 0, 13, 127, 13);
        canvas_set_font(c, FontSecondary);
        center(c, 28, "/ext/apps_data/");
        center(c, 40, "word_memo/dicts/");
        draw_action(c, "OK  Rescan");
        break;
    case WmJump:
        heading(c, f);
        line(c, &f->rows[0], -1, 16);
        canvas_set_font(c, FontSecondary);
        center(c, 45, f->message);
        draw_action(c, "OK  Go");
        break;
    case WmLoading:
        canvas_set_font(c, FontPrimary);
        center(c, 15, "Reading list");
        canvas_draw_rframe(c, 7, 22, 114, 10, 3);
        if(f->progress) canvas_draw_box(c, 9, 24, f->progress, 6);
        canvas_set_font(c, FontSecondary);
        center(c, 44, f->right);
        center(c, 60, "Back to cancel");
        break;
    case WmNotice:
    case WmConfirm:
        canvas_set_font(c, FontPrimary);
        center(c, 17, f->title);
        canvas_set_font(c, FontSecondary);
        center(c, 34, f->message);
        draw_action(c, f->action);
        break;
    }
    canvas_set_bitmap_mode(c, false);
}

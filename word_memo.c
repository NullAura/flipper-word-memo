#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>
#include <storage/storage.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "wm_deck.h"
#include "wm_font.h"
#include "wm_progress.h"
#include "wm_ui.h"

#define CUSTOM_DIR    APP_DATA_PATH("dicts")
#define CUSTOM_LIMIT  32U
#define NAME_BYTES    96U
#define SAVE_DELAY_MS 2000U

static const struct {
    const char* name;
    const char* title;
    const char* path;
} builtin[] = {
    {"英语四级", "CET-4", APP_ASSETS_PATH("dicts/cet4.txt")},
    {"英语六级", "CET-6", APP_ASSETS_PATH("dicts/cet6.txt")},
    {"考研英语", "Kaoyan", APP_ASSETS_PATH("dicts/kaoyan.txt")},
    {"雅思英语", "IELTS", APP_ASSETS_PATH("dicts/ielts.txt")},
    {"托福英语", "TOEFL", APP_ASSETS_PATH("dicts/toefl.txt")},
    {"GRE 词汇", "GRE", APP_ASSETS_PATH("dicts/gre.txt")},
    {"高考英语", "Gaokao", APP_ASSETS_PATH("dicts/gk.txt")},
    {"中考英语", "ZK", APP_ASSETS_PATH("dicts/zk.txt")},
    {"高频千词", "Top1K", APP_ASSETS_PATH("dicts/common.txt")},
};

static const char* const options[] = {"全部单词", "复习生词", "未学单词", "跳转单词", "清空进度"};

typedef struct {
    Storage* storage;
    Gui* gui;
    ViewPort* port;
    FuriMessageQueue* queue;
    FuriMutex* frame_lock;
    WmFrame published;
    WmFrame pending;

    WmFont* font;
    WmDeck* deck;
    WmProgress progress;
    WmScreen screen;
    WmScreen after_notice;
    WmScreen before_options;
    char notice[32];
    char detail[32];

    char custom[CUSTOM_LIMIT][NAME_BYTES];
    size_t counts[COUNT_OF(builtin) + CUSTOM_LIMIT];
    size_t lists;
    size_t selected;
    char path[sizeof(CUSTOM_DIR) + NAME_BYTES + 1];

    WmEntry entry;
    WmMark filter;
    size_t index;
    size_t option;
    size_t jump;
    WmMark feedback;
    size_t page;
    size_t pages;
    bool save_failed;
} App;

static void notice(App* app, const char* title, const char* detail, WmScreen next) {
    strlcpy(app->notice, title, sizeof(app->notice));
    strlcpy(app->detail, detail, sizeof(app->detail));
    app->after_notice = next;
    app->screen = WmNotice;
}

static void refresh(App* app) {
    app->screen = WmLibrary;
    app->lists = COUNT_OF(builtin);
    app->selected = 0;
    memset(app->counts, 0, sizeof(app->counts));
    bool ok = storage_simply_mkdir(app->storage, CUSTOM_DIR);
    File* dir = storage_file_alloc(app->storage);
    bool opened = storage_dir_open(dir, CUSTOM_DIR);
    bool skipped = false;
    if(opened) {
        FileInfo info;
        char name[256];
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            if((info.flags & FSF_DIRECTORY) || name[0] == '.') continue;
            const char* ext = strrchr(name, '.');
            if(!ext || (strcasecmp(ext, ".txt") && strcasecmp(ext, ".tsv"))) continue;
            size_t n = app->lists - COUNT_OF(builtin);
            if(n >= CUSTOM_LIMIT || strlen(name) >= NAME_BYTES) {
                skipped = true;
                continue;
            }
            while(n && strcasecmp(app->custom[n - 1], name) > 0) {
                memcpy(app->custom[n], app->custom[n - 1], NAME_BYTES);
                n--;
            }
            strlcpy(app->custom[n], name, NAME_BYTES);
            app->lists++;
        }
        FS_Error end = storage_file_get_error(dir);
        ok = ok && (end == FSE_OK || end == FSE_NOT_EXIST);
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    if(!opened || !ok) {
        notice(app, "SD lists unavailable", "Check apps_data folder", WmLibrary);
    } else if(skipped) {
        notice(app, "Some lists skipped", "Max 32, names <= 95 B", WmLibrary);
    }
}

static void open_selected(App* app) {
    if(app->selected < COUNT_OF(builtin)) {
        strlcpy(app->path, builtin[app->selected].path, sizeof(app->path));
    } else {
        snprintf(
            app->path,
            sizeof(app->path),
            CUSTOM_DIR "/%s",
            app->custom[app->selected - COUNT_OF(builtin)]);
    }
    if(wm_deck_open(app->deck, app->path)) {
        app->screen = WmLoading;
    } else {
        notice(app, "Can't open list", "Hold OK to rescan", WmLibrary);
    }
}

static bool show_card(App* app, size_t index) {
    if(!wm_deck_read(app->deck, index, &app->entry)) {
        notice(app, "Can't read card", "Check the SD card", WmLibrary);
        return false;
    }
    app->index = index;
    app->page = 0;
    app->pages = wm_pages(app->entry.word);
    app->screen = WmQuestion;
    if(app->filter == WmAll && app->progress.cursor != index) {
        app->progress.cursor = index;
        app->progress.dirty = true;
    }
    return true;
}

static bool scan(App* app) {
    uint8_t previous = wm_deck_percent(app->deck);
    WmScanResult result = wm_deck_scan(app->deck);
    if(result == WmScanMore) return wm_deck_percent(app->deck) / 5 != previous / 5;
    size_t count = wm_deck_count(app->deck);
    if(result == WmScanFull) {
        notice(app, "List too large", "Max 16384 cards", WmLibrary);
    } else if(result != WmScanDone) {
        notice(app, "Read error", "Check the SD card", WmLibrary);
    } else if(!count) {
        notice(app, "No valid cards", "Use UTF-8 word|meaning", WmLibrary);
    } else {
        app->counts[app->selected] = count;
        app->filter = WmAll;
        bool restored = wm_progress_load(
            &app->progress, app->storage, app->path, wm_deck_fingerprint(app->deck), count);
        if(!restored) {
            /* Never save an empty session over an unreadable progress file. */
            notice(app, "Progress unreadable", "Check SD and retry", WmLibrary);
            return true;
        }
        if(!show_card(app, app->progress.cursor)) return true;
        uint32_t skipped = wm_deck_skipped(app->deck);
        if(skipped) {
            char msg[32];
            snprintf(
                msg,
                sizeof(msg),
                "Skipped  %lu  bad  %s",
                (unsigned long)skipped,
                skipped == 1 ? "row" : "rows");
            notice(app, "List loaded", msg, WmQuestion);
        }
    }
    return true;
}

static void advance(App* app, bool forward, WmMark mark) {
    WmProgress* p = &app->progress;
    if(mark != WmAll) {
        wm_set_mark(p, app->index, mark);
        app->feedback = mark;
    }
    size_t next = wm_step(p, app->index, app->filter, forward);
    if(next == p->count) {
        bool review = app->filter == WmAgain;
        app->filter = WmAll;
        if(show_card(app, p->cursor))
            notice(
                app,
                review ? "Review complete" : "No unseen cards",
                "Back to all cards",
                WmQuestion);
    } else {
        show_card(app, next);
    }
}

static void choose_mode(App* app) {
    WmProgress* p = &app->progress;
    if(app->option == 3) {
        app->screen = WmJump;
        app->jump = 0;
        return;
    }
    if(app->option == 4) {
        app->screen = WmConfirm;
        return;
    }
    WmMark filter = app->option == 1 ? WmAgain : app->option == 2 ? WmNew : WmAll;
    if(!wm_total(p, filter)) {
        if(filter == WmAgain)
            notice(app, "No cards to review", "Down marks a card", WmOptions);
        else
            notice(app, "No unseen cards", "All cards marked", WmOptions);
        return;
    }
    app->filter = filter;
    size_t index = p->cursor;
    if(filter != WmAll) index = wm_step(p, p->count - 1, filter, true);
    show_card(app, index);
}

static void library(App* app) {
    wm_deck_close(app->deck);
    app->screen = WmLibrary;
}

static bool save(App* app) {
    if(wm_progress_save(&app->progress, app->storage)) return true;
    app->save_failed = true;
    notice(app, "Save failed", "OK retries, Back skips", WmLibrary);
    return false;
}

static void move(size_t* selected, size_t count, bool forward) {
    *selected = (*selected + (forward ? 1 : count - 1)) % count;
}

static size_t jump_step(const App* app) {
    size_t count = app->progress.count;
    return count > 1000 ? 100 : count > 100 ? 10 : 5;
}

static void jump(App* app, InputKey key) {
    size_t step = (key == InputKeyLeft || key == InputKeyRight) ? 1 : jump_step(app);
    size_t last = app->progress.count - 1;
    if(key == InputKeyBack) {
        app->screen = WmOptions;
    } else if(key == InputKeyOk) {
        app->filter = WmAll;
        show_card(app, app->jump);
    } else if(key == InputKeyLeft || key == InputKeyDown) {
        if(!app->jump)
            app->jump = last;
        else
            app->jump = app->jump < step ? 0 : app->jump - step;
    } else {
        if(app->jump == last)
            app->jump = 0;
        else
            app->jump = app->jump + step > last ? last : app->jump + step;
    }
}

static bool handle(App* app, const InputEvent* event) {
    app->feedback = WmNew;
    const InputKey key = event->key;
    bool hold = event->type == InputTypeLong;
    if(hold && key == InputKeyBack) return !save(app);
    if(hold && key != InputKeyOk) return true;
    if(event->type == InputTypeRepeat) {
        bool vertical = key == InputKeyUp || key == InputKeyDown;
        bool horizontal = key == InputKeyLeft || key == InputKeyRight;
        bool list = app->screen == WmLibrary || app->screen == WmOptions;
        bool study = app->screen == WmQuestion || app->screen == WmAnswer;
        if(!((vertical && (list || app->screen == WmJump)) ||
             (horizontal && (study || app->screen == WmJump))))
            return true;
    }

    switch(app->screen) {
    case WmLibrary:
        if(key == InputKeyBack) return false;
        if(key == InputKeyRight) app->screen = WmImport;
        if(key == InputKeyLeft && app->lists > COUNT_OF(builtin)) {
            app->selected = app->selected < COUNT_OF(builtin) ? COUNT_OF(builtin) : 0;
        }
        if(key == InputKeyUp || key == InputKeyDown)
            move(&app->selected, app->lists, key == InputKeyDown);
        if(key == InputKeyOk) {
            if(hold)
                refresh(app);
            else
                open_selected(app);
        }
        break;
    case WmImport:
        if(key == InputKeyOk) refresh(app);
        if(key == InputKeyBack || key == InputKeyLeft) app->screen = WmLibrary;
        break;
    case WmJump:
        if(!hold) jump(app, key);
        break;
    case WmLoading:
        if(key == InputKeyBack) library(app);
        break;
    case WmNotice:
        if(key != InputKeyBack && key != InputKeyOk) break;
        if(app->save_failed) {
            if(key == InputKeyOk && !save(app)) break;
            app->save_failed = false;
            app->progress.dirty = false;
        }
        if(app->after_notice == WmLibrary) {
            if(save(app)) library(app);
        } else {
            app->screen = app->after_notice;
        }
        break;
    case WmQuestion:
    case WmAnswer:
        if(key == InputKeyBack) {
            if(save(app)) library(app);
        } else if(key == InputKeyOk && hold) {
            app->before_options = app->screen;
            app->screen = WmOptions;
            app->option = app->filter == WmAgain ? 1 : app->filter == WmNew ? 2 : 0;
        } else if(key == InputKeyOk) {
            if(++app->page >= app->pages) {
                app->screen = app->screen == WmQuestion ? WmAnswer : WmQuestion;
                app->page = 0;
                app->pages =
                    wm_pages(app->screen == WmAnswer ? app->entry.meaning : app->entry.word);
            }
        } else if(key == InputKeyLeft || key == InputKeyRight) {
            advance(app, key == InputKeyRight, WmAll);
        } else if(key == InputKeyUp || key == InputKeyDown) {
            advance(app, true, key == InputKeyUp ? WmKnown : WmAgain);
        }
        break;
    case WmOptions:
        if(key == InputKeyBack) app->screen = app->before_options;
        if(key == InputKeyUp || key == InputKeyDown)
            move(&app->option, COUNT_OF(options), key == InputKeyDown);
        if(key == InputKeyOk && !hold) choose_mode(app);
        break;
    case WmConfirm:
        if(key == InputKeyBack) app->screen = WmOptions;
        if(key == InputKeyOk && hold) {
            wm_progress_clear(&app->progress);
            app->filter = WmAll;
            show_card(app, 0);
        }
        break;
    }
    return true;
}

static void prepare_list(App* app, WmFrame* f) {
    WmProgress* p = &app->progress;
    bool menu = app->screen == WmLibrary;
    size_t index = menu ? app->selected : app->option;
    size_t count = menu ? app->lists : COUNT_OF(options);
    size_t start = index < 2 ? 0 : index - 1;
    if(start + 3 > count) start = count - 3;
    f->selected = index - start;
    if(count > 3) f->scroll = 1 + 38 * index / (count - 1);
    if(menu) {
        snprintf(f->right, sizeof(f->right), "%u/%u", (unsigned)(index + 1), (unsigned)count);
    } else {
        snprintf(f->title, sizeof(f->title), "Known   %lu", (unsigned long)p->known);
        snprintf(f->right, sizeof(f->right), "Again   %lu", (unsigned long)p->again);
    }
    for(size_t i = 0; i < 3; i++) {
        size_t n = start + i;
        const char* label;
        char name[NAME_BYTES];
        if(menu) {
            if(n < COUNT_OF(builtin)) {
                label = builtin[n].name;
            } else {
                strlcpy(name, app->custom[n - COUNT_OF(builtin)], sizeof(name));
                *strrchr(name, '.') = '\0';
                label = name;
            }
            if(app->counts[n]) {
                snprintf(f->badge[i], sizeof(f->badge[i]), "%u", (unsigned)app->counts[n]);
            } else {
                strlcpy(
                    f->badge[i],
                    n < COUNT_OF(builtin) ? builtin[n].title : "SD",
                    sizeof(f->badge[i]));
            }
        } else {
            label = options[n];
            if(n < 3) {
                WmMark filter = n == 0 ? WmAll : (n == 1 ? WmAgain : WmNew);
                snprintf(f->badge[i], sizeof(f->badge[i]), "%u", (unsigned)wm_total(p, filter));
            }
        }
        wm_label(app->font, &f->rows[i], label, 10);
    }
}

static void prepare_card(App* app, WmFrame* f) {
    bool answer = app->screen == WmAnswer;
    if(answer || (app->pages == 1 && strlen(app->entry.word) > WM_COLUMNS)) {
        const char* word = app->entry.word;
        if(strlen(word) < sizeof(f->title)) {
            const char* s = word;
            while(*s && (uint8_t)*s < 0x80)
                ++s;
            if(!*s) strlcpy(f->ascii_word, word, sizeof(f->ascii_word));
        }
    }
    if(answer) {
        wm_label(app->font, &f->rows[0], app->entry.word, WM_COLUMNS);
    } else {
        const char* title = app->selected < COUNT_OF(builtin) ? builtin[app->selected].title :
                                                                "SD";
        if(app->filter == WmAgain) title = "Review";
        if(app->filter == WmNew) title = "Unseen";
        WmMark mark = wm_get_mark(&app->progress, app->index);
        const char* status = mark == WmAgain ? "Again" : mark == WmKnown ? "Known" : "";
        if(app->filter == WmAll)
            snprintf(f->title, sizeof(f->title), "%s   %s", title, status);
        else
            snprintf(
                f->title,
                sizeof(f->title),
                "%s  %u",
                title,
                (unsigned)wm_total(&app->progress, app->filter));
        if(app->feedback != WmNew) {
            snprintf(
                f->message,
                sizeof(f->message),
                "%s   %u",
                app->feedback == WmKnown ? "Known" : "Again",
                (unsigned)wm_total(&app->progress, app->feedback));
        }
        snprintf(
            f->right,
            sizeof(f->right),
            "%u/%u",
            (unsigned)(app->index + 1),
            (unsigned)app->progress.count);
        f->progress = 128 * (app->index + 1) / app->progress.count;
    }
    wm_page(app->font, &f->rows[1], answer ? app->entry.meaning : app->entry.word, app->page);
    if(app->pages > 1)
        snprintf(
            f->action,
            sizeof(f->action),
            "OK  %u/%u",
            (unsigned)(app->page + 1),
            (unsigned)app->pages);
    else
        strlcpy(f->action, answer ? "OK  Hide" : "OK  Show", sizeof(f->action));
}

static void redraw(App* app) {
    WmFrame* f = &app->pending;
    memset(f, 0, sizeof(*f));
    f->screen = app->screen;
    switch(f->screen) {
    case WmLibrary:
    case WmOptions:
        prepare_list(app, f);
        break;
    case WmImport:
        break;
    case WmJump: {
        WmEntry preview;
        strlcpy(f->title, "Jump  to", sizeof(f->title));
        snprintf(
            f->right,
            sizeof(f->right),
            "%u/%u",
            (unsigned)app->jump + 1,
            (unsigned)app->progress.count);
        snprintf(
            f->message, sizeof(f->message), "L/R   1       U/D   %u", (unsigned)jump_step(app));
        if(wm_deck_read(app->deck, app->jump, &preview))
            wm_label(app->font, &f->rows[0], preview.word, WM_COLUMNS);
        else
            strlcpy(f->message, "Read error", sizeof(f->message));
        break;
    }
    case WmLoading: {
        unsigned percent = wm_deck_percent(app->deck);
        f->progress = percent * 110 / 100;
        snprintf(f->right, sizeof(f->right), "%u%%", percent);
        break;
    }
    case WmQuestion:
    case WmAnswer:
        prepare_card(app, f);
        break;
    case WmNotice:
        strlcpy(f->title, app->notice, sizeof(f->title));
        strlcpy(f->message, app->detail, sizeof(f->message));
        strlcpy(f->action, "OK", sizeof(f->action));
        break;
    case WmConfirm:
        strlcpy(f->title, "Reset  progress?", sizeof(f->title));
        strlcpy(f->message, "Back  cancels", sizeof(f->message));
        strlcpy(f->action, "Hold  OK", sizeof(f->action));
        break;
    }
    if(!wm_font_ok(app->font)) {
        f->screen = WmNotice;
        strlcpy(f->title, "Font unavailable", sizeof(f->title));
        strlcpy(f->message, "Reinstall Word Memo", sizeof(f->message));
        strlcpy(f->action, "Back", sizeof(f->action));
    }

    /* All storage I/O and layout are complete before taking the GUI lock. */
    furi_mutex_acquire(app->frame_lock, FuriWaitForever);
    app->published = *f;
    furi_mutex_release(app->frame_lock);
    view_port_update(app->port);
}

static void draw(Canvas* canvas, void* context) {
    App* app = context;
    furi_mutex_acquire(app->frame_lock, FuriWaitForever);
    wm_draw(canvas, &app->published);
    furi_mutex_release(app->frame_lock);
}

static void input(InputEvent* event, void* context) {
    if(event->type == InputTypeShort || event->type == InputTypeLong ||
       event->type == InputTypeRepeat) {
        furi_message_queue_put(context, event, 0);
    }
}

int32_t word_memo_app(void* arg) {
    UNUSED(arg);
    App* app = calloc(1, sizeof(App));
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->deck = wm_deck_alloc(app->storage);
    app->font = wm_font_open(app->storage);
    app->port = view_port_alloc();
    app->queue = furi_message_queue_alloc(12, sizeof(InputEvent));
    app->frame_lock = furi_mutex_alloc(FuriMutexTypeNormal);
    view_port_draw_callback_set(app->port, draw, app);
    view_port_input_callback_set(app->port, input, app->queue);
    refresh(app);
    gui_add_view_port(app->gui, app->port, GuiLayerFullscreen);
    redraw(app);

    while(true) {
        InputEvent event;
        bool loading = app->screen == WmLoading && wm_font_ok(app->font);
        uint32_t timeout = FuriWaitForever;
        if(loading)
            timeout = 0;
        else if(app->feedback != WmNew)
            timeout = furi_ms_to_ticks(650);
        else if(app->progress.dirty && !app->save_failed)
            timeout = furi_ms_to_ticks(SAVE_DELAY_MS);
        if(furi_message_queue_get(app->queue, &event, timeout) == FuriStatusOk) {
            if(!wm_font_ok(app->font)) {
                if(event.key == InputKeyBack) {
                    wm_progress_save(&app->progress, app->storage);
                    break;
                }
                continue;
            }
            if(!handle(app, &event)) break;
            redraw(app);
        } else if(loading) {
            if(scan(app)) redraw(app);
        } else if(app->feedback != WmNew) {
            app->feedback = WmNew;
            redraw(app);
        } else if(!save(app)) {
            redraw(app);
        }
    }

    view_port_enabled_set(app->port, false);
    gui_remove_view_port(app->gui, app->port);
    view_port_free(app->port);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->frame_lock);
    wm_font_free(app->font);
    wm_deck_free(app->deck);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}

#include <furi.h>

#include <stdio.h>
#include <string.h>

#include <gui/elements.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>
#include <storage/storage.h>
#include <toolbox/stream/file_stream.h>
#include <toolbox/stream/stream.h>

#include "word_memo_zh_font.h"

#define WORD_MEMO_WORD_LEN    64U
#define WORD_MEMO_MEANING_LEN 96U
#define WORD_MEMO_LINE_LEN    256U
#define WORD_MEMO_QUEUE_SIZE  8U
#define WORD_MEMO_WORD_MAX_PX 120U
#define WORD_MEMO_INDEX_BATCH  64U

typedef struct {
    char word[WORD_MEMO_WORD_LEN];
    char meaning[WORD_MEMO_MEANING_LEN];
} WordMemoEntry;

typedef struct {
    const char* id;
    const char* title;
    const char* asset_path;
    size_t size_hint;
} WordMemoDictionary;

typedef enum {
    WordMemoScreenMenu,
    WordMemoScreenStudy,
} WordMemoScreen;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* event_queue;
    Storage* storage;
    Stream* dict_stream;
    FuriString* line;
    uint32_t* line_offsets;
    size_t line_count;
    size_t current_index;
    size_t known_count;
    size_t again_count;
    bool reveal_answer;
    WordMemoScreen screen;
    size_t menu_index;
    const WordMemoDictionary* active_dictionary;
    WordMemoEntry current_entry;
    size_t index_capacity;
    size_t index_file_pos;
    bool index_complete;
} WordMemoApp;

static const WordMemoDictionary word_memo_dictionaries[] = {
    {"cet6", "CET-6", APP_ASSETS_PATH("dicts/cet6.txt"), 2973U},
    {"kaoyan", "Kaoyan", APP_ASSETS_PATH("dicts/kaoyan.txt"), 5057U},
    {"ielts", "IELTS", APP_ASSETS_PATH("dicts/ielts.txt"), 5275U},
};

static void word_memo_copy_text(char* destination, size_t destination_size, const char* source) {
    if(destination_size == 0) return;

    if(source == NULL) {
        destination[0] = '\0';
        return;
    }

    snprintf(destination, destination_size, "%s", source);
}

static bool word_memo_is_ascii_space(char c) {
    return (c == ' ') || (c == '\t') || (c == '\n') || (c == '\r');
}

static void word_memo_trim(char* text) {
    size_t start = 0;
    size_t end = strlen(text);

    while(text[start] != '\0' && word_memo_is_ascii_space(text[start])) {
        start++;
    }

    while(end > start && word_memo_is_ascii_space(text[end - 1])) {
        end--;
    }

    if(start > 0) {
        memmove(text, text + start, end - start);
    }

    text[end - start] = '\0';
}

static bool word_memo_parse_line(WordMemoEntry* entry, char* line_buffer) {
    char* separator = strchr(line_buffer, '|');
    char* word = line_buffer;
    char* meaning = NULL;

    if(separator == NULL) return false;

    *separator = '\0';
    meaning = separator + 1;

    word_memo_trim(word);
    word_memo_trim(meaning);

    if((word[0] == '\0') || (meaning[0] == '\0')) return false;

    word_memo_copy_text(entry->word, sizeof(entry->word), word);
    word_memo_copy_text(entry->meaning, sizeof(entry->meaning), meaning);
    return true;
}

static void word_memo_fit_text(
    Canvas* canvas,
    char* destination,
    size_t destination_size,
    const char* source,
    size_t max_width) {
    word_memo_copy_text(destination, destination_size, source);

    if(canvas_string_width(canvas, destination) <= max_width) return;

    size_t length = strlen(destination);
    while(length > 3) {
        length--;
        destination[length] = '\0';
        if(canvas_string_width(canvas, destination) + canvas_string_width(canvas, "...") <=
           max_width) {
            word_memo_copy_text(destination + length, destination_size - length, "...");
            return;
        }
    }

    word_memo_copy_text(destination, destination_size, "...");
}

static bool word_memo_prepare_line(FuriString* line) {
    furi_string_replace_all(line, "\r", "");
    furi_string_trim(line);

    if(furi_string_size(line) == 0) return false;
    if(furi_string_start_with(line, "#")) return false;

    return true;
}

static void word_memo_close_dictionary(WordMemoApp* app) {
    if(app->dict_stream) {
        file_stream_close(app->dict_stream);
    }

    if(app->line_offsets) {
        free(app->line_offsets);
        app->line_offsets = NULL;
    }

    app->active_dictionary = NULL;
    app->line_count = 0;
    app->index_capacity = 0;
    app->index_file_pos = 0;
    app->index_complete = true;
    app->current_index = 0;
    app->known_count = 0;
    app->again_count = 0;
    app->reveal_answer = false;
    app->current_entry.word[0] = '\0';
    app->current_entry.meaning[0] = '\0';
}

static bool word_memo_load_entry(WordMemoApp* app, size_t index) {
    if((app->active_dictionary == NULL) || (index >= app->line_count)) return false;

    if(!stream_seek(app->dict_stream, (int32_t)app->line_offsets[index], StreamOffsetFromStart)) {
        return false;
    }

    if(!stream_read_line(app->dict_stream, app->line) && !stream_eof(app->dict_stream)) {
        return false;
    }

    if(!word_memo_prepare_line(app->line)) return false;

    char line_buffer[WORD_MEMO_LINE_LEN];
    word_memo_copy_text(line_buffer, sizeof(line_buffer), furi_string_get_cstr(app->line));
    if(!word_memo_parse_line(&app->current_entry, line_buffer)) return false;

    app->current_index = index;
    return true;
}

static bool word_memo_index_batch(WordMemoApp* app, size_t max_lines) {
    if(app->index_complete) return false;

    stream_seek(app->dict_stream, (int32_t)app->index_file_pos, StreamOffsetFromStart);

    size_t scanned = 0;
    while(!stream_eof(app->dict_stream) && (scanned < max_lines)) {
        const size_t line_start = stream_tell(app->dict_stream);
        const bool read_ok = stream_read_line(app->dict_stream, app->line);

        if((!read_ok) && (stream_tell(app->dict_stream) == line_start)) {
            break;
        }

        scanned++;

        if(word_memo_prepare_line(app->line)) {
            if(app->line_count >= app->index_capacity) {
                size_t new_capacity = app->index_capacity + 256;
                uint32_t* new_offsets =
                    realloc(app->line_offsets, new_capacity * sizeof(uint32_t));
                if(new_offsets == NULL) {
                    app->index_complete = true;
                    return false;
                }
                app->line_offsets = new_offsets;
                app->index_capacity = new_capacity;
            }
            app->line_offsets[app->line_count++] = (uint32_t)line_start;
        }
    }

    app->index_file_pos = stream_tell(app->dict_stream);

    if(stream_eof(app->dict_stream) || (scanned == 0)) {
        app->index_complete = true;
    }

    return !app->index_complete;
}

static bool word_memo_index_dictionary(WordMemoApp* app, const WordMemoDictionary* dictionary) {
    if(!file_stream_open(
           app->dict_stream, dictionary->asset_path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        return false;
    }

    size_t capacity = (dictionary->size_hint > 0) ? (dictionary->size_hint + 64) : 256;
    app->line_offsets = malloc(capacity * sizeof(uint32_t));
    if(app->line_offsets == NULL) {
        file_stream_close(app->dict_stream);
        return false;
    }

    app->active_dictionary = dictionary;
    app->index_capacity = capacity;
    app->line_count = 0;
    app->index_file_pos = 0;
    app->index_complete = false;
    app->current_index = 0;
    app->known_count = 0;
    app->again_count = 0;
    app->reveal_answer = false;

    word_memo_index_batch(app, WORD_MEMO_INDEX_BATCH);

    if((app->line_count == 0) || !word_memo_load_entry(app, 0)) {
        word_memo_close_dictionary(app);
        return false;
    }

    return true;
}

static bool word_memo_activate_dictionary(WordMemoApp* app, size_t dictionary_index) {
    if(dictionary_index >= COUNT_OF(word_memo_dictionaries)) return false;

    word_memo_close_dictionary(app);
    return word_memo_index_dictionary(app, &word_memo_dictionaries[dictionary_index]);
}

static void word_memo_next_word(WordMemoApp* app) {
    if(app->line_count == 0) return;

    size_t next_index = app->current_index + 1;
    if(next_index >= app->line_count) {
        if(!app->index_complete) return;
        next_index = 0;
    }

    if(word_memo_load_entry(app, next_index)) {
        app->reveal_answer = false;
    }
}

static void word_memo_previous_word(WordMemoApp* app) {
    if(app->line_count == 0) return;

    size_t previous_index;
    if(app->current_index == 0) {
        if(!app->index_complete) return;
        previous_index = app->line_count - 1;
    } else {
        previous_index = app->current_index - 1;
    }

    if(word_memo_load_entry(app, previous_index)) {
        app->reveal_answer = false;
    }
}

static void word_memo_mark_known(WordMemoApp* app) {
    app->known_count++;
    word_memo_next_word(app);
}

static void word_memo_mark_again(WordMemoApp* app) {
    app->again_count++;
    word_memo_next_word(app);
}

static bool word_memo_has_cjk(const char* text) {
    for(const char* p = text; *p != '\0'; p++) {
        if(((uint8_t)*p) >= 0x80) return true;
    }
    return false;
}

static void word_memo_draw_meaning(Canvas* canvas, const char* meaning) {
    if(word_memo_has_cjk(meaning)) {
        char meaning_zh[WORD_MEMO_MEANING_LEN];
        word_memo_copy_text(meaning_zh, sizeof(meaning_zh), meaning);
        word_memo_zh_truncate(meaning_zh, 108U);
        word_memo_zh_draw_centered(canvas, 64, 35, meaning_zh);
        return;
    }

    char meaning_line[WORD_MEMO_MEANING_LEN + 4];
    canvas_set_font(canvas, FontSecondary);
    word_memo_fit_text(canvas, meaning_line, sizeof(meaning_line), meaning, 108U);
    elements_text_box(canvas, 8, 35, 112, 12, AlignCenter, AlignTop, meaning_line, true);
}

static void word_memo_draw_menu(Canvas* canvas, const WordMemoApp* app) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 9, AlignCenter, AlignBottom, "Word Lists");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 19, AlignCenter, AlignBottom, "CET-6 / Kaoyan / IELTS");
    canvas_draw_line(canvas, 0, 22, 127, 22);

    for(size_t i = 0; i < COUNT_OF(word_memo_dictionaries); i++) {
        const WordMemoDictionary* dictionary = &word_memo_dictionaries[i];
        const int32_t y = 34 + (int32_t)(i * 10);
        char count_label[16];

        snprintf(count_label, sizeof(count_label), "%lu", (unsigned long)dictionary->size_hint);

        canvas_set_font(canvas, (i == app->menu_index) ? FontPrimary : FontSecondary);
        canvas_draw_str(canvas, 6, y, (i == app->menu_index) ? ">" : " ");
        canvas_draw_str(canvas, 16, y, dictionary->title);
        canvas_draw_str_aligned(canvas, 122, y, AlignRight, AlignBottom, count_label);
    }

    elements_button_left(canvas, "Exit");
    elements_button_center(canvas, "Open");
}

static void word_memo_draw_study(Canvas* canvas, const WordMemoApp* app) {
    if((app->active_dictionary == NULL) || (app->line_count == 0)) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignBottom, "No dictionary");
        elements_button_left(canvas, "Back");
        return;
    }

    char header_right[24];
    char word_line[WORD_MEMO_WORD_LEN + 4];

    elements_button_up(canvas, "Known");
    elements_button_down(canvas, "Again");

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 8, app->active_dictionary->title);
    if(app->index_complete) {
        snprintf(
            header_right,
            sizeof(header_right),
            "%lu/%lu",
            (unsigned long)(app->current_index + 1),
            (unsigned long)app->line_count);
    } else {
        snprintf(
            header_right,
            sizeof(header_right),
            "%lu/%lu..",
            (unsigned long)(app->current_index + 1),
            (unsigned long)app->active_dictionary->size_hint);
    }
    canvas_draw_str_aligned(canvas, 126, 8, AlignRight, AlignBottom, header_right);
    canvas_draw_line(canvas, 0, 14, 127, 14);

    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, app->current_entry.word) > WORD_MEMO_WORD_MAX_PX - 12) {
        canvas_set_font(canvas, FontSecondary);
    }
    word_memo_fit_text(
        canvas, word_line, sizeof(word_line), app->current_entry.word, WORD_MEMO_WORD_MAX_PX);
    canvas_draw_str_aligned(canvas, 64, 25, AlignCenter, AlignCenter, word_line);

    elements_slightly_rounded_frame(canvas, 4, 31, 120, 20);
    if(app->reveal_answer) {
        word_memo_draw_meaning(canvas, app->current_entry.meaning);
        elements_button_left(canvas, "Prev");
        elements_button_center(canvas, "Hide");
        elements_button_right(canvas, "Next");
    } else {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 44, AlignCenter, AlignCenter, "Press OK");
        elements_button_left(canvas, "Prev");
        elements_button_center(canvas, "Show");
        elements_button_right(canvas, "Next");
    }
}

static void word_memo_draw_callback(Canvas* canvas, void* context) {
    furi_assert(context);
    WordMemoApp* app = context;

    canvas_clear(canvas);

    if(app->screen == WordMemoScreenMenu) {
        word_memo_draw_menu(canvas, app);
    } else {
        word_memo_draw_study(canvas, app);
    }
}

static void word_memo_input_callback(InputEvent* input_event, void* context) {
    furi_assert(context);
    FuriMessageQueue* event_queue = context;
    furi_message_queue_put(event_queue, input_event, FuriWaitForever);
}

static bool word_memo_handle_menu_input(
    WordMemoApp* app,
    const InputEvent* event,
    bool* running) {
    switch(event->key) {
    case InputKeyBack:
        if((event->type == InputTypeShort) || (event->type == InputTypeLong)) {
            *running = false;
            return true;
        }
        break;
    case InputKeyUp:
        if((event->type == InputTypeShort) || (event->type == InputTypeRepeat)) {
            app->menu_index =
                (app->menu_index == 0) ? (COUNT_OF(word_memo_dictionaries) - 1) :
                                         (app->menu_index - 1);
            return true;
        }
        break;
    case InputKeyDown:
        if((event->type == InputTypeShort) || (event->type == InputTypeRepeat)) {
            app->menu_index = (app->menu_index + 1) % COUNT_OF(word_memo_dictionaries);
            return true;
        }
        break;
    case InputKeyOk:
        if(event->type == InputTypeShort) {
            if(word_memo_activate_dictionary(app, app->menu_index)) {
                app->screen = WordMemoScreenStudy;
            }
            return true;
        }
        break;
    default:
        break;
    }

    return false;
}

static bool word_memo_handle_study_input(
    WordMemoApp* app,
    const InputEvent* event,
    bool* running) {
    switch(event->key) {
    case InputKeyBack:
        if(event->type == InputTypeShort) {
            word_memo_close_dictionary(app);
            app->screen = WordMemoScreenMenu;
            return true;
        }
        if(event->type == InputTypeLong) {
            *running = false;
            return true;
        }
        break;
    case InputKeyOk:
        if(event->type == InputTypeShort) {
            app->reveal_answer = !app->reveal_answer;
            return true;
        }
        break;
    case InputKeyLeft:
        if((event->type == InputTypeShort) || (event->type == InputTypeRepeat)) {
            word_memo_previous_word(app);
            return true;
        }
        break;
    case InputKeyRight:
        if((event->type == InputTypeShort) || (event->type == InputTypeRepeat)) {
            word_memo_next_word(app);
            return true;
        }
        break;
    case InputKeyUp:
        if(event->type == InputTypeShort) {
            word_memo_mark_known(app);
            return true;
        }
        break;
    case InputKeyDown:
        if(event->type == InputTypeShort) {
            word_memo_mark_again(app);
            return true;
        }
        break;
    default:
        break;
    }

    return false;
}

static bool word_memo_handle_input(WordMemoApp* app, const InputEvent* event, bool* running) {
    if(app->screen == WordMemoScreenMenu) {
        return word_memo_handle_menu_input(app, event, running);
    }

    return word_memo_handle_study_input(app, event, running);
}

static WordMemoApp* word_memo_app_alloc(void) {
    WordMemoApp* app = malloc(sizeof(WordMemoApp));
    furi_check(app);

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->view_port = view_port_alloc();
    app->event_queue = furi_message_queue_alloc(WORD_MEMO_QUEUE_SIZE, sizeof(InputEvent));
    app->dict_stream = file_stream_alloc(app->storage);
    app->line = furi_string_alloc();
    app->line_offsets = NULL;
    app->line_count = 0;
    app->index_capacity = 0;
    app->index_file_pos = 0;
    app->index_complete = true;
    app->current_index = 0;
    app->known_count = 0;
    app->again_count = 0;
    app->reveal_answer = false;
    app->screen = WordMemoScreenMenu;
    app->menu_index = 0;
    app->active_dictionary = NULL;
    app->current_entry.word[0] = '\0';
    app->current_entry.meaning[0] = '\0';

    furi_check(app->view_port);
    furi_check(app->event_queue);
    furi_check(app->dict_stream);
    furi_check(app->line);

    view_port_draw_callback_set(app->view_port, word_memo_draw_callback, app);
    view_port_input_callback_set(app->view_port, word_memo_input_callback, app->event_queue);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    return app;
}

static void word_memo_app_free(WordMemoApp* app) {
    word_memo_close_dictionary(app);
    stream_free(app->dict_stream);
    furi_string_free(app->line);
    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_message_queue_free(app->event_queue);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
}

static int32_t word_memo_app_run(WordMemoApp* app) {
    bool running = true;
    InputEvent event;

    view_port_update(app->view_port);

    while(running) {
        const uint32_t timeout = app->index_complete ? FuriWaitForever : 1;
        FuriStatus status = furi_message_queue_get(app->event_queue, &event, timeout);

        if(status == FuriStatusOk) {
            if(word_memo_handle_input(app, &event, &running)) {
                view_port_update(app->view_port);
            }
        }

        if(!app->index_complete) {
            const size_t old_count = app->line_count;
            word_memo_index_batch(app, WORD_MEMO_INDEX_BATCH);
            if(app->line_count != old_count || app->index_complete) {
                view_port_update(app->view_port);
            }
        }
    }

    return 0;
}

int32_t word_memo_app(void* arg) {
    UNUSED(arg);

    WordMemoApp* app = word_memo_app_alloc();
    int32_t result = word_memo_app_run(app);
    word_memo_app_free(app);

    return result;
}

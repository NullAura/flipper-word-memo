#include "wm_progress.h"

#include <stdio.h>
#include <string.h>

/* Versioned SD format. Only the occupied bytes in marks[] are serialized. */
typedef struct {
    uint32_t version;
    uint32_t fingerprint;
    uint32_t count;
    uint32_t cursor;
    uint32_t checksum;
} ProgressHeader;

static uint32_t hash_update(uint32_t value, const void* data, size_t n) {
    const uint8_t* p = data;
    while(n--)
        value = (value ^ *p++) * 16777619U;
    return value;
}

static uint32_t hash_bytes(const void* data, size_t n) {
    return hash_update(2166136261U, data, n);
}

static size_t mark_bytes(const WmProgress* p) {
    return (p->count + 3) / 4;
}

WmMark wm_get_mark(const WmProgress* p, size_t i) {
    return (p->marks[i / 4] >> ((i % 4) * 2)) & 3U;
}

void wm_set_mark(WmProgress* p, size_t i, WmMark mark) {
    WmMark old = wm_get_mark(p, i);
    if(old == mark) return;
    unsigned shift = (i % 4) * 2;
    p->marks[i / 4] ^= (old ^ mark) << shift;
    if(old == WmKnown) p->known--;
    if(old == WmAgain) p->again--;
    if(mark == WmKnown) p->known++;
    if(mark == WmAgain) p->again++;
    p->dirty = true;
}

size_t wm_total(const WmProgress* p, WmMark filter) {
    if(filter == WmKnown) return p->known;
    if(filter == WmAgain) return p->again;
    if(filter == WmNew) return p->count - p->known - p->again;
    return p->count;
}

size_t wm_step(const WmProgress* p, size_t i, WmMark filter, bool forward) {
    if(!wm_total(p, filter)) return p->count;
    do {
        if(forward) {
            i = (i + 1 == p->count) ? 0 : i + 1;
        } else {
            i = i ? i - 1 : p->count - 1;
        }
    } while(filter != WmAll && wm_get_mark(p, i) != filter);
    return i;
}

void wm_progress_clear(WmProgress* p) {
    p->cursor = p->known = p->again = 0;
    memset(p->marks, 0, sizeof(p->marks));
    p->dirty = true;
}

typedef enum {
    ProgressMissing,
    ProgressValid,
    ProgressError,
} ProgressStatus;

#define OLD_CET6_COUNT 2973U
#define OLD_CET6_FP    0xb35a00c4U
#define CET6_PATH      APP_ASSETS_PATH("dicts/cet6.txt")

static void progress_path(char* out, size_t size, const char* deck_path, uint32_t fingerprint) {
    snprintf(
        out,
        size,
        APP_DATA_PATH("progress/%08lx-%08lx.bin"),
        (unsigned long)hash_bytes(deck_path, strlen(deck_path)),
        (unsigned long)fingerprint);
}

static ProgressStatus read_progress(
    Storage* storage,
    const char* path,
    uint32_t fingerprint,
    uint32_t count,
    uint8_t* marks,
    uint32_t* cursor) {
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING);
    bool absent = !ok && storage_file_get_error(file) == FSE_NOT_EXIST;
    ProgressHeader h;
    size_t n = (count + 3) / 4;
    ok = ok && storage_file_size(file) == sizeof(h) + n &&
         storage_file_read(file, &h, sizeof(h)) == sizeof(h) && h.version == 1 &&
         h.fingerprint == fingerprint && h.count == count && h.cursor < count &&
         storage_file_read(file, marks, n) == n &&
         h.checksum == (hash_bytes(marks, n) ^ h.cursor);
    ok = storage_file_close(file) && ok;
    storage_file_free(file);
    if(absent) return ProgressMissing;
    if(!ok) return ProgressError;
    for(size_t i = 0; i < count; i++) {
        if(((marks[i / 4] >> (2 * (i % 4))) & 3U) == WmAll) return ProgressError;
    }
    *cursor = h.cursor;
    return ProgressValid;
}

/* Stream the old-index -> new-position table. Its header binds both versions
 * of the dictionary, so replacing/reordering a TXT cannot misapply marks. */
static bool remap(
    WmProgress* p,
    Storage* storage,
    const uint8_t* old,
    uint32_t cursor) {
    File* file = storage_file_alloc(storage);
    uint32_t header[6];
    uint16_t positions[128];
    bool ok = storage_file_open(file, APP_ASSETS_PATH("cet6.map"), FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_size(file) == sizeof(header) + OLD_CET6_COUNT * sizeof(uint16_t) &&
              storage_file_read(file, header, sizeof(header)) == sizeof(header) &&
              memcmp(header, "C6M1", 4) == 0 && header[1] == OLD_CET6_FP &&
              header[2] == OLD_CET6_COUNT && header[3] == p->fingerprint && header[4] == p->count;
    uint32_t sum = 2166136261U;
    size_t i = 0;
    bool resumed = false;
    while(ok && i < OLD_CET6_COUNT) {
        size_t bytes = (OLD_CET6_COUNT - i) * sizeof(uint16_t);
        if(bytes > sizeof(positions)) bytes = sizeof(positions);
        ok = storage_file_read(file, positions, bytes) == bytes;
        if(!ok) break;
        sum = hash_update(sum, positions, bytes);
        for(size_t j = 0; j < bytes / sizeof(uint16_t); j++, i++) {
            if(!positions[j]) continue;
            if(positions[j] > p->count) {
                ok = false;
                break;
            }
            size_t index = positions[j] - 1;
            WmMark mark = (old[i / 4] >> (2 * (i % 4))) & 3U;
            if(mark != WmNew) wm_set_mark(p, index, mark);
            /* Resume on the same word, or the next surviving old word.
             * If the whole tail was removed, keep the last surviving word. */
            if(!resumed) {
                p->cursor = index;
                if(i >= cursor) resumed = true;
            }
        }
    }
    ok = storage_file_close(file) && ok && sum == header[5];
    storage_file_free(file);
    return ok;
}

static ProgressStatus inherit_cet6(WmProgress* p, Storage* storage, const char* deck_path) {
    bool bundled = !strcmp(deck_path, CET6_PATH);
    if(!bundled &&
       (strcmp(deck_path, APP_DATA_PATH("dicts/CET6-v21.txt")) ||
        p->fingerprint != OLD_CET6_FP || p->count != OLD_CET6_COUNT)) {
        return ProgressMissing;
    }

    /* Reuse the spare tail of the marks buffer instead of allocating a second
     * progress struct or putting a large temporary array on the FAP stack. */
    size_t n = (OLD_CET6_COUNT + 3) / 4;
    if(mark_bytes(p) + n > sizeof(p->marks)) return ProgressError;
    uint8_t* old = p->marks + sizeof(p->marks) - n;
    char path[sizeof(p->path)];
    progress_path(path, sizeof(path), CET6_PATH, OLD_CET6_FP);
    uint32_t cursor;
    ProgressStatus status =
        read_progress(storage, path, OLD_CET6_FP, OLD_CET6_COUNT, old, &cursor);
    if(status != ProgressValid) return status;
    if(bundled) {
        if(!remap(p, storage, old, cursor)) return ProgressError;
    } else {
        /* Optional copy of the exact v2.1 TXT in the personal lists directory. */
        memcpy(p->marks, old, n);
        p->cursor = cursor;
    }
    memset(old, 0, n);
    p->dirty = true;
    return ProgressValid;
}

bool wm_progress_load(
    WmProgress* p,
    Storage* storage,
    const char* deck_path,
    uint32_t fingerprint,
    size_t count) {
    memset(p, 0, sizeof(*p));
    if(!count || count > WM_DECK_MAX) return false;
    p->count = count;
    p->fingerprint = fingerprint;
    progress_path(p->path, sizeof(p->path), deck_path, fingerprint);
    ProgressStatus status =
        read_progress(storage, p->path, fingerprint, count, p->marks, &p->cursor);
    if(status == ProgressMissing) status = inherit_cet6(p, storage, deck_path);
    if(status == ProgressError) {
        wm_progress_clear(p);
        p->dirty = false;
        return false;
    }
    if(status == ProgressValid) {
        p->known = p->again = 0;
        for(size_t i = 0; i < count; ++i) {
            WmMark mark = wm_get_mark(p, i);
            if(mark == WmKnown) p->known++;
            if(mark == WmAgain) p->again++;
        }
    }
    return true;
}

bool wm_progress_save(WmProgress* p, Storage* storage) {
    if(!p->dirty) return true;
    if(!storage_simply_mkdir(storage, APP_DATA_PATH("progress"))) return false;
    char tmp[72];
    snprintf(tmp, sizeof(tmp), "%s.tmp", p->path);
    File* file = storage_file_alloc(storage);
    size_t n = mark_bytes(p);
    ProgressHeader h = {
        1, p->fingerprint, p->count, p->cursor, hash_bytes(p->marks, n) ^ p->cursor};
    bool ok = storage_file_open(file, tmp, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(file, &h, sizeof(h)) == sizeof(h) &&
              storage_file_write(file, p->marks, n) == n && storage_file_sync(file);
    ok = storage_file_close(file) && ok;
    storage_file_free(file);
    if(ok && storage_common_rename(storage, tmp, p->path) == FSE_OK) {
        p->dirty = false;
        return true;
    }
    storage_simply_remove(storage, tmp);
    return false;
}

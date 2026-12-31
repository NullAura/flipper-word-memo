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

static uint32_t hash_bytes(const void* data, size_t n) {
    const uint8_t* p = data;
    uint32_t value = 2166136261U;
    while(n--)
        value = (value ^ *p++) * 16777619U;
    return value;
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

bool wm_progress_load(
    WmProgress* p,
    Storage* storage,
    const char* deck_path,
    uint32_t fingerprint,
    size_t count) {
    memset(p, 0, sizeof(*p));
    p->count = count;
    p->fingerprint = fingerprint;
    snprintf(
        p->path,
        sizeof(p->path),
        APP_DATA_PATH("progress/%08lx-%08lx.bin"),
        (unsigned long)hash_bytes(deck_path, strlen(deck_path)),
        (unsigned long)fingerprint);

    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, p->path, FSAM_READ, FSOM_OPEN_EXISTING);
    bool absent = !ok && storage_file_get_error(file) == FSE_NOT_EXIST;
    ProgressHeader h;
    size_t n = mark_bytes(p);
    ok = ok && storage_file_size(file) == sizeof(h) + n &&
         storage_file_read(file, &h, sizeof(h)) == sizeof(h) && h.version == 1 &&
         h.fingerprint == fingerprint && h.count == count && h.cursor < count &&
         storage_file_read(file, p->marks, n) == n &&
         h.checksum == (hash_bytes(p->marks, n) ^ h.cursor);
    storage_file_close(file);
    storage_file_free(file);
    if(ok) {
        p->cursor = h.cursor;
        for(size_t i = 0; i < count; ++i) {
            WmMark mark = wm_get_mark(p, i);
            if(mark == WmAll) {
                ok = false;
                break;
            }
            if(mark == WmKnown) p->known++;
            if(mark == WmAgain) p->again++;
        }
    }
    if(!ok) {
        wm_progress_clear(p);
        p->dirty = false;
    }
    return ok || absent;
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

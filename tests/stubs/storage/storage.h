#pragma once

/* Host-only subset of the Flipper storage API. Keep writes inside a temporary cwd. */
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#define APP_ASSETS_PATH(path) "files/" path
#define APP_DATA_PATH(path)   "data/" path

typedef enum { FSAM_READ = 1, FSAM_WRITE } FS_AccessMode;
typedef enum { FSOM_OPEN_EXISTING = 1, FSOM_CREATE_ALWAYS } FS_OpenMode;
typedef enum { FSE_OK, FSE_INTERNAL, FSE_NOT_EXIST } FS_Error;

typedef struct {
    size_t reads;
    size_t seeks;
    size_t opens;
    size_t writes;
    bool fail_open;
    bool fail_read;
    bool fail_seek;
    bool fail_mkdir;
    bool fail_sync;
    bool fail_close;
    bool fail_rename;
    size_t short_read_at;
    size_t short_write_at;
} Storage;

typedef struct {
    Storage* storage;
    FILE* stream;
    DIR* dir;
    bool attempted;
    FS_Error error;
} File;

static inline File* storage_file_alloc(Storage* storage) {
    File* file = calloc(1, sizeof(*file));
    file->storage = storage;
    return file;
}

static inline void storage_file_free(File* file) {
    assert(!file->attempted);
    free(file);
}

static inline bool storage_file_open(
    File* file,
    const char* path,
    FS_AccessMode access,
    FS_OpenMode mode) {
    assert(!file->attempted);
    assert((access == FSAM_READ && mode == FSOM_OPEN_EXISTING) ||
           (access == FSAM_WRITE && mode == FSOM_CREATE_ALWAYS));
    file->attempted = true;
    file->storage->opens++;
    if(file->storage->fail_open) {
        file->error = FSE_INTERNAL;
        return false;
    }
    file->stream = fopen(path, access == FSAM_READ ? "rb" : "wb");
    file->error = file->stream ? FSE_OK : (errno == ENOENT ? FSE_NOT_EXIST : FSE_INTERNAL);
    return file->stream != NULL;
}

static inline bool storage_file_close(File* file) {
    assert(file->attempted);
    file->attempted = false;
    file->storage->opens--;
    bool ok = file->stream && fclose(file->stream) == 0;
    file->stream = NULL;
    return ok && !file->storage->fail_close;
}

static inline uint64_t storage_file_size(File* file) {
    long pos = ftell(file->stream);
    fseek(file->stream, 0, SEEK_END);
    long size = ftell(file->stream);
    fseek(file->stream, pos, SEEK_SET);
    return (uint64_t)size;
}

static inline size_t storage_file_read(File* file, void* data, size_t bytes) {
    Storage* storage = file->storage;
    storage->reads++;
    if(storage->short_read_at == storage->reads && bytes) bytes--;
    return storage->fail_read ? 0 : fread(data, 1, bytes, file->stream);
}

static inline size_t storage_file_write(File* file, const void* data, size_t bytes) {
    Storage* storage = file->storage;
    storage->writes++;
    if(storage->short_write_at == storage->writes && bytes) bytes--;
    return fwrite(data, 1, bytes, file->stream);
}

static inline bool storage_file_sync(File* file) {
    return !file->storage->fail_sync && fflush(file->stream) == 0;
}

static inline bool storage_file_seek(File* file, uint32_t offset, bool absolute) {
    file->storage->seeks++;
    return !file->storage->fail_seek &&
           fseek(file->stream, offset, absolute ? SEEK_SET : SEEK_CUR) == 0;
}

static inline FS_Error storage_file_get_error(File* file) {
    return file->stream && ferror(file->stream) ? FSE_INTERNAL : file->error;
}

#ifdef DT_DIR
#define FSF_DIRECTORY 1
typedef struct { unsigned flags; } FileInfo;

static inline bool storage_dir_open(File* file, const char* path) {
    assert(!file->attempted);
    file->attempted = true;
    file->dir = opendir(path);
    return file->dir != NULL;
}

static inline bool storage_dir_read(File* file, FileInfo* info, char* name, uint16_t n) {
    struct dirent* item = readdir(file->dir);
    if(!item) {
        file->error = FSE_NOT_EXIST;
        return false;
    }
    info->flags = item->d_type == DT_DIR ? FSF_DIRECTORY : 0;
    snprintf(name, n, "%s", item->d_name);
    return true;
}

static inline bool storage_dir_close(File* file) {
    assert(file->attempted);
    file->attempted = false;
    return file->dir && closedir(file->dir) == 0;
}

#endif

static inline bool storage_simply_mkdir(Storage* storage, const char* path) {
    return !storage->fail_mkdir && (mkdir(path, 0700) == 0 || errno == EEXIST);
}

static inline FS_Error storage_common_rename(Storage* storage, const char* from, const char* to) {
    return !storage->fail_rename && rename(from, to) == 0 ? FSE_OK : FSE_INTERNAL;
}

static inline bool storage_simply_remove(Storage* storage, const char* path) {
    (void)storage;
    return remove(path) == 0 || errno == ENOENT;
}

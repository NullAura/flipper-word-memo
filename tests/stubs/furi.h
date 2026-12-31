#pragma once

/* The host harness drives handle/scan directly, without an RTOS or event loop. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))
#define UNUSED(x) ((void)(x))
#define FuriWaitForever UINT32_MAX
#define FuriStatusOk 0

typedef void FuriMessageQueue;
typedef void FuriMutex;

#define furi_record_open(...) NULL
#define furi_record_close(...) ((void)0)
#define furi_ms_to_ticks(ms) (ms)
#define furi_mutex_alloc(...) NULL
#define furi_mutex_acquire(...) ((void)0)
#define furi_mutex_release(...) ((void)0)
#define furi_mutex_free(...) ((void)0)
#define furi_message_queue_alloc(...) NULL
#define furi_message_queue_put(q, e, t) ((void)(q), (void)(e), (void)(t))
#define furi_message_queue_get(q, e, t) ((void)(q), (void)(e), (void)(t), abort(), 1)
#define furi_message_queue_free(...) ((void)0)

#undef strlcpy
#define strlcpy(dst, src, n) host_copy(dst, src, n)
static inline void host_copy(char* dst, const char* src, size_t n) {
    if(!n) return;
    size_t len = strlen(src);
    if(len >= n) len = n - 1;
    memcpy(dst, src, len);
    dst[len] = 0;
}

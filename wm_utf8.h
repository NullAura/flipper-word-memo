#pragma once

#include <stdint.h>

/* Decode one scalar from a NUL-terminated string. Invalid input consumes one
 * byte and returns UINT32_MAX. Never step past the string terminator. */
static inline uint32_t wm_utf8_next(const char** cursor) {
    const uint8_t* p = (const uint8_t*)*cursor;
    uint8_t first = *p++;
    if(!first) return 0;
    (*cursor)++;
    if(first < 0x80) return first;
    if(first < 0xC2 || first > 0xF4) return UINT32_MAX;

    unsigned extra = first < 0xE0 ? 1U : first < 0xF0 ? 2U : 3U;
    uint32_t cp = first & (0x3FU >> extra);
    for(unsigned i = 0; i < extra; i++) {
        if((p[i] & 0xC0) != 0x80) return UINT32_MAX;
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    if((extra == 2 && cp < 0x800) || (extra == 3 && cp < 0x10000) ||
       (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) {
        return UINT32_MAX;
    }
    *cursor += extra;
    return cp;
}

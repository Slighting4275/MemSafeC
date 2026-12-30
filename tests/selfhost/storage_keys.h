#ifndef STORAGE_KEYS_H
#define STORAGE_KEYS_H

#include <stddef.h>
#include <stdint.h>

typedef struct Record {
    uint64_t sequence;
    uint32_t inverse;
} Record;

enum { KEY_MAX = 5000, RECORD_INTERVAL = 32 };

static uint64_t reference_hash(const uint8_t *bytes, size_t n) {
    uint64_t h = 0xcbf29ce484222325ULL;
    while (n--) h = (h ^ *bytes++) * 0x100000001b3ULL;
    return h;
}

/* Unique little-endian ID, embedded NUL, variable binary tail. Force the
 * first 128 hashes to end in 0xff so their probe chains wrap through zero. */
static size_t make_key(uint32_t id, uint8_t *bytes) {
    size_t n = id % 4093 ? 12 + id % 20 : KEY_MAX;
    for (unsigned i = 0; i < 4; ++i) bytes[i] = (uint8_t)(id >> (8 * i));
    bytes[4] = 0;
    for (size_t i = 5; i < n; ++i) bytes[i] = (uint8_t)(id * 37 + i * 17);
    if (id <= 128) {
        /* 123 is the multiplicative inverse of the FNV prime modulo 256. */
        bytes[n - 1] = (uint8_t)(reference_hash(bytes, n - 1) ^ (255 * 123));
    }
    return n;
}

#endif

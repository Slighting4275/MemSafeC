#include "common/intern.h"

#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void sc_intern_oom(void) {
    fputs("safec23: fatal: out of memory in string interner\n", stderr);
    abort();
}

static uint64_t sc_fnv1a(const char *s, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint8_t)s[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static uint32_t sc_next_pow2(uint32_t v) {
    if (v <= SC_INTERN_MIN_CAP) {
        return SC_INTERN_MIN_CAP;
    }
    if (v > SC_INTERN_MAX_CAP) {
        sc_intern_oom();
    }
    v--;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    return v + 1;
}

static void sc_intern_rehash(ScInterner *intern, uint32_t new_bucket_cap) {
    size_t bucket_bytes = 0;
    if (new_bucket_cap == 0 || (new_bucket_cap & (new_bucket_cap - 1U)) != 0 ||
        new_bucket_cap <= intern->count ||
        ckd_mul(&bucket_bytes, (size_t)new_bucket_cap, sizeof(ScSymId))) {
        sc_intern_oom();
    }
    ScSymId *new_buckets = calloc(1, bucket_bytes);
    if (new_buckets == nullptr) {
        sc_intern_oom();
    }
    uint32_t mask = new_bucket_cap - 1U;
    for (uint32_t id = 1; id <= intern->count; ++id) {
        uint32_t slot = (uint32_t)intern->entries[id].hash & mask;
        while (new_buckets[slot] != SC_SYM_NONE) {
            slot = (slot + 1U) & mask;
        }
        new_buckets[slot] = id;
    }
    free(intern->buckets);
    intern->buckets = new_buckets;
    intern->bucket_cap = new_bucket_cap;
}

void sc_intern_init(ScInterner *intern, ScArena *arena, uint32_t initial_cap) {
    if (initial_cap > SC_INTERN_MAX_CAP) {
        sc_intern_oom();
    }
    uint32_t cap = sc_next_pow2(initial_cap);
    uint32_t bucket_cap = 0;
    size_t entry_bytes = 0;
    size_t bucket_bytes = 0;
    if (ckd_mul(&bucket_cap, cap, 2U) ||
        ckd_mul(&entry_bytes, (size_t)cap, sizeof(ScInternEntry)) ||
        ckd_mul(&bucket_bytes, (size_t)bucket_cap, sizeof(ScSymId))) {
        sc_intern_oom();
    }
    ScInternEntry *entries = calloc(1, entry_bytes);
    ScSymId *buckets = calloc(1, bucket_bytes);
    if (entries == nullptr || buckets == nullptr) {
        free(entries);
        free(buckets);
        sc_intern_oom();
    }
    intern->arena = arena;
    intern->count = 0;
    intern->entry_cap = cap;
    intern->entries = entries;
    intern->bucket_cap = bucket_cap;
    intern->buckets = buckets;
}

void sc_intern_destroy(ScInterner *intern) {
    free(intern->entries);
    free(intern->buckets);
    intern->arena = nullptr;
    intern->entries = nullptr;
    intern->buckets = nullptr;
    intern->count = 0;
    intern->entry_cap = 0;
    intern->bucket_cap = 0;
}

ScSymId sc_intern_n(ScInterner *intern, const char *s, size_t len) {
    uint64_t h = sc_fnv1a(s, len);

    uint64_t next_count = (uint64_t)intern->count + 1ULL;
    if (next_count * 10ULL >= (uint64_t)intern->bucket_cap * 7ULL) {
        if (intern->bucket_cap > SC_INTERN_MAX_BUCKET_CAP / 2U) {
            sc_intern_oom();
        }
        sc_intern_rehash(intern, intern->bucket_cap * 2U);
    }

    uint32_t mask = intern->bucket_cap - 1U;
    uint32_t slot = (uint32_t)h & mask;
    while (intern->buckets[slot] != SC_SYM_NONE) {
        ScSymId existing = intern->buckets[slot];
        const ScInternEntry *e = &intern->entries[existing];
        if (e->hash == h && e->len == len && (len == 0 || memcmp(e->str, s, len) == 0)) {
            return existing;
        }
        slot = (slot + 1U) & mask;
    }

    if (next_count >= (uint64_t)intern->entry_cap) {
        uint32_t new_cap = 0;
        size_t new_bytes = 0;
        if (ckd_mul(&new_cap, intern->entry_cap, 2U) ||
            next_count >= (uint64_t)new_cap ||
            ckd_mul(&new_bytes, (size_t)new_cap, sizeof(ScInternEntry))) {
            sc_intern_oom();
        }
        ScInternEntry *new_entries = realloc(intern->entries, new_bytes);
        if (new_entries == nullptr) {
            sc_intern_oom();
        }
        intern->entries = new_entries;
        intern->entry_cap = new_cap;
    }

    ScSymId id = (ScSymId)next_count;
    char *copy = sc_arena_strndup(intern->arena, s, len);
    intern->entries[id] = (ScInternEntry){
        .str = copy,
        .len = len,
        .hash = h,
    };
    intern->buckets[slot] = id;
    intern->count = id;
    return id;
}

ScSymId sc_intern(ScInterner *intern, const char *s) {
    return sc_intern_n(intern, s, strlen(s));
}

const char *sc_intern_str(const ScInterner *intern, ScSymId id) {
    if (id == SC_SYM_NONE || id > intern->count) {
        return "";
    }
    return intern->entries[id].str;
}

size_t sc_intern_len(const ScInterner *intern, ScSymId id) {
    if (id == SC_SYM_NONE || id > intern->count) {
        return 0;
    }
    return intern->entries[id].len;
}

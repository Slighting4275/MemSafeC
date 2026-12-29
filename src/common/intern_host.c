#include "common/intern.h"
#include "intern_sc.h"
#define SC_STORAGE_HOST
#include "storage_api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

[[noreturn]] static void oom(void) {
    fputs("safec23: fatal: out of memory in string interner\n", stderr);
    abort();
}

/* The public char pointer and length are not a C slice object. Keep a
 * separately typed view array after the public array in the same allocation.
 * Its only referents are immutable spellings in the borrowed arena. */
static constexpr size_t STRIDE = sizeof(ScInternEntry) + sizeof(struct StorageEntry);
static_assert(sizeof(ScInternEntry) % alignof(struct StorageEntry) == 0);

static struct StorageEntry *views(const ScInterner *t) {
    return (struct StorageEntry *)(t->entries + t->entry_cap);
}

static sc_slice_c_struct_StorageEntry live(const ScInterner *t) {
    return (sc_slice_c_struct_StorageEntry){ views(t), (size_t)t->count + 1 };
}

static struct StorageEntry view(ScInternEntry entry) {
    return (struct StorageEntry){ { (const uint8_t *)entry.str, entry.len }, entry.hash };
}

void sc_intern_init(ScInterner *t, ScArena *arena, uint32_t initial_cap) {
    struct StorageTables sizes = storage_init(initial_cap, STRIDE);
    if (!sizes.entry_bytes || !sizes.bucket_bytes) oom();
    ScInternEntry *entries = calloc(1, sizes.entry_bytes);
    ScSymId *buckets = calloc(1, sizes.bucket_bytes);
    if (!entries || !buckets) {
        free(entries);
        free(buckets);
        oom();
    }
    *t = (ScInterner){ .arena = arena, .entries = entries, .entry_cap = sizes.entries,
                       .buckets = buckets, .bucket_cap = sizes.buckets };
}

void sc_intern_destroy(ScInterner *t) {
    free(t->entries);
    free(t->buckets);
    *t = (ScInterner){};
}

static void rehash(ScInterner *t, struct StorageTables sizes) {
    ScSymId *fresh = calloc(1, sizes.bucket_bytes);
    if (!fresh) oom();
    if (!storage_rehash(live(t), (sc_slice_uint32_t){ fresh, sizes.buckets })) {
        free(fresh);
        oom();
    }
    free(t->buckets);
    t->buckets = fresh;
    t->bucket_cap = sizes.buckets;
}

static void grow_entries(ScInterner *t, struct StorageTables sizes) {
    ScInternEntry *fresh = realloc(t->entries, sizes.entry_bytes);
    if (!fresh) oom();
    t->entries = fresh;
    t->entry_cap = sizes.entries;
    /* The old view array now overlaps spare public slots. Reconstruct the
     * new one exclusively from live records at the new address. */
    for (uint32_t id = 1; id <= t->count; ++id) views(t)[id] = view(fresh[id]);
}

#ifdef SC_STORAGE_TEST
/* Force a dry append only while observing the pre-publication boundary.
 * The hook may longjmp, just like intern_wf_test's strndup replacement. */
extern bool sc_storage_observe;
extern void sc_storage_before_copy(const ScInterner *t);
#endif

static struct StorageResult attempt(const ScInterner *t, const char *s, size_t len, const ScArenaChunk *head) {
    return storage_intern(live(t), t->count, t->entry_cap, STRIDE,
                          (sc_slice_c_uint32_t){ t->buckets, t->bucket_cap },
                          (sc_slice_uint8_t){ head ? head->data : nullptr, head ? head->cap : 0 },
                          head ? head->used : 0, t->arena->default_chunk_size,
                          (sc_slice_c_uint8_t){ (const uint8_t *)s, len });
}

ScSymId sc_intern_n(ScInterner *t, const char *s, size_t len) {
    if (!t->entries || !t->buckets || !t->arena || t->count >= t->entry_cap) oom();
#ifdef SC_STORAGE_TEST
    bool dry = sc_storage_observe;
#endif
    for (;;) {
        /* Only scalar results survive a call to realloc or free. */
        const ScArenaChunk *slab = t->arena->head;
#ifdef SC_STORAGE_TEST
        if (dry) slab = nullptr;
#endif
        struct StorageResult r = attempt(t, s, len, slab);
        switch (r.status) {
        case ST_FOUND: return r.id;
        case ST_BUCKETS: rehash(t, r.growth); continue;
        case ST_ENTRIES: grow_entries(t, r.growth); continue;
        case ST_SLAB:
#ifdef SC_STORAGE_TEST
            if (dry) {
                sc_storage_before_copy(t);
                dry = false;
                continue;
            }
#endif
            sc_storage_add_slab(t->arena, r.append.capacity);
            continue;
        case ST_INVALID:
            if (len == SIZE_MAX) sc_storage_arena_oom();
            oom();
        case ST_OK: break;
        }
        ScArenaChunk *head = t->arena->head;
        head->used = r.append.end;
        t->arena->total_allocated += r.append.size;
        const char *copy = (const char *)(head->data + r.append.offset);
        t->entries[r.id] = (ScInternEntry){ copy, len, r.hash };
        views(t)[r.id] = view(t->entries[r.id]);
        t->buckets[r.slot] = r.id;
        t->count = r.id;
        return r.id;
    }
}

ScSymId sc_intern(ScInterner *t, const char *s) {
    return sc_intern_n(t, s, strlen(s));
}

const char *sc_intern_str(const ScInterner *t, ScSymId id) {
    return id && id <= t->count ? t->entries[id].str : "";
}

size_t sc_intern_len(const ScInterner *t, ScSymId id) {
    return id && id <= t->count ? t->entries[id].len : 0;
}

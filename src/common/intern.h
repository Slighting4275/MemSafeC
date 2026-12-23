#ifndef SC_COMMON_INTERN_H
#define SC_COMMON_INTERN_H

#include "common/arena.h"

#include <stddef.h>
#include <stdint.h>

typedef uint32_t ScSymId;
static constexpr ScSymId SC_SYM_NONE = 0;
static constexpr uint32_t SC_INTERN_MIN_CAP = 16U;
static constexpr uint32_t SC_INTERN_MAX_CAP = 1U << 30;
static constexpr uint32_t SC_INTERN_MAX_BUCKET_CAP = 1U << 31;

typedef struct ScInternEntry {
    const char *str;
    size_t len;
    uint64_t hash;
} ScInternEntry;

typedef struct ScInterner {
    /* Borrowed monotonic backing arena for interned symbol bytes.
     * Precondition: arena must remain live and append-only (no sc_arena_reset
     * or sc_arena_destroy) from sc_intern_init until sc_intern_destroy. */
    ScArena *arena;
    ScInternEntry *entries; /* 1-based; index 0 is SC_SYM_NONE; [1..count] live */
    uint32_t count;
    uint32_t entry_cap;
    ScSymId *buckets;
    uint32_t bucket_cap; /* power of two in [32, SC_INTERN_MAX_BUCKET_CAP]; < 70% load */
} ScInterner;

/* Initializes intern backed by a live, append-only arena (see ScInterner).
 * initial_cap is rounded up to a power of two in [SC_INTERN_MIN_CAP, SC_INTERN_MAX_CAP];
 * values above SC_INTERN_MAX_CAP or allocation failures abort via OOM. */
void sc_intern_init(ScInterner *intern, ScArena *arena, uint32_t initial_cap);
void sc_intern_destroy(ScInterner *intern);

[[nodiscard]] ScSymId sc_intern_n(ScInterner *intern, const char *s, size_t len);
[[nodiscard]] ScSymId sc_intern(ScInterner *intern, const char *s);
[[nodiscard]] const char *sc_intern_str(const ScInterner *intern, ScSymId id);
[[nodiscard]] size_t sc_intern_len(const ScInterner *intern, ScSymId id);

#endif /* SC_COMMON_INTERN_H */

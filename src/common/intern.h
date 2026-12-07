#ifndef SC_COMMON_INTERN_H
#define SC_COMMON_INTERN_H

#include "common/arena.h"

#include <stddef.h>
#include <stdint.h>

typedef uint32_t ScSymId;
static constexpr ScSymId SC_SYM_NONE = 0;

typedef struct ScInternEntry {
    const char *str;
    uint32_t len;
    uint64_t hash;
} ScInternEntry;

typedef struct ScInterner {
    ScArena *arena;
    ScInternEntry *entries; /* 1-based; index 0 is SC_SYM_NONE */
    uint32_t count;
    uint32_t entry_cap;
    ScSymId *buckets;
    uint32_t bucket_cap;
} ScInterner;

void sc_intern_init(ScInterner *intern, ScArena *arena, uint32_t initial_cap);
void sc_intern_destroy(ScInterner *intern);

[[nodiscard]] ScSymId sc_intern_n(ScInterner *intern, const char *s, size_t len);
[[nodiscard]] ScSymId sc_intern(ScInterner *intern, const char *s);
[[nodiscard]] const char *sc_intern_str(const ScInterner *intern, ScSymId id);
[[nodiscard]] uint32_t sc_intern_len(const ScInterner *intern, ScSymId id);

#endif /* SC_COMMON_INTERN_H */

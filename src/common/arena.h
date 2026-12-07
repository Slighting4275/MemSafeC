#ifndef SC_COMMON_ARENA_H
#define SC_COMMON_ARENA_H

#include <stddef.h>
#include <stdint.h>

typedef struct ScArenaChunk {
    struct ScArenaChunk *next;
    uint8_t *data;
    size_t cap;
    size_t used;
} ScArenaChunk;

typedef struct ScArena {
    ScArenaChunk *head;
    size_t default_chunk_size;
    size_t total_allocated;
} ScArena;

void sc_arena_init(ScArena *arena, size_t default_chunk_size);
void sc_arena_destroy(ScArena *arena);
void sc_arena_reset(ScArena *arena);

[[nodiscard]] void *sc_arena_alloc_aligned(ScArena *arena, size_t size, size_t align);
[[nodiscard]] void *sc_arena_calloc_aligned(ScArena *arena, size_t count, size_t size, size_t align);
[[nodiscard]] char *sc_arena_strndup(ScArena *arena, const char *s, size_t len);
[[nodiscard]] char *sc_arena_strdup(ScArena *arena, const char *s);

#define sc_arena_alloc(arena, T) \
    ((T *)sc_arena_calloc_aligned((arena), 1, sizeof(T), alignof(T)))

#define sc_arena_alloc_array(arena, T, count) \
    ((T *)sc_arena_calloc_aligned((arena), (count), sizeof(T), alignof(T)))

#endif /* SC_COMMON_ARENA_H */

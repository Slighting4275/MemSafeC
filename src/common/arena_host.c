#include "common/arena.h"
#include "arena_sc.h"
#define SC_STORAGE_HOST
#include "storage_api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

[[noreturn]] void sc_storage_arena_oom(void) {
    fputs("safec23: fatal: out of memory in arena allocator\n", stderr);
    abort();
}

void sc_storage_add_slab(ScArena *arena, size_t capacity) {
    ScArenaChunk *chunk = malloc(sizeof *chunk);
    if (!chunk) sc_storage_arena_oom();
    uint8_t *data = malloc(capacity);
    if (!data) {
        free(chunk);
        sc_storage_arena_oom();
    }
    *chunk = (ScArenaChunk){ .data = data, .cap = capacity, .next = arena->head };
    arena->head = chunk;
}

void sc_arena_init(ScArena *arena, size_t default_chunk_size) {
    *arena = (ScArena){ .default_chunk_size = default_chunk_size < 4096 ? 4096 : default_chunk_size };
}

static void release(ScArenaChunk *chunk) {
    while (chunk) {
        ScArenaChunk *next = chunk->next;
        free(chunk->data);
        free(chunk);
        chunk = next;
    }
}

void sc_arena_reset(ScArena *arena) {
    if (!arena->head) return;
    release(arena->head->next);
    arena->head->next = nullptr;
    arena->head->used = 0;
    arena->total_allocated = 0;
}

void sc_arena_destroy(ScArena *arena) {
    release(arena->head);
    arena->head = nullptr;
    arena->total_allocated = 0;
}

static sc_slice_uint8_t reserve(ScArena *arena, size_t count, size_t width, size_t alignment, bool terminate) {
    const ScArenaChunk *head = arena->head;
    struct StoragePlan p = storage_plan(head ? head->used : 0, head ? head->cap : 0,
                                        arena->default_chunk_size, count, width,
                                        alignment ? alignment : alignof(max_align_t), terminate);
    if (p.status == ST_SLAB) sc_storage_add_slab(arena, p.capacity);
    else if (p.status != ST_OK) sc_storage_arena_oom();
    arena->head->used = p.end;
    arena->total_allocated += p.size;
    return (sc_slice_uint8_t){ arena->head->data + p.offset, p.size };
}

void *sc_arena_alloc_aligned(ScArena *arena, size_t size, size_t align) {
    return reserve(arena, 1, size, align, false).ptr;
}

void *sc_arena_calloc_aligned(ScArena *arena, size_t count, size_t size, size_t align) {
    sc_slice_uint8_t dst = reserve(arena, count, size, align, false);
    /* A zero product reserves one byte but leaves its contents alone. */
    if (count && size) memset(dst.ptr, 0, dst.len);
    return dst.ptr;
}

char *sc_arena_strndup(ScArena *arena, const char *s, size_t len) {
    sc_slice_uint8_t dst = reserve(arena, 1, len, alignof(char), true);
    storage_copy(dst, (sc_slice_c_uint8_t){ (const uint8_t *)s, len });
    return (char *)dst.ptr;
}

char *sc_arena_strdup(ScArena *arena, const char *s) {
    return sc_arena_strndup(arena, s, strlen(s));
}

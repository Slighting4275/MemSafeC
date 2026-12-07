#include "common/arena.h"

#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static constexpr size_t SC_ARENA_MIN_CHUNK = 4096;

static void sc_arena_oom(void) {
    fputs("safec23: fatal: out of memory in arena allocator\n", stderr);
    abort();
}

static size_t sc_align_up(size_t value, size_t align) {
    if (align <= 1) {
        return value;
    }
    size_t rem = value % align;
    if (rem == 0) {
        return value;
    }
    size_t add = align - rem;
    size_t out = 0;
    if (ckd_add(&out, value, add)) {
        sc_arena_oom();
    }
    return out;
}

static ScArenaChunk *sc_arena_new_chunk(size_t cap) {
    ScArenaChunk *chunk = malloc(sizeof(ScArenaChunk));
    if (chunk == nullptr) {
        sc_arena_oom();
    }
    chunk->data = malloc(cap);
    if (chunk->data == nullptr) {
        free(chunk);
        sc_arena_oom();
    }
    chunk->next = nullptr;
    chunk->cap = cap;
    chunk->used = 0;
    return chunk;
}

void sc_arena_init(ScArena *arena, size_t default_chunk_size) {
    arena->head = nullptr;
    arena->default_chunk_size =
        default_chunk_size >= SC_ARENA_MIN_CHUNK ? default_chunk_size : SC_ARENA_MIN_CHUNK;
    arena->total_allocated = 0;
}

void sc_arena_destroy(ScArena *arena) {
    ScArenaChunk *cur = arena->head;
    while (cur != nullptr) {
        ScArenaChunk *next = cur->next;
        free(cur->data);
        free(cur);
        cur = next;
    }
    arena->head = nullptr;
    arena->total_allocated = 0;
}

void sc_arena_reset(ScArena *arena) {
    if (arena->head == nullptr) {
        return;
    }
    /* Keep the first chunk for reuse and free any overflow chunks. */
    ScArenaChunk *cur = arena->head->next;
    while (cur != nullptr) {
        ScArenaChunk *next = cur->next;
        free(cur->data);
        free(cur);
        cur = next;
    }
    arena->head->next = nullptr;
    arena->head->used = 0;
    arena->total_allocated = 0;
}

void *sc_arena_alloc_aligned(ScArena *arena, size_t size, size_t align) {
    if (align == 0) {
        align = alignof(max_align_t);
    }
    if (size == 0) {
        size = 1;
    }

    if (arena->head != nullptr) {
        size_t aligned = sc_align_up(arena->head->used, align);
        size_t end = 0;
        if (!ckd_add(&end, aligned, size) && end <= arena->head->cap) {
            arena->head->used = end;
            arena->total_allocated += size;
            return arena->head->data + aligned;
        }
    }

    size_t chunk_cap = arena->default_chunk_size;
    if (chunk_cap < size) {
        chunk_cap = size;
    }
    ScArenaChunk *chunk = sc_arena_new_chunk(chunk_cap);
    chunk->next = arena->head;
    arena->head = chunk;
    chunk->used = size;
    arena->total_allocated += size;
    return chunk->data;
}

void *sc_arena_calloc_aligned(ScArena *arena, size_t count, size_t size, size_t align) {
    size_t total = 0;
    if (ckd_mul(&total, count, size)) {
        sc_arena_oom();
    }
    void *ptr = sc_arena_alloc_aligned(arena, total, align);
    if (total > 0) {
        memset(ptr, 0, total);
    }
    return ptr;
}

char *sc_arena_strndup(ScArena *arena, const char *s, size_t len) {
    size_t alloc_len = 0;
    if (ckd_add(&alloc_len, len, 1)) {
        sc_arena_oom();
    }
    char *dst = sc_arena_alloc_aligned(arena, alloc_len, alignof(char));
    if (len > 0) {
        memcpy(dst, s, len);
    }
    dst[len] = '\0';
    return dst;
}

char *sc_arena_strdup(ScArena *arena, const char *s) {
    return sc_arena_strndup(arena, s, strlen(s));
}

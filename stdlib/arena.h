#ifndef SC_STDLIB_ARENA_H
#define SC_STDLIB_ARENA_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Thin OS page-size shim (_WIN32 / __APPLE__ / __linux__) */
static inline size_t sc_os_page_size(void) {
#if defined(__APPLE__) && defined(__aarch64__)
    return 16384U;
#elif defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
    return 4096U;
#else
    return 4096U;
#endif
}

typedef struct ScRtArenaChunk {
    struct ScRtArenaChunk *next;
    uint8_t *data;
    size_t cap;
    size_t used;
} ScRtArenaChunk;

typedef struct ScRtArena {
    ScRtArenaChunk *head;
    size_t chunk_size;
} ScRtArena;

static inline ScRtArena sc_rt_arena_new(size_t chunk_size) {
    size_t ps = sc_os_page_size();
    return (ScRtArena){
        .head = nullptr,
        .chunk_size = chunk_size >= ps ? chunk_size : ps,
    };
}

static inline void *sc_rt_arena_alloc(ScRtArena *a, size_t size, size_t align) {
    if (align == 0) align = alignof(max_align_t);
    if (size == 0) size = 1;
    if (a->head != nullptr) {
        size_t rem = a->head->used % align;
        size_t off = rem == 0 ? a->head->used : a->head->used + (align - rem);
        if (off + size <= a->head->cap) {
            a->head->used = off + size;
            void *p = a->head->data + off;
            memset(p, 0, size);
            return p;
        }
    }
    size_t cap = a->chunk_size >= size ? a->chunk_size : size;
    ScRtArenaChunk *c = malloc(sizeof(ScRtArenaChunk));
    if (c == nullptr) abort();
    c->data = malloc(cap);
    if (c->data == nullptr) abort();
    c->next = a->head;
    c->cap = cap;
    c->used = size;
    a->head = c;
    memset(c->data, 0, size);
    return c->data;
}

static inline void sc_rt_arena_free(ScRtArena *a) {
    ScRtArenaChunk *cur = a->head;
    while (cur != nullptr) {
        ScRtArenaChunk *next = cur->next;
        free(cur->data);
        free(cur);
        cur = next;
    }
    a->head = nullptr;
}

#endif /* SC_STDLIB_ARENA_H */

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

static inline size_t sc_rt_arena_padding(const uint8_t *base, size_t used, size_t align) {
    /* The target's byte address is used only to compute padding. The
     * returned pointer is derived from the original allocation. */
    return (size_t)(0 - ((uintptr_t)base + used)) & (align - 1);
}

static inline void *sc_rt_arena_alloc(ScRtArena *a, size_t size, size_t align) {
    if (a == nullptr) abort();
    if (align == 0) align = alignof(max_align_t);
    if (size == 0) size = 1;
    if ((align & (align - 1)) != 0) abort();
    ScRtArenaChunk *head = a->head;
    if (head != nullptr) {
        size_t pad = sc_rt_arena_padding(head->data, head->used, align);
        size_t remaining = head->cap - head->used;
        if (pad <= remaining && size <= remaining - pad) {
            size_t off = head->used + pad;
            void *p = head->data + off;
            memset(p, 0, size);
            head->used = off + size;
            return p;
        }
    }
    size_t cap = a->chunk_size >= size ? a->chunk_size : size;
    const size_t slack = align > alignof(max_align_t) ? align - 1 : 0;
    if (slack > SIZE_MAX - cap) abort();
    cap += slack;
    ScRtArenaChunk *c = malloc(sizeof(ScRtArenaChunk));
    if (c == nullptr) abort();
    c->data = malloc(cap);
    if (c->data == nullptr) {
        free(c);
        abort();
    }
    const size_t off = sc_rt_arena_padding(c->data, 0, align);
    if (off > cap || size > cap - off) {
        free(c->data);
        free(c);
        abort();
    }
    c->next = a->head;
    c->cap = cap;
    c->used = off + size;
    void *p = c->data + off;
    memset(p, 0, size);
    a->head = c;
    return p;
}

static inline void sc_rt_arena_free(ScRtArena *a) {
    if (a == nullptr) abort();
    while (a->head != nullptr) {
        ScRtArenaChunk *cur = a->head;
        ScRtArenaChunk *next = cur->next;
        free(cur->data);
        free(cur);
        a->head = next;
    }
}

#endif /* SC_STDLIB_ARENA_H */

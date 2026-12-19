#include "safec23.h"
#include "arena.h"
#include <stdlib.h>

static ScRtArena *owner;
static ScRtArenaChunk *head;
static unsigned generation;

static void *claim(ScRtArena *arena, size_t extent, size_t align) {
    if (arena->head != nullptr || head != nullptr || (owner != nullptr && owner != arena)) abort();
    owner = arena;
    unsigned char *storage = sc_rt_arena_alloc(arena, extent, align);
    head = arena->head;
    if (head == nullptr || head->next != nullptr || head->used != extent || storage != head->data) abort();
    for (size_t i = 0; i < extent; ++i) if (storage[i] != 0) abort();
    printf("claim %u %zu %zu %zu\n", ++generation, extent, align, head->cap);
    return storage;
}

static void drain(ScRtArena *arena) {
    if (arena != owner || arena->head != head) abort();
    printf("release %u %zu\n", generation, head == nullptr ? 0 : head->cap);
    head = nullptr;
    sc_rt_arena_free(arena);
    if (arena->head != nullptr) abort();
}

static int64_t observe(int64_t value) {
    if (head == nullptr) abort();
    return printf("read %u %lld\n", generation, (long long)value);
}

#define main subject_main
#define sc_print_i64 observe
#define sc_rt_arena_alloc claim
#define sc_rt_arena_free drain
#include "../build/tests/gd14.c"
#undef main

int main(void) {
    puts("GD14/1");
    puts("observations");
    return subject_main() || fflush(stdout) != 0;
}

#include "safec23.h"
#include "arena.h"

static ScRtArena *owner;
static ScRtArenaChunk *live;
static unsigned generation;

static void *allocate(ScRtArena *arena,size_t size,size_t alignment) {
    if (live || arena->head || (owner && owner!=arena)) abort();
    owner=arena;
    void *p=sc_rt_arena_alloc(arena,size,alignment);
    live=arena->head;
    if (!p || !live || live->next || live->used>live->cap || live->used<size ||
        !alignment || (uintptr_t)p%alignment) abort();
    if ((unsigned char *)p!=live->data+(live->used-size)) abort();
    for (size_t i=0;i<size;++i) if (((unsigned char *)p)[i]) abort();
    printf("A %u %zu %zu\n",++generation,size,alignment);
    return p;
}

static void drain(ScRtArena *arena) {
    if (arena!=owner || arena->head!=live) abort();
    printf("D %u %d\n",generation,live!=nullptr);
    live=nullptr;
    sc_rt_arena_free(arena);
    if (arena->head) abort();
}

static int64_t observe(int64_t value) {
    return printf("R %u %lld\n",generation,(long long)value);
}
#define sc_rt_arena_alloc allocate
#define sc_rt_arena_free drain
#define sc_print_i64 observe
#include "../build/tests/gd12.c"

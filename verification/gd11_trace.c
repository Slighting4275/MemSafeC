#include <stdio.h>
#include <stdlib.h>
#include "safec23.h"

static void observe_free(void *);
#define free observe_free
#include "arena.h"
#undef free

/* Only live objects participate in pointer comparisons. Retired entries
 * keep their sequence number but never compare a dangling pointer. */
typedef struct {
    ScRtArena *owner;
    ScRtArenaChunk *chunk;
    void *data;
    unsigned next;
} Claim;
static Claim live[16];
static unsigned serial, current;
static ScRtArena *draining;

static unsigned identity(ScRtArenaChunk *chunk) {
    if (!chunk) return 0;
    for (unsigned i=1; i<=serial; ++i)
        if (live[i].chunk==chunk) return i;
    abort();
}

static void *claim(ScRtArena *arena, size_t bytes, size_t alignment) {
    unsigned next = identity(arena->head);
    void *value = sc_rt_arena_alloc(arena,bytes,alignment);
    ScRtArenaChunk *head = arena->head;
    if (++serial>=16 || identity(head->next)!=next || head->used>head->cap ||
        head->used<bytes || !alignment || (uintptr_t)value%alignment) abort();
    for (size_t i=0; i<bytes; ++i) if (((unsigned char *)value)[i]) abort();
    live[serial]=(Claim){arena,head,head->data,next};
    printf("claim %u %u %zu %zu %zu\n",serial,next,bytes,alignment,head->cap);
    return value;
}

static void observe_free(void *address) {
    if (!draining || !current || identity(draining->head)!=current) abort();
    Claim *c = live+current;
    if (c->owner!=draining || identity(c->chunk->next)!=c->next) abort();
    if (c->data) {
        if (address!=c->data) abort();
        printf("data %u\n",current);
        c->data=nullptr;
    } else {
        if (address!=c->chunk) abort();
        printf("header %u %u\n",current,c->next);
        c->chunk=nullptr;
        current=c->next;
    }
    free(address);
}

static void drain_chain(ScRtArena *arena) {
    draining=arena;
    current=identity(arena->head);
    sc_rt_arena_free(arena);
    if (arena->head || current) abort();
    draining=nullptr;
    puts("empty");
}

static int64_t marker(const char *s,size_t n) {
    if (n!=1) abort();
    printf("mark %c\n",*s);
    return 1;
}
#define sc_rt_arena_alloc claim
#define sc_rt_arena_free drain_chain
#define sc_write_stdout marker
#define main program
#include "gd11.c"
#undef main
int main(void) {
    puts("GD11 1");
    int result=program(1,nullptr);
    for (unsigned i=1;i<=serial;++i) if (live[i].chunk) abort();
    printf("exit %d\n",result);
    return result || fflush(stdout);
}

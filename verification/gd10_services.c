#include "test_process.h"
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
static unsigned calls, failure_index, released;
static void *header;
static void *allocate(size_t n) {
    if (++calls==failure_index) return nullptr;
    void *p=malloc(n);
    REQUIRE(p);
    if (calls==1) header=p;
    return p;
}
static void release(void *p) {
    if (failure_index) REQUIRE(p==header);
    free(p);
    released++;
}
static void *pages(size_t n,size_t size) {
    return failure_index?nullptr:calloc(n,size);
}
static _Noreturn void terminal(void);
#define calloc pages
#define malloc allocate
#define free release
#define abort terminal
#include "safec23.h"
#include "arena.h"
#undef abort
#undef free
#undef malloc
#undef calloc
static ScRtArena arena;
static ScRtArenaChunk *before;
static size_t used;
static unsigned char *existing;
static _Noreturn void terminal(void) {
    REQUIRE(arena.head==before);
    if (before) REQUIRE(before->used==used && existing[0]==91);
    REQUIRE(calls==(failure_index<=2?failure_index:0));
    REQUIRE(released==(failure_index==2));
    printf("trap %u %u %u %u %u\n",failure_index,before!=nullptr,calls,released,
           before?existing[0]:0);
    REQUIRE(!fflush(stdout));
    _Exit(73);
}
static int inject(unsigned scenario) {
    arena=sc_rt_arena_new(0);
    if (scenario>4) {
        existing=sc_rt_arena_alloc(&arena,arena.chunk_size,1);
        existing[0]=91;
        before=arena.head;
        used=before->used;
        scenario-=4;
    }
    calls=0;
    failure_index=scenario;
    (void)sc_rt_arena_alloc(&arena,scenario==4?SIZE_MAX:32,scenario==3?3:256);
    return 1;
}
int main(int argc,char **argv) {
    if (argc==2) return inject((unsigned)atoi(argv[1]));
    for (unsigned i=1;i<=8;i++) {
        char arg[]={(char)('0'+i),0};
        Result r=run_command((const char *[]){argv[0],arg,nullptr});
        REQUIRE(r.status==73 && r.out.size && !r.err.size);
        REQUIRE(fwrite(r.out.data,1,r.out.size,stdout)==r.out.size);
        free_result(r);
    }
    failure_index=1;
    REQUIRE(!sc_alloc_pages(1));
    failure_index=0;
    uint8_t *p=sc_alloc_pages(0);
    REQUIRE(p && !p[0] && !sc_free_pages(p,0));
    arena=sc_rt_arena_new(0);
    for (unsigned i=0;i<3;i++) {
        uint8_t *q=sc_rt_arena_alloc(&arena,8192,256);
        REQUIRE(!((uintptr_t)q&255));
        for (unsigned j=0;j<8192;j++) REQUIRE(!q[j]);
        q[0]=91;
    }
    sc_rt_arena_free(&arena);
    REQUIRE(!arena.head && calls==6 && released==7);
    printf("released %u %u %u\n",calls,released,arena.head!=nullptr);
    REQUIRE(!fflush(stdout));
}

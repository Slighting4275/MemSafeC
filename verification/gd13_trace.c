#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "arena.h"

/* Do not replace the stream under test with a fake descriptor table. */
static unsigned closes, mode;
static FILE *acquire(const char *path,const char *access) {
    (void)path; (void)access;
    return mode==0 ? nullptr : tmpfile();
}
static int configure(FILE *f,char *buf,int kind,size_t n) {
    if(mode==1) return -1;
    return setvbuf(f,buf,kind,n);
}
static int consume(FILE *f) {
    ++closes;
    int rc=fclose(f);
    return mode==3 ? EOF : rc;
}
#define fopen acquire
#define setvbuf configure
#define fclose consume
#include "safec23.h"
#undef fopen
#undef setvbuf
#undef fclose

static ScRtArena *owner;
static ScRtArenaChunk *chunk;
static unsigned epoch;
static void *claim(ScRtArena *a,size_t n,size_t align) {
    if ((owner && owner!=a) || chunk || a->head) abort();
    owner=a;
    void *p=sc_rt_arena_alloc(a,n,align);
    chunk=a->head;
    if(!chunk || chunk->used<n || chunk->used>chunk->cap ||
       p!=chunk->data+(chunk->used-n) || !align || (uintptr_t)p%align) abort();
    for(size_t i=0;i<n;i++) if(((unsigned char *)p)[i]) abort();
    printf("claim %u %zu %zu %zu %zu\n",++epoch,chunk->cap,chunk->used-n,n,align);
    return p;
}
static void release(ScRtArena *a) {
    if(a!=owner || a->head!=chunk || (chunk && chunk->next)) abort();
    printf("release %u %zu ",epoch,chunk?chunk->cap:0);
    chunk=nullptr;
    sc_rt_arena_free(a);
    printf("%u\n",(unsigned)(a->head!=nullptr));
}
static int64_t read_value(int64_t value) {
    return printf("observe %u %lld\n",chunk?epoch:0,(long long)value);
}
#define main subject_main
#define sc_rt_arena_alloc claim
#define sc_rt_arena_free release
#define sc_print_i64 read_value
#include "../build/tests/gd12.c"
#undef main
int main(void) {
    puts("GD13/1");
    if(subject_main()) return 1;
    for(mode=0;mode<4;mode++) {
        closes=0;
        int fd=sc_open_write("probe");
        bool installed=*sc_fd_table_slot(3)!=nullptr;
        int rc=sc_close_fd(fd);
        printf("stream %u %d %u %d %u %u\n",mode,fd,(unsigned)installed,rc,closes,
               (unsigned)(*sc_fd_table_slot(3)!=nullptr));
    }
    return fflush(stdout)!=0;
}

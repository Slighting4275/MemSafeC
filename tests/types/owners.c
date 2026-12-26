/* Calls every case of owners.sc with heap values and shows each free as "f". */
#include <stdio.h>
#include <stdlib.h>

struct W { int a; };
struct R { const int *q; };
struct Slice { struct W *ptr; size_t len; };

/* The generated code is compiled with -Dfree_sized=owner_free. */
void owner_free(void *p, size_t size);
void owner_free(void *p, size_t) {
    if (p == nullptr) return;
    fflush(stdout);
    fputs("f ", stdout);
    fflush(stdout);
    free(p);
}

#define TWO(name) int case_##name(struct W *, struct W *);
#define FOUR(name) int case_##name(struct W *, struct W *, struct Slice, struct R *);
#define LOCK(name) int case_##name(void);
#include "owners.inc"
#undef TWO
#undef FOUR
#undef LOCK

static void *make(size_t size) {
    void *p = malloc(size);
    if (p == nullptr) abort();
    return p;
}

static struct W *record(int a) {
    struct W *w = make(sizeof *w);
    w->a = a;
    return w;
}

static struct Slice slice(void) {
    struct Slice s = { make(2 * sizeof(struct W)), 2 };
    s.ptr[0].a = 11;
    s.ptr[1].a = 12;
    return s;
}

static struct R *view(void) {
    static const int five = 5;
    struct R *r = make(sizeof *r);
    r->q = &five;
    return r;
}

static void start(const char *name) {
    printf("%s ", name);
    fflush(stdout);
}

static int finish(int status) {
    fflush(stdout);
    puts("");
    fflush(stdout);
    return status;
}

int main(void) {
    int status = 0;
#define TWO(name) start(#name); status |= finish(case_##name(record(1), record(2)));
#define FOUR(name) start(#name); status |= finish(case_##name(record(1), record(2), slice(), view()));
#define LOCK(name) start(#name); status |= finish(case_##name());
#include "owners.inc"
    return status;
}

#ifndef SC_TEST_SELFHOST_CONTRACT_CASES_H
#define SC_TEST_SELFHOST_CONTRACT_CASES_H

#include <stddef.h>

/* Group 8 inputs shared by the multi-TU and split-library gates. */
typedef enum { PARITY, SPLIT_ONLY, CLOSED_CONTROL, FILC_RUNTIME } ContractMode;

typedef struct {
    const char *name, *first, *second, *error;
    ContractMode mode;
} ContractCase;
static inline const ContractCase *group8_cases(size_t *count) {
    static const char private_lock[] =
        "static ScMutex m;\n"
        "[[sc::guarded_by(m)]] static int value = 0;\n"
        "[[sc::requires_lock(m)]] int bump(void) { return ++value; }\n";
    static const char shared_lock[] =
        "ScMutex m;\n"
        "[[sc::guarded_by(m)]] static int value = 0;\n"
        "[[sc::requires_lock(m)]] int bump(void) { return ++value; }\n";
    static const char relay[] =
        "int *relay(int *p, unsigned n) { if (n) return relay(p, n-1); return p; }\n";
    static const char left[] =
        "int *right(int *a, int *b, unsigned n);\n"
        "int *left(int *a, int *b, unsigned n) { if (n) return right(b,a,n-1); return a; }\n";
    static const char slot[] =
        "int *replace(int *'a *out, int *'a next) { *out = next; return *out; }\n";
    static const char job[] =
        "struct Pair { int x; int y; };\n"
        "[[sc::drop(clean)]] struct Job { struct Pair *p; };\n"
        "static void clean(struct Job *self) { self->p->x = 8; }\n";
    static const char worker[] = "void worker(int *p) { *p += 2; }\n";
    static const char global[] =
        "ScMutex m; [[sc::guarded_by(m)]] int g = 1;\n"
        "[[sc::requires_lock(m)]] static int read_leaf(void) { return g; }\n"
        "[[sc::requires_lock(m)]] static void write_leaf(void) { g = 2; }\n"
        "[[sc::requires_lock(m)]] int read_mid(void) { return read_leaf(); }\n"
        "[[sc::requires_lock(m)]] void write_mid(void) { write_leaf(); }\n";
    static const char observe[] = "void observe(const int **out, const int *p) { (void)out; (void)p; }\n";
    static const char use_store[] =
        "int run(void) { int x=1; int y=2; const int *p=&x; keep(&p,&y); return *p-2; }\n";
    static const ContractCase cases[] = {
        { "wrong private guard", private_lock,
          "static ScMutex m;\n"
          "[[sc::requires_lock(m)]] int bump(void);\n"
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); return bump(); }\n", "SC0703", SPLIT_ONLY },
        { "private lock without call", private_lock,
          "static ScMutex m; [[sc::requires_lock(m)]] int bump(void);\n", "SC0703", SPLIT_ONLY },
        { "different private drops",
          "[[sc::drop(clean)]] struct Item { int *p; };\n"
          "static void clean(struct Item *a) { *a->p=3; }\n",
          "[[sc::drop(clean)]] struct Item { int *p; };\n"
          "static void clean(struct Item *a) { *a->p=9; }\n"
          "int run(void) { int x=0; { struct Item a={&x}; } return x-9; }\n", "SC0227", SPLIT_ONLY },
        { "different private handle drops",
          "[[sc::drop_ptr(clean)]] struct Item { int v; };\n"
          "static void clean(struct Item *a) { (void)a; }\n",
          "[[sc::drop_ptr(clean)]] struct Item { int v; };\n"
          "static void clean(struct Item *a) { (void)a; }\n", "SC0227", SPLIT_ONLY },
        { "independent private drops",
          "[[sc::drop(clean)]] struct First { int *p; };\n"
          "static void clean(struct First *a) { *a->p=3; }\n"
          "int first(void) { int x=0; { struct First a={&x}; } return x; }\n",
          "[[sc::drop(clean)]] struct Second { int *p; };\n"
          "static void clean(struct Second *a) { *a->p=9; }\n"
          "int run(void) { int x=0; { struct Second a={&x}; } return first()!=3 || x!=9; }\n", nullptr, SPLIT_ONLY },
        { "shared drop definition",
          "[[sc::drop(clean)]] struct Item { int *p; };\n"
          "void clean(struct Item *a) { *a->p=3; }\n",
          "[[sc::drop(clean)]] struct Item { int *p; };\n"
          "void clean(struct Item *a);\n"
          "int run(void) { int x=0; { struct Item a={&x}; } return x-3; }\n", nullptr, SPLIT_ONLY },

        /* call_cases.h: propagate returned origins to the fixed point. */
        { "recursive result", relay,
          "int run(void) { int x=1; int y=2; int *q=relay(&x,2); y=3; return *q-1; }\n", nullptr, PARITY },
        { "recursive conflict", relay,
          "int run(void) { int x=1; int *q=relay(&x,2); x=3; return *q; }\n", "SC0401", PARITY },
        { "mutual result", left,
          "int *right(int *a, int *b, unsigned n) { if (n) return left(b,a,n-1); return a; }\n"
          "int run(void) { int x=1; int y=2; int z=3; int *q=left(&x,&y,3); z=4; return *q-2; }\n", nullptr, PARITY },
        { "mutual second origin", left,
          "int *right(int *a, int *b, unsigned n) { if (n) return left(b,a,n-1); return a; }\n"
          "int run(void) { int x=1; int y=2; int *q=left(&x,&y,3); y=4; return *q; }\n", "SC0401", PARITY },

        /* A definite replacement kills the old origin. A saved reference
         * survives an overwrite and must still protect its original cell. */
        { "overwritten origin", slot,
          "int run(void) { int x=1; int y=2; int *p=&x; int *q=replace(&p,&y); x=3; return *q-2; }\n", nullptr, PARITY },
        { "replacement conflict", slot,
          "int run(void) { int x=1; int y=2; int *p=&x; int *q=replace(&p,&y); y=3; return *q; }\n", "SC0401", PARITY },
        { "saved origin",
          "struct Box { int *p; };\n"
          "int *saved(struct Box b, int *next) { int *old=b.p; b.p=next; return old; }\n",
          "int run(void) { int x=1; int y=2; struct Box b={&x}; int *q=saved(b,&y); x=3; return *q; }\n", "SC0401", PARITY },
        { "inferred field store",
          "struct Box { int *p; };\n"
          "int *replace(struct Box *b, int *next) { b->p=next; return b->p; }\n",
          "int run(void) { int x=1; int y=2; struct Box b={&x}; int *q=replace(&b,&y); x=3; return *q-2; }\n",
          "SC0405", CLOSED_CONTROL },
        { "aliasing mutable arguments",
          "struct Box { int *p; };\n"
          "int *mix(struct Box *a, struct Box *b, int *p) { a->p=p; return b->p; }\n",
          "int run(void) { int x=1; int y=2; struct Box b={&x}; struct Box *u=&b; struct Box *v=u;"
          " int *q=mix(u,v,&y); x=3; return *q; }\n", "SC0405 SC0401", PARITY },
        { "drop disjoint field", job,
          "int run(void) { struct Pair a={1,2}; struct Pair *p=&a; int *q;"
          " { struct Job w={p}; q=&p->y; } return *q-2; }\n", nullptr, PARITY },
        { "drop invalidates survivor", job,
          "int run(void) { struct Pair a={1,2}; struct Pair *p=&a; int *q;"
          " { struct Job w={p}; q=&p->x; } return *q; }\n", "SC0401", PARITY },

        { "shared guard", shared_lock,
          "[[sc::requires_lock(m)]] int bump(void);\n"
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); return bump()-1; }\n", nullptr, FILC_RUNTIME },
        { "missing guard", shared_lock,
          "int run(void) { return bump(); }\n", "SC0703", PARITY },
        { "mutex pointer authority", "void release(ScMutex *p) { sc_mutex_unlock(p); }\n",
          "static ScMutex m; [[sc::guarded_by(m)]] static int g=1;\n"
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); release(&m); g=2; return 0; }\n", "SC0703", PARITY },
        { "joined capture", worker,
          "int run(void) { int x=1; { ScThreadScope s=sc_thread_scope();"
          " sc_thread_scope_spawn(&s,worker,&x); } return x-3; }\n", nullptr, FILC_RUNTIME },
        { "live capture", worker,
          "int run(void) { int x=1; int *p=&x; ScThreadScope s=sc_thread_scope();"
          " sc_thread_scope_spawn(&s,worker,p); *p=4; return 0; }\n", "SC0401", PARITY },
        { "transitive global read", global,
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); int *p=&g;"
          " int v=read_mid(); return *p-v; }\n", "SC0401", PARITY },
        { "transitive global write", global,
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); const int *p=&g;"
          " write_mid(); return *p; }\n", "SC0401", PARITY },
        { "global after last use", global,
          "int run(void) { ScLockGuard k=sc_lock_acquire(&m); const int *p=&g;"
          " int v=*p; write_mid(); return read_mid()-v-1; }\n", nullptr, FILC_RUNTIME },

        /* Without main an indirect call cannot assume the visible target set
         * is exhaustive, even when the only visible target does no stores. */
        { "open indirect store", observe,
          "int run(void) { void (*f)(const int **,const int *)=observe; int x=1; const int *p=&x;"
          " { int y=2; f(&p,&y); } return *p-1; }\n", "SC0405", CLOSED_CONTROL },
        { "visible direct call", observe,
          "int run(void) { int x=1; const int *p=&x; { int y=2; observe(&p,&y); } return *p-1; }\n", nullptr, PARITY },
        { "inferred export", "void keep(const int **out, const int *p) { *out=p; }\n",
          use_store, "SC0405", CLOSED_CONTROL },
        { "explicit export", "void keep(const int *'a *out, const int *'a p) { *out=p; }\n",
          use_store, nullptr, PARITY },
    };
    *count = sizeof cases / sizeof *cases;
    return cases;
}

#endif

// EXPECT: SC0241
/* Drop glue on the heap (ADR 0001): each node of an owned list drops its
 * successor, then its own fields, then is freed. Fil-C traps a double free,
 * a use after free or a free of a bad pointer, so this run checks that the
 * generated glue frees exactly what it owns; it cannot see a leak. The Bag's
 * owned slice stays empty, because Safe C23 has no owned slice constructor
 * yet, so only its null check runs here. tests/drop_glue_test.c checks the
 * order of every drop and that each owned thing is freed. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

[[sc::drop(tok_drop)]] struct Tok { int64_t v; };
static void tok_drop(struct Tok *t) { t->v = 0; }

struct Node {
    struct Tok tok;
    struct Node *_Owned _Nullable next;
};

struct Bag {
    struct Tok[_Slice] _Owned toks;
    struct Node *_Owned _Nullable list;
};

/* Mutually recursive: each one's glue calls the other's. */
struct A { struct B *_Owned _Nullable b; };
struct B { struct A *_Owned _Nullable a; };

__unsafe static struct Node *_Owned _Nullable push(struct Node *_Owned _Nullable head, int64_t v) {
    struct Node *_Owned _Nullable n = (struct Node *_Owned _Nullable)malloc(sizeof(struct Node));
    if (n == nullptr) return head;
    n->tok.v = v;
    n->next = head;
    return n;
}

int main(void) {
    __unsafe {
        struct Node *_Owned _Nullable list = push(push(push(nullptr, 1), 2), 3);
        struct Bag bag = { .list = push(push(nullptr, 5), 6) };
        (void)list;
        (void)bag.list;
        struct A a = { .b = (struct B *_Owned _Nullable)malloc(sizeof(struct B)) };
        if (a.b != nullptr) {
            a.b->a = (struct A *_Owned _Nullable)malloc(sizeof(struct A));
            if (a.b->a != nullptr) a.b->a->b = nullptr;
        }
    }
    return 0;
}

// EXPECT: SC0241
/* Drop on overwrite on the heap (ADR 0002): each assignment in safe code to
 * a place that owns a list frees the old list after the store. Fil-C traps
 * a double free, a use after free or a free of a bad pointer, so this run
 * checks that no overwrite frees what it does not own: a variable moved
 * from (`p = p`, `p = keep(p)`, `bag = keep_bag(bag)`, `p = _Take(p->next)`)
 * frees nothing when written. It cannot see a leak; the M5c glue probes
 * count every drop and tests/drop_overwrite_test.c checks the order of the
 * store and the drop. Backend A empties a moved owned pointer, so only the
 * struct `bag` makes a wrong drop here a double free Fil-C can see. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

struct Node {
    int64_t v;
    struct Node *_Owned _Nullable next;
};

struct Bag {
    struct Node *_Owned _Nullable list;
    struct Node *_Owned _Nullable spare;
};

__unsafe static struct Node *_Owned _Nullable push(struct Node *_Owned _Nullable head, int64_t v) {
    struct Node *_Owned _Nullable n = (struct Node *_Owned _Nullable)malloc(sizeof(struct Node));
    if (n == nullptr) return head;
    n->v = v;
    n->next = head;
    return n;
}

static struct Node *_Owned _Nullable list_of(int64_t v) {
    __unsafe { return push(push(nullptr, v), v + 1); }
}

static struct Node *_Owned _Nullable keep(struct Node *_Owned _Nullable n) { return n; }
static struct Bag keep_bag(struct Bag b) { return b; }

/* A store through a pointer frees the list the slot held. */
static void replace(struct Node *_Owned _Nullable *slot, int64_t v) { *slot = list_of(v); }

int main(void) {
    struct Node *_Owned _Nullable p = list_of(0);
    for (int64_t i = 1; i < 5; i++) {
        p = list_of(i);
    }
    p = p;
    p = keep(p);
    for (int32_t i = 0; i < 3; i++) {
        if (p != nullptr) {
            p = _Take(p->next);
        }
    }
    p = list_of(10);
    replace(&p, 20);

    struct Bag bag = { .list = list_of(30), .spare = nullptr };
    bag.list = list_of(31);
    bag.spare = list_of(32);
    bag = (struct Bag){ .list = list_of(33), .spare = list_of(34) };
    replace(&bag.spare, 35);
    bag = keep_bag(bag);
    return 0;
}

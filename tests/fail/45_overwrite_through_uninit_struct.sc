// EXPECT: SC0301
/* `s.q->a = ...` writes through the pointer s.q holds, so it reads s.q
 * first, and s has no value yet. Reaching the place through a pointer
 * decides whether the old value is dropped, never whether s is checked. */
#include <stdint.h>

[[sc::drop(tok_drop)]] struct Tok { int64_t v; };
static void tok_drop(struct Tok *t) { (void)t; }
struct In { struct Tok a; };
struct S { struct In *q; };

int main(void) {
    struct S s;
    s.q->a = (struct Tok){ .v = 1 };
    return 0;
}

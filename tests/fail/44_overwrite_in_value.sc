// EXPECT: SC0309
/* The value an assignment overwrites is dropped after the store, in a
 * statement of its own; an assignment used as a value has none to run in,
 * so the old token would leak. Assign first, then use the variable. */
#include <stdint.h>

[[sc::drop(tok_drop)]] struct Tok { int64_t v; };
static void tok_drop(struct Tok *t) { (void)t; }
static void eat(struct Tok t) { (void)t.v; }

int main(void) {
    struct Tok t = { .v = 1 };
    eat(t = (struct Tok){ .v = 2 });
    return 0;
}

// EXPECT: SC0239
#include <stdint.h>

[[sc::drop(tok_drop)]] struct Tok { int64_t v; };
static void tok_drop(struct Tok *t) { (void)t; }

/* Arrays of values that need dropping are not supported yet: no backend
 * would drop the elements. */
struct Shelf { struct Tok slots[4]; };

int main(void) { return 0; }

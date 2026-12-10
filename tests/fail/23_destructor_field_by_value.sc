// EXPECT: SC0238
#include <stdint.h>

[[sc::drop(tok_drop)]] struct Tok { int64_t v; };
static void tok_drop(struct Tok *t) { (void)t; }

/* No _Nullable can be written on a field held by value, so the destructor
 * would have no way to release it. */
[[sc::drop(holder_drop)]] struct Holder { struct Tok tok; };
static void holder_drop(struct Holder *h) { (void)h; }

int main(void) { return 0; }

// EXPECT: SC0240
/* An overwrite declares the hidden temporary _sc_new for its right-hand side,
 * which would shadow this variable and read itself. */
#include <stdint.h>
[[sc::drop(tok_drop)]] struct Tok { int64_t v; };
static void tok_drop(struct Tok *t) { sc_print_i64(t->v); }
static struct Tok mk(int64_t v) { return (struct Tok){ .v = v }; }
static struct Tok pass(struct Tok t) { return t; }
int main(void) {
    struct Tok _sc_new = mk(7);
    struct Tok t = mk(1);
    t = pass(_sc_new);
    return 0;
}

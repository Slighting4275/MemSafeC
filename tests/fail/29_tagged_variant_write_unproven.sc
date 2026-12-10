// EXPECT: SC0504
/* Writing a variant with no tag test on the path: poke() wrote the integer
 * variant of a Val whose tag selects the Tok, so its drop ran tok_drop on 99. */
#include <stdint.h>
#include <stddef.h>
[[sc::drop(tok_drop)]] struct Tok { int64_t v; };
void tok_drop(struct Tok *t) { sc_print("tok_drop "); sc_print_i64(t->v); sc_print("\n"); }
enum Kind : uint8_t { K_NUM = 0, K_TOK = 1 };
[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_TOK)]] struct Tok t; }; };
static void poke(struct Val v) { v.n = 99; }
int main(int argc, char **argv) {
    (void)argv;
    struct Val v = { .tag = K_TOK, .t = { .v = argc } };
    poke(v);
    sc_print("end\n");
    return 0;
}

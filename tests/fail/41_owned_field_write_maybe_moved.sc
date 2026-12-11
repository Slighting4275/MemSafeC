// EXPECT: SC0302
/* A whole-variable drop flag does not make a moved-from field writable. */
#include <stdint.h>

[[sc::drop(tok_drop)]] struct Tok { int64_t id; };
static struct Tok mk(void) { return (struct Tok){ .id = 1 }; }
static void tok_drop(struct Tok *t) { (void)t; }

struct S { struct Tok a; };
static void consume(struct S s) { (void)s.a.id; }

int main(int argc, char **argv) {
    (void)argv;
    struct S s = { .a = mk() };
    if (argc > 1) consume(s);
    s.a = mk();
    return 0;
}

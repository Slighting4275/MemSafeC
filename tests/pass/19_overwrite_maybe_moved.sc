/* ADR 0004: the live path drops the old value at the overwrite. The moved
 * path drops it in consume, then drops only the replacement at scope exit. */
#include <stdint.h>

static int64_t trace(int64_t event) {
    __unsafe {
        static int64_t seen;
        if (event != 0) seen = seen * 10 + event;
        return seen;
    }
}

[[sc::drop(tok_drop)]] struct Tok { int64_t id; };
static struct Tok mk(int64_t id) { return (struct Tok){ .id = id }; }
static void tok_drop(struct Tok *t) { (void)trace(t->id); }
static void consume(struct Tok t) { (void)t.id; }

static void probe(bool move, int64_t id) {
    struct Tok t = mk(id);
    if (move) {
        consume(t);
        (void)trace(8);
    }
    t = mk(id + 1);
    (void)trace(9);
}

int main(int argc, char **argv) {
    (void)argv;
    probe(argc != 1, 1);
    probe(argc == 1, 3);
    return trace(0) == (argc == 1 ? 1923894 : 1892394) ? 0 : 1;
}

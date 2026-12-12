/* ADR 0004: the live path drops the old value at the overwrite. The moved
 * path drops it in consume, then drops only the replacement at scope exit. */
#include <stdint.h>

static void trace(int64_t *seen, int64_t event) { *seen = *seen * 10 + event; }

[[sc::drop(tok_drop)]] struct Tok { int64_t id; int64_t *seen; };
static struct Tok mk(int64_t id, int64_t *seen) { return (struct Tok){ .id = id, .seen = seen }; }
static void tok_drop(struct Tok *t) { trace(t->seen, t->id); }
static void consume(struct Tok t) { (void)t.id; }

static void probe(bool move, int64_t id, int64_t *seen) {
    struct Tok t = mk(id, seen);
    if (move) {
        consume(t);
        trace(seen, 8);
    }
    t = mk(id + 1, seen);
    trace(seen, 9);
}

int main(int argc, char **argv) {
    (void)argv;
    int64_t seen = 0;
    probe(argc != 1, 1, &seen);
    probe(argc == 1, 3, &seen);
    return seen == (argc == 1 ? 1923894 : 1892394) ? 0 : 1;
}

/* Tagged unions that safe code may use: a test of the tag through a pointer
 * to const survives calls, a variant written after its test keeps the test,
 * and every initializer names the variant its constant tag selects (or none,
 * leaving the zero tag's integer variant zeroed). */
#include <stddef.h>
#include <stdint.h>

enum Kind : uint8_t { K_NUM = 0, K_PAIR = 1 };

struct Pair { int64_t a; int64_t b; };

[[sc::tagged_by(tag)]] struct Val {
    enum Kind tag;
    union {
        [[sc::when(K_NUM)]] int64_t n;
        [[sc::when(K_PAIR)]] struct Pair pair;
    };
};

static int64_t total(const struct Val *v) {
    switch (v->tag) {
        case K_NUM:
            sc_print("num\n");
            return v->n;
        case K_PAIR:
            sc_print("pair\n");
            return v->pair.a + v->pair.b;
    }
    return 0;
}

static void bump(struct Val *v) {
    if (v->tag == K_NUM) {
        v->n = v->n + 1;
        v->n = v->n * 2;
    }
}

int main(int argc, char **argv) {
    (void)argv;
    struct Val zero = {};
    struct Val num = { .tag = K_NUM, .n = argc + 1 };
    struct Val pair = (struct Val){ .tag = K_PAIR, .pair = { .a = 3, .b = 4 } };
    bump(&num);
    int64_t sum = total(&zero) + total(&num) + total(&pair);
    num = (struct Val){ .tag = K_PAIR, .pair = { .a = 1, .b = 1 } };
    sum += total(&num);
    return sum == 15 ? 0 : 1;
}

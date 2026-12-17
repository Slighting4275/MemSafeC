#include <stdint.h>

[[sc::packed]] struct Packed { uint8_t tag; uint64_t word; };
struct Nested { uint8_t prefix; struct Packed packed; uint64_t tail; };
struct Large { uint64_t first; uint64_t second; uint64_t third; };
struct Huge { uint64_t words[8200]; };

static int64_t observe_address(const void *p) {
    volatile int64_t zero = 0;
    return p != nullptr ? zero : -1;
}

static int64_t observe_call(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e,
                            uint64_t f, uint64_t g, uint64_t h, uint8_t i, uint16_t j, uint64_t k) {
    volatile uint64_t last = k;
    return (a == 1 && b == 2 && c == 3 && d == 4 && e == 5 && f == 6 && g == 7 &&
            h == 8 && i == 9 && j == 10 && last == 11) ? 66 : -1;
}

static int64_t observe_copy(struct Large a) {
    volatile uint64_t first = a.first;
    return (int64_t)(first+a.second+a.third);
}

static struct Large make_large(uint64_t x) {
    return (struct Large){x, x+1, x+2};
}

static int64_t observe_parameter(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e,
                                 uint64_t f, uint64_t g, uint64_t h, uint64_t i, uint64_t j) {
    if (a+b+c+d+e+f+g+h+i != 45 || j != 10) return -1;
    return observe_address(&j);
}

static int64_t large_frame(uint64_t n) {
    uint64_t words[520] = {};
    words[519u] = n;
    if (words[0u] != 0 || words[519u] != 19) return -1;
    return observe_address(&words[519u]);
}

static void record(int64_t n) { sc_print_i64(n); sc_print("\n"); }

int main(void) {
    uint8_t small = 3;
    uint16_t half = 5;
    uint32_t word = 7;
    uint64_t wide = 11;
    struct Packed packed[2] = {{1, 13}, {2, 17}};
    struct Nested nested = {0, {3, 19}, 23};
    record(observe_address(&small));
    record(observe_address(&half));
    record(observe_address(&word));
    record(observe_address(&wide));
    record(observe_address(&packed[0u].tag));
    record(observe_address(&packed[1u].tag));
    record(observe_address(&nested));
    record(observe_address(&nested.packed.tag));
    record(observe_address(&nested.tail));
    record(observe_parameter(1,2,3,4,5,6,7,8,9,10));
    record(observe_call(1,2,3,4,5,6,7,8,9,10,11));
    record(large_frame(19));
    record(observe_copy((struct Large){21, 22, 23}));
    struct Large returned = make_large(21);
    if (returned.second != 22 || returned.third != 23) return 4;
    record((int64_t)returned.first);

    arena A {
        uint8_t *a = arena_alloc(A, uint8_t);
        uint16_t *b = arena_alloc(A, uint16_t);
        uint32_t *c = arena_alloc(A, uint32_t);
        uint64_t *d = arena_alloc(A, uint64_t);
        struct Packed *p = arena_alloc(A, struct Packed);
        struct Nested *n = arena_alloc(A, struct Nested);
        struct Huge *h = arena_alloc(A, struct Huge);
        uint64_t *after = arena_alloc(A, uint64_t);
        if (*a || *b || *c || *d || p->word || n->tail || h->words[8199u] || *after) return 1;
        *a = small;
        *b = half;
        *c = word;
        *d = wide;
        p->word = packed[1u].word;
        n->tail = nested.tail;
        h->words[8199u] = 29;
        *after = 31;
        if (*a != 3 || *b != 5 || *c != 7 || *d != 11 || p->word != 17 ||
            n->tail != 23 || h->words[8199u] != 29 || *after != 31) return 2;
        record(observe_address(a));
        record(observe_address(b));
        record(observe_address(c));
        record(observe_address(d));
        record(observe_address(p));
        record(observe_address(n));
        record(observe_address(&h->words[0u]));
        record(observe_address(after));
        arena reset A;
        uint64_t *fresh = arena_alloc(A, uint64_t);
        if (*fresh != 0) return 3;
        record(observe_address(fresh));
    }
    return 0;
}

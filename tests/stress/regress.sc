/* M5d regression probes for native bugs found by the stress suite. Each line
 * has one exact expected value on every backend (tests/stress/regress.expected). */
#include <stdint.h>
#include <stddef.h>

struct Pair {
    int64_t a;
    double b;
};

struct Outer {
    uint32_t tag;
    struct Pair inner;
    int16_t tail[3];
};

struct Blob {
    uint8_t bytes[100000];
    uint64_t last;
};

struct Cell {
    uint64_t v;
    struct Cell *_Nullable next;
};

static struct Outer outer_make(int64_t k) {
    return (struct Outer){ .tag = 7, .inner = { .a = k, .b = 0.5 }, .tail = { 1, -2, 3 } };
}

static int bool_return(int value) {
    return !value;
}

static int64_t outer_sum(struct Outer o) {
    return (int64_t)o.tag + o.inner.a + (int64_t)(o.inner.b * 4.0) + o.tail[0] + o.tail[1] + o.tail[2];
}

int main(int argc, char **argv) {
    (void)argv;
    uint64_t k = (uint64_t)argc - 1U;

    /* 1. (double)u64 and (uint64_t)double at and above 2^63 */
    uint64_t us[6] = { 9223372036854775807ULL, 9223372036854775808ULL, 9223372036854776833ULL,
                       9223372036854777857ULL, 18446744073709549568ULL, 18446744073709551615ULL };
    for (size_t i = 0; i < 6; ++i) {
        double d = (double)(us[i] + k);
        sc_print("u2d ");
        sc_print_hex64(sc_bit_cast(uint64_t, d));
        if (d < 18446744073709551616.0) {
            sc_print(" ");
            sc_print_u64((uint64_t)d);
        }
        sc_print("\n");
    }

    /* 2. Array-to-pointer decay in built-in arguments */
    uint8_t a[32] = {};
    uint8_t b[32] = {};
    sc_memset(a, 9, 32);
    sc_memcpy(b, a, 32);
    b[31] = (uint8_t)(10U + k);
    sc_print("decay ");
    sc_print_i64(sc_memcmp(a, b, 31));
    sc_print(" ");
    sc_print_i64(sc_memcmp(a, b, 32) < 0 ? -1 : 1);
    sc_print("\n");

    /* 3. Compound literals assigned, passed and returned (nested aggregates) */
    struct Outer o = {};
    o = (struct Outer){ .tag = 3, .inner = { .a = 40, .b = 1.25 }, .tail = { 5, 6, 7 } };
    struct Outer r = outer_make(100);
    sc_print("clit ");
    sc_print_i64(outer_sum(o));
    sc_print(" ");
    sc_print_i64(outer_sum(r));
    sc_print(" ");
    sc_print_i64(outer_sum((struct Outer){ .tag = 1, .inner = { .a = -9, .b = 2.0 } }));
    sc_print("\n");
    (struct Pair){ .a = 1 } = (struct Pair){ .a = 2 };
    sc_print("c23 ");
    sc_print_i64(((int){ 40 } += 1) + bool_return(0));
    sc_print("\n");
    int matrix[2][3] = { 1, 2, 3, 4, 5, 6 };
    static const int table[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
    sc_print("matrix ");
    sc_print_i64(matrix[1][2]);
    sc_print(" ");
    sc_print_i64(table[0][2]);
    sc_print("\n");

    /* 4. Arenas larger than one 64 KiB chunk, and one allocation larger than a chunk */
    uint64_t total = 0;
    arena A {
        struct Cell *_Nullable head = nullptr;
        for (uint64_t i = 0; i < 20000; ++i) {
            struct Cell *c = arena_alloc(A, struct Cell);
            c->v = i * 3U + k;
            c->next = head;
            head = c;
        }
        struct Blob *big = arena_alloc(A, struct Blob);
        big->bytes[99999] = 77;
        big->last = 5;
        /* A loop condition does not narrow `p` (SC0501), so the body tests it. */
        for (const struct Cell *_Nullable p = head; p != nullptr;) {
            if (p != nullptr) {
                total += p->v;
                p = p->next;
            }
        }
        total += big->bytes[99999] + big->last + big->bytes[0];
    }
    sc_print("arena ");
    sc_print_u64(total);
    sc_print("\n");
    return 0;
}

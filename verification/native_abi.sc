#include <stdint.h>

struct Pair { uint64_t a; uint64_t b; };
struct Mixed { uint64_t number; double value; };
struct Hfa { float values[3]; };
struct Nested { struct Mixed mixed; struct Pair tail; };
[[sc::packed]] struct Packed { uint8_t tag; uint64_t word; };

static struct Pair echo_pair(struct Pair x) { return x; }
static struct Hfa echo_hfa(struct Hfa x) { return x; }
static struct Nested echo_nested(struct Nested x) { return x; }
static struct Packed echo_packed(struct Packed x) { return x; }
static struct Mixed return_mixed(void) { return (struct Mixed){23, 1.5}; }

static uint64_t mixed_integer(struct Mixed x) {
    volatile uint64_t n = x.number;
    return n;
}

static uint64_t mixed_fp(struct Mixed x) {
    volatile double value = x.value;
    return sc_bit_cast(uint64_t, value);
}

static uint32_t hfa_bits(struct Hfa x) {
    volatile float positive = x.values[2u];
    return sc_bit_cast(uint32_t, positive);
}

static uint32_t hfa_fallback(double a, double b, double c, double d, double e, double f, double g, double h,
                             float prefix, struct Hfa aggregate, float suffix, double last) {
    volatile double end = last;
    if (a+b+c+d+e+f+g+h != 36.0 || prefix != 9.0f || suffix != 10.0f || end != 11.0 ||
        aggregate.values[0u] != 1.0f || aggregate.values[1u] != 2.0f) return 0;
    return sc_bit_cast(uint32_t, aggregate.values[2u]);
}

static uint64_t nested_call(uint64_t n) {
    volatile uint64_t value = n;
    return value + 7;
}

static uint64_t spill_pressure(uint64_t seed, const uint64_t *external) {
    uint64_t objects[72] = {};
    objects[71u] = 31;
    const uint64_t *local = &objects[71u];
    uint64_t a = nested_call(seed);
    uint64_t b = nested_call(seed+1);
    uint64_t c = nested_call(seed+2);
    uint64_t d = nested_call(seed+3);
    uint64_t e = nested_call(seed+4);
    uint64_t f = nested_call(seed+5);
    uint64_t g = nested_call(seed+6);
    uint64_t h = nested_call(seed+7);
    uint64_t i = nested_call(seed+8);
    uint64_t j = nested_call(seed+9);
    uint64_t k = nested_call(seed+10);
    uint64_t l = nested_call(seed+11);
    uint8_t narrow = (uint8_t)nested_call(seed+12);
    double wide = (double)nested_call(seed+13)+0.5;
    float small = (float)nested_call(seed+14);
    uint64_t last = nested_call(l);
    return a+b+c+d+e+f+g+h+i+j+k+l+narrow+(uint64_t)wide+(uint64_t)small+last+*local+*external;
}

static int release_arena(void) {
    arena A {
        uint64_t *value = arena_alloc(A, uint64_t);
        *value = 19;
        if (*value != 19) return 1;
        sc_print("arena live\n");
        arena reset A;
        uint64_t *new_value = arena_alloc(A, uint64_t);
        if (*new_value != 0) return 2;
    }
    return 0;
}

int main(void) {
    struct Pair pair = echo_pair((struct Pair){11, 13});
    struct Hfa h = echo_hfa((struct Hfa){{1.0f, 2.0f, 3.0f}});
    struct Mixed m = return_mixed();
    struct Nested nest = echo_nested((struct Nested){m, pair});
    struct Packed packed = echo_packed((struct Packed){5, 29});
    if (pair.a != 11 || pair.b != 13 || h.values[0u] != 1.0f || h.values[1u] != 2.0f || h.values[2u] != 3.0f) return 1;
    if (m.number != 23 || m.value != 1.5 || packed.tag != 5 || packed.word != 29) return 2;
    if (nest.mixed.number != 23 || nest.mixed.value != 1.5 || nest.tail.a != 11 || nest.tail.b != 13) return 3;
    if (mixed_integer(m) != 23 || mixed_fp(m) != 0x3ff8000000000000ull || hfa_bits(h) != 0x40400000u) return 4;
    if (hfa_fallback(1.0,2.0,3.0,4.0,5.0,6.0,7.0,8.0,9.0f,h,10.0f,11.0) != 0x40400000u) return 5;
    uint64_t external = 37;
    if (spill_pressure(3, &external) != 351) return 6;
    if (release_arena() != 0) return 7;
    sc_print("native ABI ok\n");
    return 0;
}

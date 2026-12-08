#include <stddef.h>
#include <stdint.h>

static uint64_t leaf(uint64_t n) { return n * 3U + 1U; }
static uint64_t near_leaf(uint64_t n) { return leaf(n) ^ 1U; }

static uint64_t loop_leaf(const uint32_t[_Slice] s) {
    uint64_t result = 0;
    for (size_t i = 0; i < s.len; ++i) result += leaf(s[i]);
    return result;
}

static uint64_t loop_near_leaf(const uint32_t[_Slice] s) {
    uint64_t result = 0;
    for (size_t i = 0; i < s.len; ++i) result += near_leaf(s[i]);
    return result;
}

static uint32_t proven(const uint32_t[_Slice] s, size_t i) {
    if (i < s.len) return s[i];
    return 17;
}

static uint32_t proof_caller(const uint32_t[_Slice] s, size_t i) { return proven(s, i); }

static uint64_t volatile_load(const volatile uint64_t *p) { return *p; }
static uint64_t volatile_caller(const volatile uint64_t *p) { return volatile_load(p); }
static uint64_t volatile_local(uint64_t value) {
    const volatile uint64_t stored = value;
    return leaf(volatile_caller(&stored));
}

static uint64_t recursive(uint64_t n) { return n == 0 ? 1 : n * recursive(n - 1); }
static uint64_t second(uint64_t n);
static uint64_t first(uint64_t n) { return n == 0 ? 1 : 1 + second(n - 1); }
static uint64_t second(uint64_t n) { return n == 0 ? 2 : 1 + first(n - 1); }

static uint64_t large(uint64_t n) {
    n = (n * 3U) ^ (n >> 7); n = (n * 5U) ^ (n >> 6); n = (n * 7U) ^ (n >> 5);
    n = (n * 3U) ^ (n >> 7); n = (n * 5U) ^ (n >> 6); n = (n * 7U) ^ (n >> 5);
    n = (n * 3U) ^ (n >> 7); n = (n * 5U) ^ (n >> 6); n = (n * 7U) ^ (n >> 5);
    n = (n * 3U) ^ (n >> 7); n = (n * 5U) ^ (n >> 6); n = (n * 7U) ^ (n >> 5);
    n = (n * 3U) ^ (n >> 7); n = (n * 5U) ^ (n >> 6); n = (n * 7U) ^ (n >> 5);
    n = (n * 3U) ^ (n >> 7); n = (n * 5U) ^ (n >> 6); n = (n * 7U) ^ (n >> 5);
    n = (n * 3U) ^ (n >> 7); n = (n * 5U) ^ (n >> 6); n = (n * 7U) ^ (n >> 5);
    n = (n * 3U) ^ (n >> 7); n = (n * 5U) ^ (n >> 6); n = (n * 7U) ^ (n >> 5);
    return n;
}

static uint64_t retained(uint64_t n) { return recursive(n) + first(n) + large(n); }

static uint64_t stack_args(uint64_t a, uint64_t b, uint64_t c, uint64_t d,
                          uint64_t e, uint64_t f, uint64_t g, uint64_t h, int32_t i) {
    return a + b + c + d + e + f + g + h + (uint64_t)(int64_t)i;
}

static float float_return(float x) { return x + 1.5f; }
static void write_value(uint64_t *p, uint64_t value) { *p = value; }

struct Pair { uint64_t left; uint64_t right; };
static struct Pair aggregate_return(uint64_t x) { return (struct Pair){x, x + 2U}; }

static uint64_t abi_caller(uint64_t n) {
    uint64_t out = 0;
    write_value(&out, stack_args(n, 2, 3, 4, 5, 6, 7, 8, -9));
    struct Pair p = aggregate_return(out);
    return p.right + (uint64_t)float_return(2.5f);
}

static int64_t mark(int64_t increment) {
    sc_write_stdout("A", 1);
    return increment;
}

static int64_t ordered(const int64_t[_Slice] s, size_t i, int64_t increment, int64_t divisor) {
    sc_write_stdout("B", 1);
    int64_t value = s[i];
    sc_write_stdout("O", 1);
    value += increment;
    sc_write_stdout("D", 1);
    return value / divisor;
}

static int64_t ordered_caller(const int64_t[_Slice] s, size_t i, int64_t increment, int64_t divisor) {
    int64_t result = ordered(s, i, mark(increment), divisor);
    sc_write_stdout("F\n", 2);
    return result;
}

int main(int argc, char **argv) {
    if (argc == 1) {
        const uint32_t data[4] = {1, 2, 3, 4};
        const uint32_t[_Slice] s = data[0..4];
        if (loop_leaf(s) != 34 || loop_near_leaf(s) != 34) return 2;
        if (proof_caller(s, 2) != 3 || proof_caller(s, 5) != 17) return 3;
        if (retained(0) != 2 || retained(1) != 14666674199711732ULL) return 4;
        if (abi_caller(1) != 33) return 5;
        if (volatile_local(1) != 4) return 7;
        return 0;
    }
    if (argc != 2) return 6;
    char mode = argv[1][0];
    const int64_t data[2] = {1, 7};
    const int64_t[_Slice] s = data[0..2];
    size_t index = mode == 'b' ? 2U : 0U;
    int64_t increment = (mode == 'o' || mode == 'b') ? 9223372036854775807LL : 8;
    int64_t divisor = mode == 's' ? 3 : 0;
    return (int)ordered_caller(s, index, increment, divisor);
}

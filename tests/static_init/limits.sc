#include <stddef.h>
#include <stdint.h>

/* The <stdint.h> limits: exact types, and one value in every place a constant
 * can stand. Types are checked while compiling, for each target. */

#define HAS_TYPE(x, T) static_assert(_Generic((x), T: true, default: false))
HAS_TYPE(INT8_MIN, int);
HAS_TYPE(INT8_MAX, int);
HAS_TYPE(UINT8_MAX, int);
HAS_TYPE(INT16_MIN, int);
HAS_TYPE(INT16_MAX, int);
HAS_TYPE(UINT16_MAX, int);
HAS_TYPE(INT32_MIN, int32_t);
HAS_TYPE(INT32_MAX, int32_t);
HAS_TYPE(UINT32_MAX, uint32_t);
HAS_TYPE(INT64_MIN, int64_t);
HAS_TYPE(INT64_MAX, int64_t);
HAS_TYPE(UINT64_MAX, uint64_t);
HAS_TYPE(SIZE_MAX, size_t);
HAS_TYPE(PTRDIFF_MIN, ptrdiff_t);
HAS_TYPE(PTRDIFF_MAX, ptrdiff_t);
HAS_TYPE(&(int64_t){ INT64_MIN }, int64_t *);

#if INT8_MIN != -128 || INT8_MAX != 127 || UINT8_MAX != 255 || INT16_MIN != -32768 || INT16_MAX != 32767 || \
    UINT16_MAX != 65535 || INT32_MIN != -2147483648 || INT32_MAX != 2147483647 || UINT32_MAX != 4294967295 || \
    INT64_MIN + INT64_MAX != -1 || INT64_MIN >= 0 || UINT64_MAX != 18446744073709551615U || \
    SIZE_MAX != UINT64_MAX || PTRDIFF_MIN != INT64_MIN || PTRDIFF_MAX != INT64_MAX
#error A limit is wrong in #if.
#endif
static_assert(INT64_MIN + INT64_MAX == -1 && INT32_MIN + INT32_MAX == -1 && PTRDIFF_MIN + PTRDIFF_MAX == -1);
static_assert(UINT64_MAX + 1 == 0 && UINT32_MAX + 1 == 0 && SIZE_MAX + 1 == 0 && UINT8_MAX + 1 == 256);

enum Edge : int64_t { LOWEST = INT64_MIN, LOW = INT32_MIN, SMALL = INT8_MIN, NEXT, HIGHEST = INT64_MAX };
enum Narrow : int32_t { FLOOR = INT32_MIN, CEILING = INT32_MAX };

struct Range { int64_t low; int64_t high; int8_t narrow[2]; };

static const int64_t lowest = INT64_MIN;
static const int32_t low = INT32_MIN;
static const ptrdiff_t distance = PTRDIFF_MIN;
static const uint64_t top = UINT64_MAX;
static const auto inferred = INT64_MIN;
static constexpr int64_t FIXED = INT64_MIN;
static const struct Range range = { INT64_MIN, INT64_MAX, { INT8_MIN, INT8_MAX } };
static const double as_double = INT64_MIN;
static const int64_t negated = -INT64_MAX;

static int check(int id, bool ok) {
    if (!ok) {
        sc_print_i64(id);
        sc_print(" ");
    }
    return ok ? 0 : 1;
}

/* Hides a value from constant folding. */
static int64_t same(int64_t x, int argc) { return x + argc - argc; }

static int classify(int64_t x) {
    switch (x) {
        case INT64_MIN: return 1;
        case INT32_MIN: return 2;
        case INT32_MAX: return 3;
        case INT64_MAX: return 4;
        default: return 0;
    }
}

int main(int argc, char *argv[]) {
    (void)argv;
    int bad = check(1, lowest < 0 && lowest == INT64_MIN && lowest + 1 == -INT64_MAX && lowest == FIXED);
    bad += check(2, low == INT32_MIN && (int64_t)low == -2147483648LL && distance == PTRDIFF_MIN);
    bad += check(3, top == UINT64_MAX && top == SIZE_MAX && ~top == 0 && inferred == INT64_MIN && sizeof(inferred) == 8);
    bad += check(4, range.low == INT64_MIN && range.high == INT64_MAX && range.narrow[0] == INT8_MIN &&
                    range.narrow[1] == INT8_MAX);
    bad += check(5, as_double == -9223372036854775808.0 && negated == INT64_MIN + 1);
    bad += check(6, LOWEST == INT64_MIN && LOW == INT32_MIN && SMALL == INT8_MIN && NEXT == -127 && HIGHEST == INT64_MAX);
    bad += check(7, FLOOR == INT32_MIN && CEILING == INT32_MAX);
    bad += check(8, classify(same(INT64_MIN, argc - 1)) == 1 && classify(same(INT32_MIN, argc)) == 2 &&
                    classify(same(INT32_MAX, argc)) == 3 && classify(same(INT64_MAX, 0)) == 4 && classify(argc) == 0);
    uint8_t cells[UINT8_MAX] = {};
    cells[INT8_MAX] = UINT8_MAX;
    bad += check(9, sizeof(cells) == 255 && cells[INT8_MAX] == 255);
    int8_t i8 = INT8_MIN;
    int16_t i16 = INT16_MIN;
    uint16_t u16 = UINT16_MAX;
    uint32_t u32 = UINT32_MAX;
    size_t size = SIZE_MAX;
    ptrdiff_t gap = PTRDIFF_MAX;
    bad += check(10, i8 == -128 && i16 == -32768 && u16 == 65535 && u32 == 4294967295U && size == ~(size_t)0);
    bad += check(11, gap == INT64_MAX && (uint64_t)gap + 1 == (uint64_t)INT64_MIN && INT16_MAX - INT16_MIN == UINT16_MAX);
    /* Promoted operands keep their signedness. */
    bad += check(12, -argc < INT8_MAX && -argc < UINT8_MAX && -argc < UINT16_MAX && -argc > INT64_MIN);
    int64_t lowest_local = INT64_MIN;
    sc_print_i64(lowest_local);
    sc_print(" ");
    sc_print_i64(INT32_MIN);
    sc_print(" ");
    sc_print_u64(UINT64_MAX);
    sc_print(bad == 0 ? " limits ok" : " bad");
    return bad;
}

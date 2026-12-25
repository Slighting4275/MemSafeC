#include <stddef.h>
#include <stdint.h>

/* Every static initializer here is an arithmetic constant. A backend that
 * cannot evaluate one must reject it: storing zero would fail a check below. */

enum Level : uint8_t { LOW = 4, HIGH };

struct Inner { int16_t grid[2][2]; };
struct Record {
    uint8_t narrow;
    float ratio;
    double wide;
    unsigned low : 3;
    int high : 5;
    struct Inner inner;
    char name[8];
    bool ready;
};

static const int a = 7;
static const int b = a + 1;
static const long long chain = (long long)b * b - a;
const int shared = b * 2;
static constexpr int COUNT = 3;
static const int from_constexpr = COUNT + b;
static const int from_enum = HIGH;
static const enum Level level = HIGH;
static const auto inferred = b;

static const uint8_t u8_wrap = 300;
static const uint8_t u8_negative = -1;
static const int8_t i8_wrap = 128;
static const int8_t i8_minimum = -128;
static const uint16_t u16_wrap = 65537;
static const uint16_t u16_negative = -2;
static const int16_t i16_wrap = 40000;
static const uint32_t u32_negative = -1;
static const uint32_t u32_wrap = 4294967298ULL;
static const int32_t i32_wrap = 4294967295U;
static const uint64_t u64_negative = -1;
static const int64_t i64_minimum = -9223372036854775807LL - 1;
static const uint64_t shifted = 1ULL << 40;
static const int quotient = 7 / 2 % 2;
static const int after_wrap = u8_wrap + 1;
static const _BitInt(5) bits_wrap = 17;

static const float f_int = 5;
static const double d_negative = -3;
static const float f_literal = 1.5;
static const float f_rounded = 16777217;
static const double d_unsigned = 18446744073709551615ULL;
static const double d_quotient = 1.0 / 4;
static const float f_ref = f_int + a;
static const double d_cast = (double)a / 2;
static const int truncated = (int)3.9;
static const double negative_zero = -0.0;
static const double choice = true ? 1 : 2.5;

static const uint8_t bytes[3] = { 300, -1, a };
static const float ratios[3] = { 5, -3, 1.5 };
static const struct Record record = {
    .narrow = 511, .ratio = 9, .wide = -a, .low = 9, .high = 17,
    .inner = { { { 1, -2 }, { 65535, b } } }, .name = "abc", .ready = true,
};

static int check(int id, bool ok) {
    if (!ok) sc_print_i64(id);
    return ok ? 0 : 1;
}

static int check_locals(void) {
    static const int local = shared + 1;
    static const int shadow = local * 2;
    static const uint8_t narrow = shadow * 100;
    static const float ratio = local;
    static const int values[2] = { local, shadow };
    return check(100, local == 17) + check(101, shadow == 34) + check(102, narrow == 72) + check(103, ratio == 17.0f) +
           check(104, values[0] == 17 && values[1] == 34);
}

int main(void) {
    int bad = check(1, b == 8) + check(2, chain == 57) + check(3, shared == 16) + check(4, from_constexpr == 11) +
              check(5, from_enum == 5) + check(6, level == HIGH) + check(7, inferred == 8);
    bad += check(10, u8_wrap == 44) + check(11, u8_negative == 255) + check(12, i8_wrap == -128) +
           check(13, i8_minimum == -128) + check(14, u16_wrap == 1) + check(15, u16_negative == 65534) +
           check(16, i16_wrap == -25536) + check(17, u32_negative == 4294967295U) + check(18, u32_wrap == 2) +
           check(19, i32_wrap == -1) + check(20, u64_negative == 18446744073709551615ULL) +
           check(21, i64_minimum < -9223372036854775807LL) + check(22, shifted == 1099511627776ULL) +
           check(23, quotient == 1) + check(24, after_wrap == 45) + check(25, bits_wrap == -15);
    bad += check(30, f_int == 5.0f) + check(31, d_negative == -3.0) + check(32, f_literal == 1.5f) +
           check(33, f_rounded == 16777216.0f) + check(34, d_unsigned == 18446744073709551616.0) +
           check(35, d_quotient == 0.25) + check(36, f_ref == 12.0f) + check(37, d_cast == 3.5) +
           check(38, truncated == 3) + check(39, 1.0 / negative_zero < 0.0) + check(40, choice == 1.0);
    bad += check(50, bytes[0] == 44 && bytes[1] == 255 && bytes[2] == 7) +
           check(51, ratios[0] == 5.0f && ratios[1] == -3.0f && ratios[2] == 1.5f) +
           check(52, record.narrow == 255 && record.ratio == 9.0f && record.wide == -7.0) +
           check(53, record.low == 1 && record.high == -15) +
           check(54, record.inner.grid[0][1] == -2 && record.inner.grid[1][0] == -1 && record.inner.grid[1][1] == 8) +
           check(55, record.name[0] == 'a' && record.name[2] == 'c' && record.name[3] == 0 && record.ready);
    bad += check_locals();
    if (bad != 0) return 1;
    sc_print("static values ok");
    return 0;
}

#include <stddef.h>
#include <stdint.h>

static int64_t widening(const int32_t[_Slice] s, size_t repeats, int64_t sum) {
    for (size_t rep = 0; rep < repeats; ++rep) {
        for (size_t i = 0; i < s.len; ++i) {
            sum += (int64_t)s[i] * 3 + 1;
        }
    }
    return sum;
}

static uint64_t unsigned_widening(const uint32_t[_Slice] s, uint64_t sum) {
    for (size_t i = 0; i < s.len; i++) sum = sum + s[i];
    return sum;
}

static int32_t signed_sum(const int32_t[_Slice] s, int32_t sum) {
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static uint64_t ulong_sum(const uint64_t[_Slice] s, uint64_t sum) {
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static void inplace(uint32_t[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) s[i] = (s[i] ^ 3U) + 1U;
}

void possible_overlap(uint32_t[_Slice] dst, const uint32_t[_Slice] src) {
    if (dst.len > src.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = src[i];
}

int64_t escaped_accumulator(const int32_t[_Slice] s) {
    int64_t acc = 0;
    __unsafe { int64_t *p = &acc; *p = 1; }
    for (size_t i = 0; i < s.len; ++i) acc += s[i];
    return acc;
}

int64_t unproven(const int32_t[_Slice] count, const int32_t[_Slice] s) {
    int64_t acc = 0;
    for (size_t i = 0; i < count.len; ++i) acc += s[i];
    return acc;
}

int64_t strided(const int32_t[_Slice] s) {
    int64_t acc = 0;
    for (size_t i = 0; i < s.len; i += 2) acc += s[i];
    return acc;
}

int64_t divide(const int32_t[_Slice] s, int32_t denom) {
    int64_t acc = 0;
    for (size_t i = 0; i < s.len; ++i) acc += s[i] / denom;
    return acc;
}

int64_t narrow_product(const int32_t[_Slice] s) {
    int64_t acc = 0;
    for (size_t i = 0; i < s.len; ++i) acc += (int64_t)(s[i] * 3);
    return acc;
}

static int32_t identity(int32_t value) { return value; }

int64_t call_in_body(const int32_t[_Slice] s) {
    int64_t acc = 0;
    for (size_t i = 0; i < s.len; ++i) acc += identity(s[i]);
    return acc;
}

int64_t volatile_input(const volatile int32_t[_Slice] s) {
    int64_t acc = 0;
    for (size_t i = 0; i < s.len; ++i) acc += s[i];
    return acc;
}

int main(void) {
    int32_t source[18] = { 0, -2147483647 - 1, 2147483647, -7, 11, -13, 17, -19,
                            23, -29, 31, -37, 41, -43, 47, -53, 59, -61 };
    int64_t expected = 9;
    for (size_t n = 0; n < 18; ++n) {
        const int32_t[_Slice] s = source[1..(n + 1)];
        if (widening(s, 2, 9) != expected) return 1;
        if (n < 17) expected += 2 * ((int64_t)source[n + 1] * 3 + 1);
    }
    const int32_t[_Slice] signed_slice = source[1..5];
    if (signed_sum(signed_slice, 2147483647) != -2147483646) return 2;

    uint32_t values[6] = { 12, 0, 4294967295U, 7, 8, 10 };
    uint64_t max = (uint64_t)-1;
    {
        const uint32_t[_Slice] s = values[1..6];
        if (unsigned_widening(s, max - 3) != 4294967316ULL) return 3;
    }
    {
        uint32_t[_Slice] s = values[1..6];
        inplace(s);
    }
    if (values[0] != 12 || values[1] != 4 || values[2] != 4294967293U ||
        values[3] != 5 || values[4] != 12 || values[5] != 10) return 4;
    uint64_t wide[4] = { max, 11, 14, 7 };
    const uint64_t[_Slice] ws = wide[0..4];
    if (ulong_sum(ws, max - 1) != 29) return 5;
    return 0;
}

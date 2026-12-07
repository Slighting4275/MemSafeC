#include <stddef.h>
#include <stdint.h>

static uint64_t wide_product(const uint64_t[_Slice] a, const uint64_t[_Slice] b) {
    if (a.len > b.len) return 0;
    uint64_t acc = 13;
    for (size_t i = 0; i < a.len; ++i) acc += a[i] * b[i];
    return acc;
}

static uint64_t mixed_width(const uint64_t[_Slice] a, const uint32_t[_Slice] b) {
    if (a.len > b.len) return 0;
    uint64_t acc = 19;
    for (size_t i = 0; i < a.len; ++i) acc += a[i] ^ (uint64_t)b[i];
    return acc;
}

static uint64_t signed_widen_bits(const int32_t[_Slice] s) {
    uint64_t acc = 0;
    for (size_t i = 0; i < s.len; ++i) acc += (int64_t)s[i] ^ 0x123456789ULL;
    return acc;
}

static void narrow_product(uint32_t[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) s[i] = 7U - ((s[i] * 0xfedcba98U) ^ 0x8005U);
}

/* Nineteen distinct broadcasts exceed either register bank. A backend
 * must still execute both full groups and the tail with the scalar loop. */
static uint32_t pressure(const uint32_t[_Slice] s) {
    uint32_t acc = 0;
    for (size_t i = 0; i < s.len; ++i) {
        acc += ((((((((((((((((((s[i] ^ 1U) + 2U) ^ 3U) + 4U) ^ 5U) + 6U) ^ 7U) + 8U)
                                   ^ 9U) + 10U) ^ 11U) + 12U) ^ 13U) + 14U) ^ 15U) + 16U) ^ 17U) + 18U) ^ 19U;
    }
    return acc;
}

int main(void) {
    uint64_t a[3] = { 0x1234567890abcdefULL, 0x100000001ULL, 0xffeeddccbbaa9988ULL };
    uint64_t b[3] = { 0xfedcba0987654321ULL, 0xffffffff00000002ULL, 0xdeadbeef01234567ULL };
    uint32_t c[3] = { 0xffffffffU, 0x80000000U, 17U };
    const uint64_t[_Slice] av = a[0..3];
    const uint64_t[_Slice] bv = b[0..3];
    const uint32_t[_Slice] cv = c[0..3];
    if (wide_product(av, bv) != 0xc0074909e7f38696ULL) return 1;
    if (mixed_width(av, cv) != 0x12233446aafecbbdULL) return 2;

    int32_t d[5] = { -2147483647 - 1, 2147483647, -1, 12, -7 };
    const int32_t[_Slice] dv = d[0..5];
    if (signed_widen_bits(dv) != 0xfffffffedcba986aULL) return 3;

    uint32_t e[5] = { 0, 1, 0xfffU, 0xfffffffeU, 0xffffffffU };
    {
        const uint32_t[_Slice] ev = e[0..5];
        if (pressure(ev) != 0x1129U) return 4;
    }
    {
        uint32_t[_Slice] ev = e[0..5];
        narrow_product(ev);
    }
    if (e[0] != 0xffff8002U || e[1] != 0x123c56aU || e[2] != 0x3333ba9aU ||
        e[3] != 0xfdb9f532U || e[4] != 0xfedc3a9aU) return 5;
    return 0;
}

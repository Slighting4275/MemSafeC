#include "calls.h"

int pressure(int64_t p0, int64_t p1, int64_t p2,
             int64_t p3, int64_t p4, int64_t p5,
             int64_t p6, int64_t p7, int64_t p8,
             int64_t p9, int64_t p10, int64_t p11,
             int64_t p12, int64_t p13, int64_t p14,
             int64_t p15, int64_t p16, int64_t p17, double fraction, const int32_t[_Slice] held) {
    int64_t val = p0 + 11;
    volatile int marker = gate(val);
    volatile int alternate = (int)(p0 ^ p1 ^ p2 ^ p3 ^ p4 ^ p5 ^ p6 ^ p7);
    volatile int total = (int)(p0 + p1 + p2 + p3 + p4 + p5 + p6 + p7 + p8 + p9 + p10 + p11 + p12 + p13 + p14 + p15 + p16 + p17
                               + (int64_t)fraction + val + marker + held[0] + (int64_t)held.len);
    return total + alternate; /* M17B_DEAD */
}

int64_t partial(const int32_t[_Slice] input) {
    const int32_t[_Slice] window = input[1..input.len];
    volatile int first = window[0] + (int)window.len; /* M17B_FULL */
    volatile int length = (int)window.len; /* M17B_PARTIAL */
    return first + length;
}

int64_t constant_window(const int32_t[_Slice] input, size_t start) {
    const int32_t[_Slice] known = input[0..4];
    volatile int64_t sum = 0;
    for (size_t i = start; i < known.len; ++i) {
        sum += known[i]; /* M17B_LOOP */
    }
    return sum + (int64_t)known.len + known[0];
}

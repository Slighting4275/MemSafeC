#include <stddef.h>
#include <stdint.h>

static int32_t overflow_i32(const int32_t[_Slice] s) {
    int32_t sum = 2147483646;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static int64_t overflow_i64(const int64_t[_Slice] s) {
    int64_t sum = -9223372036854775807LL;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static int64_t overflow_widen(const int32_t[_Slice] s) {
    int64_t sum = 9223372036854775803LL;
    for (size_t i = 0; i < s.len; ++i) sum += (int64_t)s[i] * 3 + 1;
    return sum;
}

static void overflow_update(int32_t[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) s[i] = s[i] + 1;
}

static uint64_t unsigned_control(const uint64_t[_Slice] s) {
    uint64_t sum = 18446744073709551615ULL;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static uint64_t unproven_bounds(const uint32_t[_Slice] count, const uint32_t[_Slice] values) {
    uint64_t sum = 0;
    for (size_t i = 0; i < count.len; ++i) sum += values[i];
    return sum;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    char mode = argv[1][0];
    sc_print("entered\n");
    uint64_t result = 0;
    if (mode == 'i') {
        const int32_t data[9] = {1, 1};
        const int32_t[_Slice] s = data[0..9];
        result = (uint32_t)overflow_i32(s);
    } else if (mode == 'l') {
        const int64_t data[5] = {-1, -1};
        const int64_t[_Slice] s = data[0..5];
        result = (uint64_t)overflow_i64(s);
    } else if (mode == 'w' || mode == 's') {
        const int32_t data[5] = {};
        size_t length = mode == 's' ? 4 : 5;
        const int32_t[_Slice] s = data[0..length];
        result = (uint64_t)overflow_widen(s);
    } else if (mode == 'u') {
        int32_t data[9] = {0, 0, 2147483647};
        {
            int32_t[_Slice] s = data[0..9];
            overflow_update(s);
        }
        result = (uint32_t)data[2];
    } else if (mode == 'c') {
        const uint64_t data[5] = {18446744073709551615ULL, 3};
        const uint64_t[_Slice] s = data[0..5];
        result = unsigned_control(s);
    } else if (mode == 'b' || mode == 'v') {
        const uint32_t counts[8] = {};
        const uint32_t data[5] = {1, 2, 3, 4, 5};
        size_t length = mode == 'b' ? 8 : 5;
        const uint32_t[_Slice] count = counts[0..length];
        const uint32_t[_Slice] values = data[0..5];
        result = unproven_bounds(count, values);
    } else {
        return 3;
    }
    sc_print_hex64(result);
    sc_print("\ncompleted\n");
    return 0;
}

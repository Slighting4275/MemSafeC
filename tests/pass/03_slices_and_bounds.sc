#include <stdint.h>
#include <stddef.h>

static int sum_slice(const int[_Slice] s) {
    int total = 0;
    for (size_t i = 0; i < s.len; ++i) {
        total += s[i];
    }
    return total;
}

int main(void) {
    int arr[5] = { 1, 2, 3, 4, 5 };
    arr[2] = 30;
    const int[_Slice] sub = arr[1..4];
    int s = sum_slice(sub);

    float one = 1.0f;
    uint32_t bits = sc_bit_cast(uint32_t, one);

    if (s == 36 && sub.len == 3 && bits == 0x3f800000U) {
        return 0;
    }
    return 1;
}

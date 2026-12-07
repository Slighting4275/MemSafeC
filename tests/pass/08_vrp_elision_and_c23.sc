#include <stddef.h>
#include <stdint.h>

static_assert(sizeof(int32_t) == 4, "int32_t must be 4 bytes");

/* VRP must prove `i < s.len` and eliminate ALL bounds traps in this loop! */
static int sum_fast(const int[_Slice] s) {
    auto total = 0;
    for (size_t i = 0; i < s.len; ++i) {
        total += s[i];
    }
    return total;
}

int main(void) {
    constexpr int k = 10;
    typeof(k) k2 = k;
    int arr[4] = { k2, 20, 30, 40 };
    const int[_Slice] s = arr[0..4];
    auto res = sum_fast(s);
    if (res == 100 && arr[0] == 10) {
        return 0;
    }
    return 1;
}

#include <stdint.h>

static uint64_t relay(uint64_t word) {
    volatile uint64_t saved = word;
    return saved + 1;
}

static uint64_t affine(uint64_t a, uint64_t b) {
    return a + b + 17;
}

static uint64_t pressure(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    uint64_t g = relay(a + b);
    uint64_t h = relay(c + d);
    uint64_t i = relay(e + f);
    if ((a & 1u) != 0) return a + b + c + d + e + f + g + h + i;
    return a + c + e + g + h + i;
}

static uint64_t counter(uint64_t n) {
    uint64_t sum = 3;
    for (uint64_t i = 0; i < n; ++i) sum += i;
    return sum;
}

int main(void) {
    return affine(2, 5) == 24 && pressure(1, 2, 3, 4, 5, 6) == 45 &&
           pressure(2, 2, 3, 4, 5, 6) == 35 && counter(5) == 13 ? 0 : 1;
}

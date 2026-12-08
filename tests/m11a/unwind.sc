#include <stddef.h>
#include <stdint.h>
#include "leaf.inc"

static uint64_t vector_sum(const uint32_t[_Slice] s) {
    uint64_t sum = 0;
    for (size_t i = 0; i < s.len; ++i) {
        sum += (uint64_t)s[i];
    }
    return sum;
}

static uint32_t forward(const uint32_t[_Slice] s, size_t i) {
    return read_at(s, i);
}

static uint32_t recurse(const uint32_t[_Slice] s, size_t i, unsigned depth) {
    if (depth == 0) return forward(s, i);
    return depth + recurse(s, i, depth - 1);
}

int main(int argc, char **argv) {
    const uint32_t data[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    const uint32_t[_Slice] s = data[0..9];
    if (vector_sum(s) != 45) return 1;
    return recurse(s, argc == 1 ? 0U : s.len, 2) == 4 ? 0 : 2;
}

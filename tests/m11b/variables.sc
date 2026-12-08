#include <stddef.h>
#include <stdint.h>

static uint64_t probe(const uint32_t[_Slice] input, size_t offset, uint64_t bias) {
    uint64_t scalar = bias + offset;
    volatile uint32_t narrow = (uint32_t)scalar;
    const uint32_t[_Slice] view = input[offset..input.len];
    {
        uint64_t inner = scalar ^ 3U;
        return inner + narrow + scalar + view.len + view[0] + input.len + input[0]; /* DWARF_BREAK */
    }
}

int main(int argc, char **argv) {
    const uint32_t data[5] = {10, 20, 30, 40, 50};
    return probe(data[0..5], (size_t)argc, 40) == 163 ? 0 : 1;
}

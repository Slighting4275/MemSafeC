#include <stddef.h>
#include <stdint.h>

int64_t checked_probe(const int32_t[_Slice] input, size_t index, int64_t bias, int64_t divisor);

static int64_t dispatch(const int32_t[_Slice] input, size_t index, int64_t bias, int64_t divisor) {
    /* Retain a physical caller frame around the inline chain. */
    volatile size_t forwarded = index;
    return checked_probe(input, forwarded, bias, divisor); /* GDB_DISPATCH */
}

int main(int argc, char **argv) {
    if (argc > 2) return 2;
    char mode = argc == 2 ? argv[1][0] : 'n';
    const int32_t data[4] = {7, 20, 31, 54};
    size_t index = mode == 'b' ? 4U : 1U;
    int64_t bias = mode == 'o' ? 9223372036854775807LL : 10;
    int64_t divisor = mode == 'd' ? 0 : 3;
    return dispatch(data[0..4], index, bias, divisor) == 94 ? 0 : 1; /* GDB_ENTRY */
}

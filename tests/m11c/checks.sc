#include <stddef.h>
#include <stdint.h>

static int32_t read_element(const int32_t[_Slice] input, size_t index) {
    return input[index]; /* GDB_BOUNDS */
}

static int64_t relay(const int32_t[_Slice] input, size_t index) {
    return (int64_t)read_element(input, index); /* GDB_RELAY */
}

int64_t checked_probe(const int32_t[_Slice] input, size_t index, int64_t bias, int64_t divisor) {
    int64_t item = relay(input, index); /* GDB_INLINE_CALL */
    const int32_t[_Slice] view = input[index..input.len];
    volatile int32_t saved = (int32_t)item;
    int64_t scalar = item + bias; /* GDB_OVERFLOW */
    int64_t quotient = scalar / divisor; /* GDB_DIVZERO */
    return quotient + scalar + saved + (int64_t)view.len + view[0] + (int64_t)input.len + input[0]; /* GDB_VALUES */
}

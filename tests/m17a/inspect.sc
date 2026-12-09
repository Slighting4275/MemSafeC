#include "types.h"

enum Empty : uint16_t {};

int inspect(volatile int param, struct Sample record, View input) {
    volatile int scalar = param + 32;
    volatile enum Empty empty = (enum Empty)42;
    if (record.payload.tag != READY) return -1;
    int64_t promoted = 11;
    int32_t const buf[3] = {4, 8, 15};
    View view = buf[0..3];
    View split = buf[0..3];
    struct Node node = { .value = scalar, .next = nullptr };
    if (param != 9) view = buf[1..3];
    volatile int shadow = view_length(&view) + view_length(&input) - 1;
    volatile int result = scalar + (int)record.payload.tag + promoted;
    {
        volatile int shadow = 61;
        result += shadow + view[1]; /* M17_INNER */
    }
    result += shadow + record.values[2] + split[0] + node.value; /* M17_OUTER */
    return result + (int)empty;
}

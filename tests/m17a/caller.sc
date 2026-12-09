#include "types.h"

static int64_t register_probe(int64_t value) {
    volatile int anchor = (int)value;
    int64_t register_only = value + 1;
    return register_only + anchor; /* M17_REGISTER */
}

int main(void) {
    struct Sample record = {
        .i8 = -8, .u8 = 8, .i16 = -16, .u16 = 16, .i32 = -32, .u32 = 32,
        .i64 = -64, .u64 = 64, .size = 3, .flag = true, .f32 = 1.5f, .f64 = 2.25,
        .state = WAITING, .payload = { .tag = READY, .word = 29 }, .values = {11, 22, 33},
        .node = { .value = 17, .next = nullptr },
    };
    const int32_t input[3] = {21, 34, 55};
    return inspect(9, record, input[0..3]) == 250 && register_probe(9) == 19 ? 0 : 1;
}

int view_length(const View *s) {
    volatile int n = (int)(*s).len;
    return n; /* M17_CALLER_CFA */
}

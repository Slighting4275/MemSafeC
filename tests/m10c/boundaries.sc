#include <stddef.h>
#include <stdint.h>

typedef uint64_t (*Callback)(uint64_t value);

static uint64_t bump(uint64_t value);
static uint64_t dispatch(Callback callback, uint64_t value);

static int run(const uint32_t[_Slice] s) {
    uint32_t sum = 0;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    double half = (double)sum / 2.0;
    Callback callback = &bump;
    return (int)dispatch(callback, callback((uint64_t)half));
}

int main(void) {
    const uint32_t values[17] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};
    return run(values[0..17]);
}

static uint64_t dispatch(Callback callback, uint64_t value) { return callback(value); }
static uint64_t bump(uint64_t value) { return value + 3; }

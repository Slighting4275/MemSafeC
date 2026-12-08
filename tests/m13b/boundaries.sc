#include <stddef.h>
#include <stdint.h>

typedef uint64_t (*Callback)(uint64_t value);

static uint64_t bump(uint64_t value);
static uint64_t dispatch(Callback callback, uint64_t value);

static int run_elements(float[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) s[i] = s[i] * (float)2.0;
    double half = (double)s[0] / 2.0;
    Callback callback = &bump;
    return (int)dispatch(callback, callback((uint64_t)half));
}

static int run_sum(const float[_Slice] s) {
    float sum = 0.0;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    double half = (double)sum / 2.0;
    Callback callback = &bump;
    return (int)dispatch(callback, callback((uint64_t)half));
}

int main(void) {
    float values[17] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0, 11.0, 12.0, 13.0, 14.0, 15.0, 16.0, 17.0};
    int sum = run_sum(values[0..17]);
    return sum + run_elements(values[0..17]);
}

static uint64_t dispatch(Callback callback, uint64_t value) { return callback(value); }
static uint64_t bump(uint64_t value) { return value + 3; }

#include "calls.h"

int gate(int64_t value) {
    volatile int stop = (int)value;
    return stop; /* M17B_CALLEE */
}

int main(void) {
    const int32_t samples[4] = {5, 11, 17, 29};
    return pressure(100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 2.5, samples[0..4]) == 2186 &&
           partial(samples[0..4]) == 17 && constant_window(samples[0..4], 1) == 66 ? 0 : 1;
}

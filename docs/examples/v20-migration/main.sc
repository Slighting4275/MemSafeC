#include "samples.h"

int main(void) {
    int total = 0;
    arena Scratch {
        struct Samples *samples = arena_alloc(Scratch, struct Samples);
        samples->first = 19;
        samples->second = 23;
        total = sample_total(samples);
    }

    sc_print_i64(total);
    sc_print("\n");
    return 0;
}

#include "kernels.sc"

#define LENGTH 4097U
#define END_A 4098U
#define END_B 4099U
#define REPEATS 4096U

static uint64_t run_add(const uint32_t[_Slice] a, const uint32_t[_Slice] b) {
    uint32_t out[END_A] = {};
    uint64_t result = 0;
    for (size_t r = 0; r < REPEATS; ++r) {
        add_u32(out[1..END_A], a, b);
        result += out[1U + (r & 4095U)];
    }
    return result + out[LENGTH];
}

static uint64_t run_mul(const int32_t[_Slice] a, const int32_t[_Slice] b) {
    int32_t out[END_A] = {};
    uint64_t result = 0;
    for (size_t r = 0; r < REPEATS; ++r) {
        mul_i32(out[1..END_A], a, b);
        result += (uint32_t)out[1U + (r & 4095U)];
    }
    return result + (uint32_t)out[LENGTH];
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    char mode = argv[1][0];
    int32_t sa[END_B] = {};
    int32_t sb[END_B] = {};
    uint32_t a[END_B] = {};
    uint32_t b[END_B] = {};
    for (size_t i = 0; i < END_B; ++i) {
        sa[i] = (int32_t)(i & 2047) - 1024;
        sb[i] = (int32_t)(i & 1023) - 512;
        a[i] = (uint32_t)sa[i];
        b[i] = (uint32_t)sb[i];
    }
    uint64_t result = 0;
    if (mode == 'a') result = run_add(a[1..END_A], b[2..END_B]);
    else if (mode == 'm') result = run_mul(sa[1..END_A], sb[2..END_B]);
    else if (mode == 'd') {
        for (size_t r = 0; r < REPEATS; ++r) result += (uint32_t)dot_i32(sa[1..END_A], sb[2..END_B]);
    } else if (mode == 's') {
        for (size_t r = 0; r < REPEATS; ++r) result += (uint64_t)dot_widen_i32(sa[1..END_A], sb[2..END_B]);
    } else if (mode == 'u') {
        for (size_t r = 0; r < REPEATS; ++r) result += dot_widen_u32(a[1..END_A], b[2..END_B]);
    } else return 2;
    sc_print_hex64(result);
    sc_print("\n");
    return 0;
}

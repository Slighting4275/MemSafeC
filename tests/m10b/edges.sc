#include "kernels.sc"

#define WINDOW 42U

static void word(uint64_t bits) { sc_print_hex64(bits); sc_print(" "); }

static uint64_t fold(uint64_t state, uint64_t value) {
    return (state ^ value) * 1099511628211ULL;
}

static void matrix(void) {
    const uint32_t pattern32a[8] = {0x80000000U, 0x7fffffffU, 0xffffffffU, 0, 1, 3, 0x80000001U, 7};
    const uint32_t pattern32b[8] = {0xffffffffU, 2, 0x80000000U, 0x7fffffffU, 0, 0x80000002U, 5, 11};
    const uint64_t pattern64a[8] = {0x8000000000000000ULL, 0x7fffffffffffffffULL, 0xffffffffffffffffULL,
                                    0, 1, 3, 0x8000000000000001ULL, 7};
    const uint64_t pattern64b[8] = {0xffffffffffffffffULL, 2, 0x8000000000000000ULL,
                                    0x7fffffffffffffffULL, 0, 0x8000000200000001ULL, 5, 11};
    uint32_t a32[WINDOW] = {};
    uint32_t b32[WINDOW] = {};
    uint32_t out32[WINDOW] = {};
    int32_t sa32[WINDOW] = {};
    int32_t sb32[WINDOW] = {};
    int32_t sout32[WINDOW] = {};
    uint64_t a64[WINDOW] = {};
    uint64_t b64[WINDOW] = {};
    uint64_t out64[WINDOW] = {};
    int64_t sa64[WINDOW] = {};
    int64_t sb64[WINDOW] = {};
    int64_t sout64[WINDOW] = {};
    for (size_t i = 0; i < WINDOW; ++i) {
        a32[i] = pattern32a[i & 7]; b32[i] = pattern32b[i & 7];
        sa32[i] = (int32_t)a32[i]; sb32[i] = (int32_t)b32[i];
        a64[i] = pattern64a[i & 7]; b64[i] = pattern64b[i & 7];
        sa64[i] = (int64_t)a64[i]; sb64[i] = (int64_t)b64[i];
    }
    for (size_t n = 0; n <= 33; ++n) {
        for (size_t d = 0; d < 8; ++d) {
            size_t a = (d + 1U) & 7U;
            size_t b = (d + 2U) & 7U;
            for (size_t i = 0; i < WINDOW; ++i) {
                out32[i] = 170; sout32[i] = 170; out64[i] = 170; sout64[i] = 170;
            }
            word(n); word(d);
            add_u32(out32[d..d+n], a32[a..a+n], b32[b..b+n]);
            uint64_t sum = 0;
            for (size_t i = 0; i < WINDOW; ++i) sum = fold(sum, out32[i]);
            word(sum);
            bits_u32(out32[d..d+n], a32[a..a+n], b32[b..b+n]);
            mul_i32(sout32[d..d+n], sa32[a..a+n], sb32[b..b+n]);
            sub_i64(sout64[d..d+n], sa64[a..a+n], sb64[b..b+n]);
            mul_u64(out64[d..d+n], a64[a..a+n], b64[b..b+n]);
            uint64_t bits = 0;
            uint64_t mul32 = 0;
            uint64_t sub64 = 0;
            uint64_t mul64 = 0;
            for (size_t i = 0; i < WINDOW; ++i) {
                bits = fold(bits, out32[i]); mul32 = fold(mul32, (uint32_t)sout32[i]);
                sub64 = fold(sub64, (uint64_t)sout64[i]); mul64 = fold(mul64, out64[i]);
            }
            word(bits); word(mul32); word(sub64); word(mul64);
            add_mixed_i64(sout64[d..d+n], sa32[a..a+n], sb64[b..b+n]);
            uint64_t mixed = 0;
            for (size_t i = 0; i < WINDOW; ++i) mixed = fold(mixed, (uint64_t)sout64[i]);
            word(mixed);
            word((uint32_t)dot_i32(sa32[a..a+n], sb32[b..b+n]));
            word((uint64_t)dot_widen_i32(sa32[a..a+n], sb32[b..b+n]));
            word(dot_widen_u32(a32[a..a+n], b32[b..b+n]));
            sc_print("\n");
        }
    }
}

struct Shared { uint32_t values[20]; };

static void overlap(void) {
    struct Shared shared = {};
    uint32_t other[20] = {};
    for (size_t i = 0; i < 20; ++i) { shared.values[i] = (uint32_t)(7U + i); other[i] = (uint32_t)(i + 1); }
    /* A raw pointer creates the alias explicitly at this unsafe caller. */
    __unsafe {
        struct Shared *alias = &shared;
        add_u32(shared.values[1..18], alias->values[0..17], other[0..17]);
    }
    sc_print("overlap-a ");
    for (size_t i = 0; i < 20; ++i) word(shared.values[i]);
    sc_print("\n");

    for (size_t i = 0; i < 20; ++i) shared.values[i] = (uint32_t)(7U + i);
    __unsafe {
        struct Shared *alias = &shared;
        add_u32(shared.values[1..18], other[0..17], alias->values[0..17]);
    }
    sc_print("overlap-b ");
    for (size_t i = 0; i < 20; ++i) word(shared.values[i]);
    sc_print("\n");

    /* Touching read and write ranges and two identical read-only ranges. */
    for (size_t i = 0; i < 20; ++i) shared.values[i] = (uint32_t)(7U + i);
    __unsafe {
        struct Shared *alias = &shared;
        add_u32(shared.values[8..16], alias->values[0..17], alias->values[0..17]);
    }
    sc_print("adjacent ");
    for (size_t i = 0; i < 20; ++i) word(shared.values[i]);
    sc_print("\n");
}

int main(int argc, char **argv) {
    if (argc == 1) { matrix(); overlap(); return 0; }
    if (argc != 2) return 2;
    char mode = argv[1][0];
    const int32_t a[5] = {2147483647, -2147483647 - 1, -2147483647 - 1, 19, 7};
    const int32_t b[5] = {2, -2147483647 - 1, -2147483647 - 1, 3, 11};
    sc_print("entered\n");
    if (mode == 'm') {
        int32_t dst[5] = {};
        mul_i32(dst[0..5], a[0..5], b[0..5]);
        word((uint32_t)dst[0]);
    } else if (mode == 'd') {
        word((uint32_t)dot_i32(a[0..5], b[0..5]));
    } else if (mode == 'w') {
        word((uint64_t)dot_widen_i32(a[1..5], b[1..5]));
    } else if (mode == 'b') {
        word((uint64_t)dot_unproven(a[0..5], b[0..2]));
    } else {
        const uint32_t x[4] = {0xffffffffU, 0xffffffffU, 0, 0};
        word(dot_widen_u32(x[0..4], x[0..4]));
    }
    sc_print("done\n");
    return 0;
}

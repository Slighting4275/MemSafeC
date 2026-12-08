#include "../m13b/kernels.sc"

#define FP_TYPE float
#define FP_REFERENCE reference32
#define FP_HALF_LANES 4
#include "reduction_reference.inc"
#undef FP_TYPE
#undef FP_REFERENCE
#undef FP_HALF_LANES

#define FP_TYPE double
#define FP_REFERENCE reference64
#define FP_HALF_LANES 2
#include "reduction_reference.inc"
#undef FP_TYPE
#undef FP_REFERENCE
#undef FP_HALF_LANES

#define WINDOW 42U
#define SCENARIOS 7U

/* Signed zero, each infinity, quiet/signaling NaN, subnormal, and a
 * finite cancellation anchor. Integer initialization preserves payloads. */
static const uint32_t edges32[SCENARIOS] = {
    0x80000000U, 0x7f800000U, 0xff800000U, 0xffc00635U, 0x7f800497U, 1U, 0x4b800000U,
};
static const uint64_t edges64[SCENARIOS] = {
    0x8000000000000000ULL, 0x7ff0000000000000ULL, 0xfff0000000000000ULL,
    0xfff8000000000635ULL, 0x7ff0000000000497ULL, 1ULL, 0x4340000000000000ULL,
};

static void compare(const void *actual, const void *expected, size_t bytes,
                    const char *kernel, size_t scenario, size_t length, size_t offset) {
    __unsafe {
        if (sc_memcmp((const uint8_t *)actual, (const uint8_t *)expected, bytes) == 0) return;
        sc_print(kernel);
    }
    sc_print(" scenario="); sc_print_u64(scenario);
    sc_print(" length="); sc_print_u64(length);
    sc_print(" offset="); sc_print_u64(offset);
    sc_print("\n");
    sc_exit(1);
}

static void matrix(size_t lanes32, size_t lanes64) {
    uint32_t bits32[WINDOW] = {};
    uint64_t bits64[WINDOW] = {};
    float input32[WINDOW] = {};
    double input64[WINDOW] = {};
    float weight32[WINDOW] = {};
    double weight64[WINDOW] = {};
    bool unaligned32 = false;
    bool unaligned64 = false;
    for (size_t scenario = 0; scenario < SCENARIOS; ++scenario) {
        for (size_t n = 0; n <= 33; ++n) {
            for (size_t off = 0; off < 8; ++off) {
                size_t b = (off + 1U) & 7U;
                for (size_t i = 0; i < WINDOW; ++i) {
                    bits32[i] = scenario == 0 ? 0x80000000U : 0x3f800000U;
                    bits64[i] = scenario == 0 ? 0x8000000000000000ULL : 0x3ff0000000000000ULL;
                    if (scenario == 5) {
                        bits32[i] = (i & 1) ? 0x80000002U : 0x007fffffU;
                        bits64[i] = (i & 1) ? 0x8000000000000002ULL : 0x000fffffffffffffULL;
                    }
                    weight32[i] = 1.0;
                    weight64[i] = 1.0;
                }
                if (n != 0) {
                    /* Move the edge value between packed lanes and the scalar tail. */
                    size_t at = (off & 1) ? n - 1 : n / 2;
                    bits32[off + at] = edges32[scenario];
                    bits64[off + at] = edges64[scenario];
                    if (scenario == 2) {
                        weight32[b + at] = 0.0;
                        weight64[b + at] = 0.0;
                    }
                    if (scenario == 6 && n >= 3) {
                        bits32[off] = edges32[scenario];
                        bits64[off] = edges64[scenario];
                        bits32[off+1] = 0x3f800000U;
                        bits64[off+1] = 0x3ff0000000000000ULL;
                        bits32[off+2] = 0xcb800000U;
                        bits64[off+2] = 0xc340000000000000ULL;
                    }
                }
                __unsafe {
                    unaligned32 = unaligned32 || (((uint64_t)&input32[off] & 15U) != 0);
                    unaligned64 = unaligned64 || (((uint64_t)&input64[off] & 15U) != 0);
                    sc_memcpy((uint8_t *)&input32[0], (const uint8_t *)&bits32[0], sizeof(bits32));
                    sc_memcpy((uint8_t *)&input64[0], (const uint8_t *)&bits64[0], sizeof(bits64));
                }
                const float[_Slice] a32 = input32[off..off+n];
                const double[_Slice] a64 = input64[off..off+n];
                const float[_Slice] b32 = weight32[b..b+n];
                const double[_Slice] b64 = weight64[b..b+n];
                float seed32 = scenario == 0 ? -0.0 : 1.0;
                double seed64 = scenario == 0 ? -0.0 : 1.0;
                float got32 = sum_f32(a32, seed32);
                float want32 = reference32(a32, b32, false, seed32, lanes32);
                compare(&got32, &want32, sizeof(float), "sum_f32", scenario, n, off);
                double got64 = sum_f64(a64, seed64);
                double want64 = reference64(a64, b64, false, seed64, lanes64);
                compare(&got64, &want64, sizeof(double), "sum_f64", scenario, n, off);
                got32 = dot_f32(a32, b32, seed32);
                want32 = reference32(a32, b32, true, seed32, lanes32);
                compare(&got32, &want32, sizeof(float), "dot_f32", scenario, n, off);
                got64 = dot_f64(a64, b64, seed64);
                want64 = reference64(a64, b64, true, seed64, lanes64);
                compare(&got64, &want64, sizeof(double), "dot_f64", scenario, n, off);
            }
        }
    }
    if (!unaligned32 || !unaligned64) sc_exit(3);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    char mode = argv[1][0];
    if (mode == 's') matrix(0, 0);
    else if (mode == 'n') matrix(4, 2);
    else if (mode == 'a') matrix(8, 4);
    else return 2;
    sc_print("FP reduction edge matrix passed\n");
    return 0;
}

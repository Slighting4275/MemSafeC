#include "kernels.sc"

#define WINDOW 42U
#define PATTERN 16U

static const uint32_t pattern32[PATTERN] = {
    0, 0x80000000U, 0x80000001U, 0x7f800000U, 0x3f800000U, 0x7fc00013U, 0x00800000U, 1,
    0x007fffffU, 0x7f7fffffU, 0x40000000U, 0xff800000U, 0xffc00421U, 0x4b800000U, 0x33800000U, 0x7f800235U,
};
static const uint64_t pattern64[PATTERN] = {
    0, 0x8000000000000000ULL, 0x8000000000000001ULL, 0x7ff0000000000000ULL,
    0x3ff0000000000000ULL, 0x7ff8000000000013ULL, 0x0010000000000000ULL, 1,
    0x000fffffffffffffULL, 0x7fefffffffffffffULL, 0x4000000000000000ULL, 0xfff0000000000000ULL,
    0xfff8000000000421ULL, 0x4340000000000000ULL, 0x3ca0000000000000ULL, 0x7ff0000000000235ULL,
};

static void copy_bytes(void *dst, const void *src, size_t bytes) {
    __unsafe { sc_memcpy((uint8_t *)dst, (const uint8_t *)src, bytes); }
}

static void zero_bytes(void *dst, size_t bytes) {
    __unsafe { sc_memset((uint8_t *)dst, 0, bytes); }
}

static void compare(const void *got, const void *want, size_t bytes,
                    const char *label, size_t length, size_t offset) {
    __unsafe {
        if (sc_memcmp((const uint8_t *)got, (const uint8_t *)want, bytes) == 0) return;
        sc_print(label);
    }
    sc_print(" length ");
    sc_print_u64(length);
    sc_print(" offset ");
    sc_print_u64(offset);
    sc_print("\n");
    sc_exit(1);
}

static void matrix(void) {
    uint32_t left32[WINDOW] = {};
    uint32_t right32[WINDOW] = {};
    uint64_t left64[WINDOW] = {};
    uint64_t right64[WINDOW] = {};
    float fa[WINDOW] = {};
    float fb[WINDOW] = {};
    float got32[WINDOW] = {};
    float want32[WINDOW] = {};
    double da[WINDOW] = {};
    double db[WINDOW] = {};
    double got64[WINDOW] = {};
    double want64[WINDOW] = {};
    for (size_t i = 0; i < WINDOW; ++i) {
        size_t a = i & (PATTERN - 1U);
        size_t b = (5U * i + 2U) & (PATTERN - 1U);
        left32[i] = pattern32[a]; right32[i] = pattern32[b];
        left64[i] = pattern64[a]; right64[i] = pattern64[b];
    }
    copy_bytes(fa, left32, sizeof(fa));
    copy_bytes(fb, right32, sizeof(fb));
    copy_bytes(da, left64, sizeof(da));
    copy_bytes(db, right64, sizeof(db));

    for (size_t n = 0; n <= 33; ++n) {
        for (size_t d = 0; d < 8; ++d) {
            size_t a = (d + 1U) & 7U;
            size_t b = (d + 2U) & 7U;
            zero_bytes(got32, sizeof(got32)); zero_bytes(want32, sizeof(want32));
            add_f32(got32[d..d+n], fa[a..a+n], fb[b..b+n]);
            add_f32_scalar(want32[d..d+n], fa[a..a+n], fb[b..b+n]);
            compare(got32, want32, sizeof(got32), "add_f32", n, d);

            zero_bytes(got32, sizeof(got32)); zero_bytes(want32, sizeof(want32));
            sub_f32(got32[d..d+n], fa[a..a+n], fb[b..b+n]);
            sub_f32_scalar(want32[d..d+n], fa[a..a+n], fb[b..b+n]);
            compare(got32, want32, sizeof(got32), "sub_f32", n, d);

            zero_bytes(got32, sizeof(got32)); zero_bytes(want32, sizeof(want32));
            mul_f32(got32[d..d+n], fa[a..a+n], fb[b..b+n]);
            mul_f32_scalar(want32[d..d+n], fa[a..a+n], fb[b..b+n]);
            compare(got32, want32, sizeof(got32), "mul_f32", n, d);

            zero_bytes(got32, sizeof(got32)); zero_bytes(want32, sizeof(want32));
            div_f32(got32[d..d+n], fa[a..a+n], fb[b..b+n]);
            div_f32_scalar(want32[d..d+n], fa[a..a+n], fb[b..b+n]);
            compare(got32, want32, sizeof(got32), "div_f32", n, d);

            zero_bytes(got64, sizeof(got64)); zero_bytes(want64, sizeof(want64));
            add_f64(got64[d..d+n], da[a..a+n], db[b..b+n]);
            add_f64_scalar(want64[d..d+n], da[a..a+n], db[b..b+n]);
            compare(got64, want64, sizeof(got64), "add_f64", n, d);

            zero_bytes(got64, sizeof(got64)); zero_bytes(want64, sizeof(want64));
            sub_f64(got64[d..d+n], da[a..a+n], db[b..b+n]);
            sub_f64_scalar(want64[d..d+n], da[a..a+n], db[b..b+n]);
            compare(got64, want64, sizeof(got64), "sub_f64", n, d);

            zero_bytes(got64, sizeof(got64)); zero_bytes(want64, sizeof(want64));
            mul_f64(got64[d..d+n], da[a..a+n], db[b..b+n]);
            mul_f64_scalar(want64[d..d+n], da[a..a+n], db[b..b+n]);
            compare(got64, want64, sizeof(got64), "mul_f64", n, d);

            zero_bytes(got64, sizeof(got64)); zero_bytes(want64, sizeof(want64));
            div_f64(got64[d..d+n], da[a..a+n], db[b..b+n]);
            div_f64_scalar(want64[d..d+n], da[a..a+n], db[b..b+n]);
            compare(got64, want64, sizeof(got64), "div_f64", n, d);

            zero_bytes(got32, sizeof(got32)); zero_bytes(want32, sizeof(want32));
            chained_f32(got32[d..d+n], fa[a..a+n], fb[b..b+n]);
            chained_f32_scalar(want32[d..d+n], fa[a..a+n], fb[b..b+n]);
            compare(got32, want32, sizeof(got32), "chained_f32", n, d);

            zero_bytes(got64, sizeof(got64)); zero_bytes(want64, sizeof(want64));
            chained_f64(got64[d..d+n], da[a..a+n], db[b..b+n]);
            chained_f64_scalar(want64[d..d+n], da[a..a+n], db[b..b+n]);
            compare(got64, want64, sizeof(got64), "chained_f64", n, d);

            copy_bytes(got32, fa, sizeof(got32)); copy_bytes(want32, fa, sizeof(want32));
            scale_f32(got32[d..d+n]); scale_f32_scalar(want32[d..d+n]);
            compare(got32, want32, sizeof(got32), "scale_f32", n, d);
            copy_bytes(got64, da, sizeof(got64)); copy_bytes(want64, da, sizeof(want64));
            scale_f64(got64[d..d+n]); scale_f64_scalar(want64[d..d+n]);
            compare(got64, want64, sizeof(got64), "scale_f64", n, d);
        }
    }
}

struct Shared32 { float values[WINDOW]; };
struct Shared64 { double values[WINDOW]; };

static void overlap(void) {
    struct Shared32 got32 = {};
    struct Shared32 want32 = {};
    struct Shared64 got64 = {};
    struct Shared64 want64 = {};
    const float bias32[17] = {1.0, 2.0, 3.0};
    const double bias64[17] = {1.0, 2.0, 3.0};
    /* Offset 16 overlaps the source's last element. At 17 the ranges touch. */
    for (size_t offset = 1; offset <= 17; ++offset) {
        for (size_t i = 0; i < WINDOW; ++i) {
            got32.values[i] = (float)(i + 1);
            want32.values[i] = (float)(i + 1);
            got64.values[i] = (double)(i + 1);
            want64.values[i] = (double)(i + 1);
        }
        __unsafe {
            struct Shared32 *a32 = &got32;
            struct Shared32 *b32 = &want32;
            struct Shared64 *a64 = &got64;
            struct Shared64 *b64 = &want64;
            add_f32(got32.values[offset..offset+17], a32->values[0..17], bias32[0..17]);
            add_f32_scalar(want32.values[offset..offset+17], b32->values[0..17], bias32[0..17]);
            sub_f64(got64.values[offset..offset+17], bias64[0..17], a64->values[0..17]);
            sub_f64_scalar(want64.values[offset..offset+17], bias64[0..17], b64->values[0..17]);
        }
        compare(got32.values, want32.values, sizeof(got32.values), "overlap_f32", 17, offset);
        compare(got64.values, want64.values, sizeof(got64.values), "overlap_f64", 17, offset);
    }
}

int main(int argc, char **argv) {
    if (argc == 1) {
        matrix();
        overlap();
        const float a[5] = {16777216.0, 16777216.0, 16777216.0, 16777216.0, 16777216.0};
        const float b[5] = {1.0, 1.0, 1.0, 1.0, 1.0};
        float out[5] = {};
        chained_f32(out[0..5], a[0..5], b[0..5]);
        for (size_t i = 0; i < 5; ++i) {
            if (out[i] != 16777215.0) return 4;
        }
        const double big[5] = {9007199254740992.0, 9007199254740992.0, 9007199254740992.0,
                               9007199254740992.0, 9007199254740992.0};
        const double one[5] = {1.0, 1.0, 1.0, 1.0, 1.0};
        double rounded[5] = {};
        chained_f64(rounded[0..5], big[0..5], one[0..5]);
        for (size_t i = 0; i < 5; ++i) {
            if (rounded[i] != 0.0) return 5;
        }
        sc_print("matrix and overlap passed\n");
        return 0;
    }
    if (argc != 2) return 2;
    float fa[8] = {1.0};
    float fo[8] = {};
    double da[8] = {1.0};
    double dout[8] = {};
    sc_print("entered\n");
    if (argv[1][0] == 'r') read_unproven(fo[0..8], fa[0..4]);
    else if (argv[1][0] == 'w') write_unproven(dout[0..4], da[0..8]);
    else {
        read_unproven(fo[0..8], fa[0..8]);
        write_unproven(dout[0..8], da[0..8]);
        if (fo[0] != 2.0 || dout[0] != 1.0) return 3;
    }
    sc_print("done\n");
    return 0;
}

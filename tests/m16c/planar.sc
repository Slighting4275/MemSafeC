#define N 33U
#define WINDOW 42U
#define STORAGE 512U
#define ANCHOR 96U

#include "kernels.sc"

static const uint32_t float_patterns[16] = {
    0x00000000U, 0x80000000U, 0xbf800000U, 0x3f800000U,
    0x437e0000U, 0x437f0000U, 0x43800000U, 0x7fc01234U,
    0xff800000U, 0x7f800000U, 0x3f7fffffU, 0x437effffU,
    0x3fc00000U, 0xbf000000U, 0x437f0001U, 0x7f801234U,
};

static uint8_t expected_byte(size_t n) {
    uint8_t bytes[16] = { 0, 0, 0, 1, 254, 255, 255, 0, 0, 255, 0, 254, 1, 0, 255, 0 };
    return bytes[n % 16];
}

static void fail(void) {
    sc_print("planar matrix mismatch\n");
    sc_exit(1);
}

static void widths(void) {
    float f[WINDOW] = {};
    uint32_t bits[WINDOW] = {};
    uint8_t packed[210U] = {};
    int8_t signed_bytes[WINDOW] = {};
    for (size_t i = 0; i < WINDOW; ++i) {
        bits[i] = float_patterns[i % 16];
        signed_bytes[i] = (int8_t)((int32_t)(i * 17 % 255) - 128);
    }
    __unsafe { sc_memcpy((uint8_t *)f, (const uint8_t *)bits, sizeof(f)); }
    for (size_t i = 0; i < sizeof(packed); ++i) packed[i] = (uint8_t)(i * 127);
    for (size_t n = 0; n <= N; ++n) {
        for (size_t offset = 0; offset < 8; ++offset) {
            uint8_t out[WINDOW] = {};
            float a[WINDOW] = {};
            float b[WINDOW] = {};
            float g[WINDOW] = {};
            float r[WINDOW] = {};
            size_t right = offset + n;
            const float[_Slice] src = f[offset..right];
            clamp_bytes(out[offset..right], src);
            for (size_t i = 0; i < WINDOW; ++i) {
                if (out[i] != (i < offset || i >= right ? 0 : expected_byte(i))) fail();
            }
            other_clamp(out[offset..right], src);
            for (size_t i = offset; i < right; ++i) {
                uint8_t byte = expected_byte(i);
                if (out[i] != (byte == 255 ? 254 : byte)) fail();
            }
            unsigned_widen(r[offset..right], packed[offset..right]);
            signed_widen(g[offset..right], signed_bytes[offset..right]);
            for (size_t i = offset; i < right; ++i) {
                if (r[i] != (float)packed[i] || g[i] != (float)signed_bytes[i]) fail();
            }
            wide4(b[offset..right], g[offset..right], r[offset..right], a[offset..right], packed[offset..offset+4*n]);
            for (size_t i = 0; i < n; ++i) {
                size_t pos = offset + 4*i;
                if (b[offset+i] != (float)packed[pos] || g[offset+i] != (float)packed[pos+1] ||
                    r[offset+i] != (float)packed[pos+2] || a[offset+i] != (float)packed[pos+3]) fail();
            }
            padded4(b[offset..right], g[offset..right], r[offset..right], a[offset..right], packed[offset..offset+5*n]);
            for (size_t i = 0; i < n; ++i) {
                size_t pos = offset + 5*i;
                if (b[offset+i] != (float)packed[pos] || g[offset+i] != (float)packed[pos+1] ||
                    r[offset+i] != (float)packed[pos+2] || a[offset+i] != (float)packed[pos+3]) fail();
            }
            transform(b[offset..right], a[offset..right], offset % 2 != 0);
            for (size_t i = 0; i < n; ++i) {
                size_t pos = offset + 5*i;
                if (b[offset+i] != (float)packed[pos+3] ||
                    a[offset+i] != (float)(packed[pos] * (offset % 2 == 0 ? 1 : 2) + 1)) fail();
            }
        }
    }
}

struct Bytes { uint8_t bytes[STORAGE]; };
struct Floats { float values[128U]; };

static void pack_alias(size_t dest) {
    struct Floats actual = {};
    struct Floats expected = {};
    for (size_t i = 0; i < STORAGE / 4; ++i) {
        actual.values[i] = (float)(i % 251) + (float)0.5;
        expected.values[i] = actual.values[i];
    }
    __unsafe {
        struct Bytes *got = (struct Bytes *)&actual;
        struct Bytes *want = (struct Bytes *)&expected;
        for (size_t i = 0; i < N; ++i) {
            float f = expected.values[ANCHOR / 4 + i];
            want->bytes[dest + i] = !(f > (float)0) ? 0 : !(f < (float)255) ? 255 : (uint8_t)(int32_t)f;
        }
        clamp_bytes(got->bytes[dest..dest+N], actual.values[ANCHOR/4..ANCHOR/4+N]);
        if (sc_memcmp(got->bytes, want->bytes, STORAGE) != 0) fail();
    }
}

static void unpack_alias(size_t src, size_t channel) {
    struct Floats actual = {};
    struct Floats expected = {};
    float b[WINDOW] = {};
    float g[WINDOW] = {};
    float r[WINDOW] = {};
    float a[WINDOW] = {};
    __unsafe {
        struct Bytes *got = (struct Bytes *)&actual;
        struct Bytes *want = (struct Bytes *)&expected;
        for (size_t i = 0; i < STORAGE; ++i) {
            got->bytes[i] = (uint8_t)(i * 79);
            want->bytes[i] = got->bytes[i];
        }
        for (size_t i = 0; i < N; ++i) {
            expected.values[ANCHOR/4+i] = (float)want->bytes[src + i * 4 + channel];
        }
        float[_Slice] overlap = actual.values[ANCHOR/4..ANCHOR/4+N];
        const uint8_t[_Slice] input = got->bytes[src..src+4*N];
        if (channel == 0) wide4(overlap, g[0..N], r[0..N], a[0..N], input);
        else if (channel == 1) wide4(b[0..N], overlap, r[0..N], a[0..N], input);
        else if (channel == 2) wide4(b[0..N], g[0..N], overlap, a[0..N], input);
        else wide4(b[0..N], g[0..N], r[0..N], overlap, input);
        if (sc_memcmp(got->bytes, want->bytes, STORAGE) != 0) fail();
    }
}

static void overlap(void) {
    for (size_t pos = ANCHOR - 31; pos <= ANCHOR + 31; ++pos) {
        pack_alias(pos);
        for (size_t channel = 0; channel < 4; ++channel) unpack_alias(pos, channel);
    }
    pack_alias(ANCHOR + (N - 1) * 4);
    unpack_alias(ANCHOR + (N - 1) * 4, 3);
}

int main(int argc, char **argv) {
    if (argc > 1 && argv[1][0] == 'o') {
        overlap();
        sc_print("overlap matrix passed\n");
    } else if (argc > 1 && argv[1][0] == 'd') {
        widths();
        sc_print("disjoint matrix passed\n");
    } else if (argc > 1) {
        uint8_t out[WINDOW] = {};
        uint8_t input[168U] = {};
        float a[WINDOW] = {};
        float b[WINDOW] = {};
        float g[WINDOW] = {};
        float r[WINDOW] = {};
        sc_print("before\n");
        if (argv[1][0] == 'c') clamp_bytes(out[0..N], r[0..N-1]);
        else if (argv[1][0] == 'u') unsigned_widen(r[0..N], input[0..0]);
        else wide4(b[0..N], g[0..N], r[0..N], a[0..N-1], input[0..132U]);
        sc_print("after\n");
    } else {
        widths();
        overlap();
        sc_print("planar matrix passed\n");
    }
    return 0;
}

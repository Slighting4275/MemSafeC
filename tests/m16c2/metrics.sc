#include "kernels.sc"
#include "../../tools/sc_img/img.h"

#define N 33U
#define WINDOW 42U
#define STORAGE 384U
#define ANCHOR 64U

static const uint32_t inside[16] = {
    0x00000000U, 0x80000000U, 0xbf800000U, 0x3f800000U,
    0x437e0000U, 0x437f0000U, 0x43800000U, 0x3f000000U,
    0x3f7fbe77U, 0x3f800001U, 0x437effffU, 0x437e8000U,
    0x437fffbfU, 0xbf000000U, 0x4effffffU, 0xceffffffU,
};
static const uint8_t expected[16] = { 0, 0, 0, 1, 254, 255, 255, 0, 0, 1, 254, 254, 255, 0, 255, 0 };

/* Below -2^31, -2^31, at/above 2^31, wrapped low dwords, both infinities and both kinds of NaN. */
static const uint32_t outside[10] = {
    0xcf000001U, 0xcf000000U, 0x4f000000U, 0x4f000001U, 0x4f800001U,
    0xcf800001U, 0x7f800000U, 0xff800000U, 0x7fc09876U, 0x7f809876U,
};

static void fail(void) {
    sc_print("pack matrix mismatch\n");
    sc_exit(1);
}

static uint8_t scalar_byte(float value) {
    int32_t truncated = (int32_t)value;
    int32_t lower = truncated > 0 ? truncated : 0;
    return (uint8_t)(lower < 255 ? lower : 255);
}

static void scalar_trunc(uint8_t[_Slice] out, const float[_Slice] input, size_t count) {
    for (size_t i = 0; i < count; ++i) out[i] = scalar_byte(input[i]);
}

static void put_bits(float[_Slice] dst, const uint32_t[_Slice] src) {
    __unsafe { sc_memcpy((uint8_t *)dst.ptr, (const uint8_t *)src.ptr, src.len * 4); }
}

static void matrix(void) {
    uint32_t bits[WINDOW] = {};
    float f[WINDOW] = {};
    float nonnegative[WINDOW] = {};
    uint8_t input[WINDOW] = {};
    for (size_t i = 0; i < WINDOW; ++i) {
        bits[i] = inside[i % 16];
        nonnegative[i] = (float)(i * 17 % 300) + (float)0.5;
        input[i] = (uint8_t)(i * 137 + 3);
    }
    put_bits(f[0..WINDOW], bits[0..WINDOW]);
    for (size_t n = 0; n <= N; ++n) {
        for (size_t off = 0; off < 8; ++off) {
            size_t end = off + n;
            uint8_t out[WINDOW] = {};
            trunc_bytes(out[off..end], f[off..end]);
            for (size_t i = 0; i < WINDOW; ++i) {
                if (out[i] != (i < off || i >= end ? 0 : expected[i % 16])) fail();
            }
            trunc_other_bound(out[off..end], f[off..end]);
            for (size_t i = off; i < end; ++i) {
                uint8_t sample = expected[i % 16];
                if (out[i] != (sample == 255 ? 254 : sample)) fail();
            }
            trunc_unsigned(out[off..end], nonnegative[off..end]);
            for (size_t i = off; i < end; ++i) {
                uint32_t sample = (uint32_t)nonnegative[i];
                if (out[i] != (sample > 255 ? 255 : sample)) fail();
            }
            uint64_t sum = 0;
            uint32_t lo = 200;
            uint32_t hi = 10;
            for (size_t i = off; i < end; ++i) {
                uint32_t sample = input[i];
                sum += sample;
                if (sample < lo) lo = sample;
                if (sample > hi) hi = sample;
            }
            struct ByteStats stats = byte_stats(input[off..end]);
            struct ByteStats weighted = weighted_stats(input[off..end]);
            if (stats.sum != sum + 18446744073709551602ULL || stats.low != lo ||
                stats.high != hi || weighted.sum != 2U * sum) fail();
            uint32_t stepped = 12;
            for (size_t i = off; i < end;) {
                uint32_t sample = input[i];
                if (sample > stepped) stepped = sample;
                i += (size_t)sample + 1;
            }
            if (index_step_peak(input[off..end]) != stepped) fail();
            if (trunc_with_call(out[off..end], f[off..end], &indirect_observer, off % 2 == 0) !=
                n + (off % 2 == 0 ? 7 : 5)) fail();
            for (size_t i = off; i < end; ++i) {
                if (out[i] != expected[i % 16]) fail();
            }
        }
    }
}

struct ByteStorage { uint8_t bytes[STORAGE]; };
struct FloatStorage { float values[96]; };

static void alias_case(size_t dest) {
    struct FloatStorage got = {};
    struct FloatStorage want = {};
    for (size_t i = 0; i < 96; ++i) {
        got.values[i] = (float)(i % 32) + (float)0.5;
        want.values[i] = got.values[i];
    }
    __unsafe {
        struct ByteStorage *actual = (struct ByteStorage *)&got;
        struct ByteStorage *expected_bytes = (struct ByteStorage *)&want;
        const float[_Slice] in_got = got.values[ANCHOR/4..ANCHOR/4+N];
        const float[_Slice] in_want = want.values[ANCHOR/4..ANCHOR/4+N];
        trunc_bytes(actual->bytes[dest..dest+N], in_got);
        scalar_trunc(expected_bytes->bytes[dest..dest+N], in_want, N);
        if (sc_memcmp(actual->bytes, expected_bytes->bytes, STORAGE) != 0) fail();
    }
}

struct ImgTileBytes { char bytes[28672U]; };

static void image_alias(size_t dest) {
    struct ImgTile got = {};
    struct ImgTile want = {};
    struct ImgInfo info = { .channels = 3 };
    struct ImgStats stats = { .pixels = 3, .peak = 12, .luma_sum = 11 };
    for (size_t i = 0; i < N; ++i) {
        got.red[i] = (float)(i * 7 % 31);
        got.green[i] = (float)(i * 11 % 31);
        got.blue[i] = (float)(i * 17 % 31);
        want.red[i] = got.red[i];
        want.green[i] = got.green[i];
        want.blue[i] = got.blue[i];
    }
    uint64_t sum = 11;
    uint32_t peak = 12;
    __unsafe {
        struct ImgTileBytes *actual = (struct ImgTileBytes *)&got;
        struct ImgTileBytes *oracle = (struct ImgTileBytes *)&want;
        img_pack(&got, actual->bytes[dest..dest+99U], N, &info, &stats);
        for (size_t i = 0; i < N; ++i) {
            uint32_t r = scalar_byte(want.red[i]);
            uint32_t g = scalar_byte(want.green[i]);
            uint32_t b = scalar_byte(want.blue[i]);
            size_t pos = dest + i * 3;
            oracle->bytes[pos] = (char)(uint8_t)r;
            oracle->bytes[pos + 1] = (char)(uint8_t)g;
            oracle->bytes[pos + 2] = (char)(uint8_t)b;
            uint32_t light = (r * 77U + g * 150U + b * 29U + 128U) / 256U;
            sum += light;
            if (light > peak) peak = light;
        }
        if (sc_memcmp((const uint8_t *)actual->bytes, (const uint8_t *)oracle->bytes, sizeof(got)) != 0) fail();
    }
    if (stats.pixels != N + 3 || stats.luma_sum != sum || stats.peak != peak) fail();
}

static void aliases(void) {
    for (size_t pos = ANCHOR - 31; pos <= ANCHOR + 31; ++pos) alias_case(pos);
    alias_case(ANCHOR + 128);
    for (size_t channel = 0; channel < 3; ++channel) {
        size_t start = 8192U + 4096U * channel;
        for (size_t pos = start - 31U; pos <= start + 31U; ++pos) image_alias(pos);
        image_alias(start + 128U);
    }
}

static void exceptional(size_t edge, size_t lane, bool scalar) {
    float input[N] = {};
    uint8_t out[N] = {};
    for (size_t i = 0; i < N; ++i) input[i] = (float)(1 + i * 17 % 251) + (float)0.5;
    put_bits(input[lane..lane+1], outside[edge..edge+1]);
    sc_print("before\n");
    if (scalar) scalar_trunc(out[0..N], input[0..N], N);
    else trunc_bytes(out[0..N], input[0..N]);
    for (size_t i = 0; i < N; ++i) sc_print_hex64(out[i]);
}

static void image_metrics(size_t edge, size_t lane, bool reference) {
    struct ImgTile tile = {};
    for (size_t i = 0; i < N; ++i) {
        tile.red[i] = (float)(1 + i * 17 % 251) + (float)0.5;
        tile.green[i] = (float)(1 + i * 31 % 251);
        tile.blue[i] = (float)(1 + i * 47 % 251);
    }
    if (edge < 10) put_bits(tile.red[lane..lane+1], outside[edge..edge+1]);
    sc_print("before\n");
    for (size_t layout = 0; layout < 3; ++layout) {
        struct ImgStats stats = { .pixels = 3, .peak = 12, .luma_sum = 11 };
        struct ImgInfo info = { .channels = layout == 2 ? 4 : 3, .tga = layout != 0 };
        char out[132U] = {};
        size_t bytes = (size_t)info.channels * N;
        if (!reference) img_pack(&tile, out[0..bytes], N, &info, &stats);
        else {
            for (size_t i = 0; i < N; ++i) {
                uint32_t r = scalar_byte(tile.red[i]);
                uint32_t g = scalar_byte(tile.green[i]);
                uint32_t b = scalar_byte(tile.blue[i]);
                size_t pos = (size_t)info.channels * i;
                out[pos] = (char)(uint8_t)(info.tga ? b : r);
                out[pos + 1] = (char)(uint8_t)g;
                out[pos + 2] = (char)(uint8_t)(info.tga ? r : b);
                if (layout == 2) out[pos + 3] = (char)(uint8_t)255;
                uint32_t light = (r * 77U + g * 150U + b * 29U + 128U) / 256U;
                stats.luma_sum += light;
                if (light > stats.peak) stats.peak = light;
                ++stats.pixels;
            }
        }
        for (size_t i = 0; i < bytes; ++i) sc_print_hex64((uint8_t)out[i]);
        sc_print_u64(stats.pixels);
        sc_print(" ");
        sc_print_u64(stats.luma_sum);
        sc_print(" ");
        sc_print_u64(stats.peak);
        sc_print("\n");
    }
}

int main(int argc, char **argv) {
    if (argc > 1) {
        char mode = argv[1][0];
        if (mode == 'o') {
            aliases();
            sc_print("overlap passed\n");
        } else if (mode == 'd') {
            matrix();
            image_metrics(10, 0, false);
            sc_print("disjoint passed\n");
        } else if (mode == 's') {
            float input[N] = {};
            uint8_t out[N] = {};
            sc_print("before\n");
            trunc_bytes(out[0..N], input[0..N-1]);
            sc_print("after\n");
        } else if (argc > 2) {
            bool all = argv[2][0] == '*';
            size_t first = all ? 0 : (size_t)(argv[2][0] - '0');
            if (first >= 10) return 2;
            /* For both four- and eight-lane packets, these are the first,
               middle and final full packet. Pixel 32 is always a tail. */
            const size_t lanes[3] = { 1, 17, 31 };
            for (size_t edge = first; edge < (all ? 10 : first + 1); ++edge) {
                for (size_t packet = 0; packet < 3; ++packet) {
                    if (mode == 'v' || mode == 'r') exceptional(edge, lanes[packet], mode == 'r');
                    else image_metrics(edge, lanes[packet], mode == 'q');
                }
            }
        }
    } else {
        matrix();
        aliases();
        sc_print("byte metrics matrix passed\n");
    }
    return 0;
}

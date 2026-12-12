#include "../../tools/sc_img/img.h"

static uint8_t sample(size_t i, size_t offset) {
    const uint8_t edge[8] = {0, 1, 254, 255, 35, 128, 190, 229};
    return edge[(i + offset) % 8];
}

static int32_t exposed_quarters(uint8_t value, bool coverage, int32_t matte) {
    return coverage ? 5 * (int32_t)value - 64 : 4 * matte;
}

static uint8_t quantize_ratio(int32_t value, int32_t scale) {
    if (value < 0) return 0;
    if (value > 255 * scale) return 255;
    return (uint8_t)(value / scale);
}

static void matrix(void) {
    struct ImgTile tile = {};
    uint8_t input[164] = {};
    char got[164] = {};
    char want[164] = {};
    for (size_t n = 0; n <= 33; ++n) {
        for (size_t off = 0; off < 8; ++off) {
            for (size_t layout = 0; layout < 4; ++layout) {
                struct ImgInfo info = {};
                info.tga = layout != 0;
                info.channels = layout < 2 ? 3 : 4;
                info.alpha = layout == 3;
                size_t bytes = n * info.channels;
                for (size_t i = 0; i < n; ++i) {
                    size_t pos = off + i * info.channels;
                    uint8_t r = sample(i, off);
                    uint8_t g = sample(i, off + 3);
                    uint8_t b = sample(i, off + 6);
                    input[pos] = info.tga ? b : r;
                    input[pos + 1] = g;
                    input[pos + 2] = info.tga ? r : b;
                    if (info.channels == 4) input[pos + 3] = (i + off) % 2 == 0 ? 0 : 255;
                }
                for (int mode = IMG_COLOR; mode <= IMG_GRAY; ++mode) {
                    for (size_t i = 0; i < sizeof(got); ++i) { got[i] = 'X'; want[i] = 'X'; }
                    uint64_t sum = 0;
                    uint32_t peak = 0;
                    for (size_t i = 0; i < n; ++i) {
                        size_t pos = off + i * info.channels;
                        bool coverage = !info.alpha || (i + off) % 2 != 0;
                        int32_t r4 = exposed_quarters(sample(i, off), coverage, 32);
                        int32_t g4 = exposed_quarters(sample(i, off + 3), coverage, 64);
                        int32_t b4 = exposed_quarters(sample(i, off + 6), coverage, 96);
                        uint8_t r = quantize_ratio(r4, 4);
                        uint8_t g = quantize_ratio(g4, 4);
                        uint8_t b = quantize_ratio(b4, 4);
                        if (mode == IMG_GRAY) {
                            uint8_t gray = quantize_ratio(77 * r4 + 150 * g4 + 29 * b4, 1024);
                            r = gray;
                            g = gray;
                            b = gray;
                        }
                        want[pos] = (char)(info.tga ? b : r);
                        want[pos + 1] = (char)g;
                        want[pos + 2] = (char)(info.tga ? r : b);
                        if (info.channels == 4) want[pos + 3] = (char)(uint8_t)255;
                        uint32_t light = ((uint32_t)r * 77 + (uint32_t)g * 150 + (uint32_t)b * 29 + 128) / 256;
                        peak = light > peak ? light : peak;
                        sum += light;
                    }
                    struct ImgStats stats = {};
                    img_unpack(&tile, input[off..off+bytes], n, &info);
                    img_transform(&tile, n, info.alpha, mode);
                    img_pack(&tile, got[off..off+bytes], n, &info, &stats);
                    bool same = true;
                    for (size_t j = 0; j < sizeof(got); ++j) {
                        if (got[j] != want[j]) same = false;
                    }
                    if (!same || stats.pixels != n || stats.peak != peak || stats.luma_sum != sum) {
                        sc_print("pixel matrix mismatch\n");
                        sc_exit(1);
                    }
                }
            }
        }
    }
}

int main(int argc, char **argv) {
    if (argc == 1) {
        matrix();
        sc_print("pixel matrix passed\n");
        return 0;
    }
    struct ImgTile tile = {};
    struct ImgInfo info = {};
    struct ImgStats stats = {};
    info.channels = 3;
    uint8_t bytes[4] = {};
    char out[4] = {};
    sc_print("before\n");
    if (argv[1][0] == 'u') img_unpack(&tile, bytes[0..4], 2, &info);
    else img_pack(&tile, out[0..4], 2, &info, &stats);
    sc_print("after\n");
    return 0;
}

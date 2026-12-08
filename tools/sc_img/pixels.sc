#include "img.h"

void img_unpack(struct ImgTile *tile, const uint8_t[_Slice] input, size_t pixels, const struct ImgInfo *info) {
    float[_Slice] red = tile->red[0..pixels];
    float[_Slice] green = tile->green[0..pixels];
    float[_Slice] blue = tile->blue[0..pixels];
    float[_Slice] alpha = tile->alpha[0..pixels];
    if (!info->tga) {
        for (size_t i = 0; i < red.len; ++i) {
            size_t pos = i * 3;
            red[i] = (float)input[pos];
            green[i] = (float)input[pos + 1];
            blue[i] = (float)input[pos + 2];
        }
    } else if (info->channels == 4) {
        for (size_t i = 0; i < red.len; ++i) {
            size_t pos = i * 4;
            blue[i] = (float)input[pos];
            green[i] = (float)input[pos + 1];
            red[i] = (float)input[pos + 2];
            alpha[i] = (float)input[pos + 3];
        }
    } else {
        for (size_t i = 0; i < red.len; ++i) {
            size_t pos = i * 3;
            blue[i] = (float)input[pos];
            green[i] = (float)input[pos + 1];
            red[i] = (float)input[pos + 2];
        }
    }
}

static float expose(float value) {
    return value * (float)1.25 - (float)16.0;
}

static float luma(float red, float green, float blue) {
    return (red * (float)0.30078125 + green * (float)0.5859375) + blue * (float)0.11328125;
}

void img_transform(struct ImgTile *tile, size_t pixels, bool alpha, int mode) {
    float[_Slice] red = tile->red[0..pixels];
    float[_Slice] green = tile->green[0..pixels];
    float[_Slice] blue = tile->blue[0..pixels];
    const float[_Slice] coverage = tile->alpha[0..pixels];
    for (size_t i = 0; i < red.len; ++i) {
        float r = expose(red[i]);
        float g = expose(green[i]);
        float b = expose(blue[i]);
        if (alpha) {
            float weight = coverage[i] * ((float)1.0 / (float)255.0);
            float matte = (float)1.0 - weight;
            r = r * weight + (float)32.0 * matte;
            g = g * weight + (float)64.0 * matte;
            b = b * weight + (float)96.0 * matte;
        }
        if (mode == IMG_GRAY) {
            float gray = luma(r, g, b);
            r = gray;
            g = gray;
            b = gray;
        }
        red[i] = r;
        green[i] = g;
        blue[i] = b;
    }
}

static uint8_t saturate(float value) {
    /* Exposure, compositing and luma keep every value in the signed conversion range. */
    int32_t truncated = (int32_t)value;
    int32_t lower = truncated > 0 ? truncated : 0;
    int32_t bounded = lower < 255 ? lower : 255;
    return (uint8_t)bounded;
}

/* Two little-endian words per pixel carry the BG and RA channel pairs. */
static void serialize_bgra(char[_Slice] out, const int16_t[_Slice] bg, const int16_t[_Slice] ra) {
    size_t complete = out.len / 4;
    if (bg.len > complete || bg.len > ra.len) return;
    for (size_t i = 0; i < bg.len; ++i) {
        uint16_t blue_green = (uint16_t)bg[i];
        uint16_t red_alpha = (uint16_t)ra[i];
        out[i * 4] = (char)(uint8_t)blue_green;
        out[i * 4 + 1] = (char)(uint8_t)(blue_green >> 8);
        out[i * 4 + 2] = (char)(uint8_t)red_alpha;
        out[i * 4 + 3] = (char)(uint8_t)(red_alpha >> 8);
    }
}

void img_pack(struct ImgTile *tile, char[_Slice] output, size_t pixels, const struct ImgInfo *info,
              struct ImgStats *stats) {
    const float[_Slice] red = tile->red[0..pixels];
    const float[_Slice] green = tile->green[0..pixels];
    const float[_Slice] blue = tile->blue[0..pixels];
    int16_t[_Slice] bg = tile->bg[0..pixels];
    int16_t[_Slice] ra = tile->ra[0..pixels];
    size_t channels = info->channels;
    bool tga = info->tga;
    uint64_t sum = 0;
    uint32_t peak = stats->peak;
    for (size_t i = 0; i < red.len; ++i) {
        uint8_t r = saturate(red[i]);
        uint8_t g = saturate(green[i]);
        uint8_t b = saturate(blue[i]);
        if (channels == 4) {
            bg[i] = (int16_t)((uint32_t)b | ((uint32_t)g << 8));
            ra[i] = (int16_t)((uint32_t)r | 0xff00U);
        } else {
            size_t pos = i * 3;
            output[pos] = (char)(tga ? b : r);
            output[pos + 1] = (char)g;
            output[pos + 2] = (char)(tga ? r : b);
        }
        uint32_t light = ((uint32_t)r * 77 + (uint32_t)g * 150 + (uint32_t)b * 29 + 128) >> 8;
        sum += light;
        peak = light > peak ? light : peak;
    }
    if (channels == 4) serialize_bgra(output, bg, ra);
    stats->pixels += red.len;
    stats->luma_sum += sum;
    stats->peak = peak;
}

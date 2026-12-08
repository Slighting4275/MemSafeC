#include "../../tools/sc_wav/dsp.sc"

#define WINDOW 44U
#define INPUT_BYTES 176U
#define CASES 16U

static const uint32_t float_patterns[CASES] = {
    0xc7000100U, 0xc7000000U, 0xc6ffff80U, 0xbfe00000U,
    0x80000000U, 0x3fc00000U, 0x46fffd80U, 0x46fffe00U,
    0x46ffff00U, 0x7f7fffffU, 0xff7fffffU, 0x7f800000U,
    0xff800000U, 0x7fc00123U, 0xff800123U, 0x00000000U,
};

static const int16_t quantized[CASES] = {
    -32768, -32768, -32767, -1, 0, 1, 32766, 32767,
    32767, 32767, -32768, 32767, -32768, -32768, -32768, 0,
};

static const uint16_t words[8] = { 32768U, 32767U, 65535U, 0U, 1U, 32769U, 385U, 65281U };

static void copy_bytes(void *dst, const void *src, size_t bytes) {
    __unsafe { sc_memcpy((uint8_t *)dst, (const uint8_t *)src, bytes); }
}

static void compare(const void *actual, const void *expected, size_t size,
                    const char *operation, size_t length, size_t offset) {
    __unsafe {
        if (sc_memcmp((const uint8_t *)actual, (const uint8_t *)expected, size) == 0) return;
        sc_print(operation);
    }
    sc_print(" length="); sc_print_u64(length);
    sc_print(" offset="); sc_print_u64(offset); sc_print("\n");
    sc_exit(1);
}

static int32_t signed_word(uint8_t lo, uint8_t hi) {
    int32_t word = (int32_t)lo + 256 * (int32_t)hi;
    if (word >= 32768) word -= 65536;
    return word;
}

static void matrix(void) {
    uint8_t bytes[INPUT_BYTES] = {};
    uint32_t bits[WINDOW] = {};
    float fp[WINDOW] = {};
    float got[WINDOW] = {};
    float expected[WINDOW] = {};
    float got_right[WINDOW] = {};
    float expected_right[WINDOW] = {};
    int16_t packed[WINDOW] = {};
    int16_t reference[WINDOW] = {};
    for (size_t n = 0; n <= 33; ++n) {
        for (size_t off = 0; off < 8; ++off) {
            size_t src = (off + 3U) & 7U;
            for (size_t i = 0; i < WINDOW; ++i) {
                bits[i] = float_patterns[(i + n + off) & (CASES - 1)];
                got[i] = 9.0; expected[i] = 9.0;
                packed[i] = 9; reference[i] = 9;
            }
            for (size_t i = 0; i < INPUT_BYTES / 2; ++i) {
                uint16_t value = words[(i + n + off) & 7U];
                bytes[i * 2] = (uint8_t)value;
                bytes[i * 2 + 1] = (uint8_t)(value >> 8);
            }
            copy_bytes(fp, bits, sizeof(fp));
            uint32_t peak = 0;
            uint64_t squares = 0;
            for (size_t i = 0; i < n; ++i) {
                size_t pos = src + i * 2;
                expected[off + i] = (float)signed_word(bytes[pos], bytes[pos + 1]);
                int16_t value = quantized[(src + i + n + off) & (CASES - 1)];
                reference[off + i] = value;
                int32_t widened = value;
                uint32_t mag = (uint32_t)(widened < 0 ? -widened : widened);
                if (mag > peak) peak = mag;
                squares += (uint64_t)((int64_t)value * (int64_t)value);
            }
            decode_pcm16(got[off..off+n], bytes[src..src+2*n]);
            compare(got, expected, sizeof(got), "decode", n, off);
            for (size_t i = 0; i < WINDOW; ++i) {
                got[i] = 9.0; expected[i] = 9.0;
                got_right[i] = 9.0; expected_right[i] = 9.0;
            }
            for (size_t i = 0; i < n; ++i) {
                size_t pos = src + i * 4;
                expected[off + i] = (float)signed_word(bytes[pos], bytes[pos + 1]);
                expected_right[src + i] = (float)signed_word(bytes[pos + 2], bytes[pos + 3]);
            }
            decode_stereo_pcm16(got[off..off+n], got_right[src..src+n], bytes[src..src+4*n]);
            compare(got, expected, sizeof(got), "stereo left", n, off);
            compare(got_right, expected_right, sizeof(got_right), "stereo right", n, off);
            quantize_pcm16(packed[off..off+n], fp[src..src+n]);
            compare(packed, reference, sizeof(packed), "pack", n, off);
            if (peak_pcm16(packed[off..off+n], 0) != peak ||
                peak_pcm16(packed[off..off+n], 0xf0000000U) != 0xf0000000U ||
                sum_squares(packed[off..off+n]) != squares) sc_exit(3);
        }
    }
}

struct FloatBuffer { float values[WINDOW]; };
struct ByteBuffer { uint8_t bytes[88]; };

static void scalar_decode(float[_Slice] out, const uint8_t[_Slice] in) {
    size_t i = 0;
    while (i < out.len) {
        out[i] = (float)signed_word(in[i * 2], in[i * 2 + 1]);
        ++i;
    }
}

/* A character view can read the object representation of a float array. */
static void overlap(void) {
    struct FloatBuffer got = {};
    struct FloatBuffer expected = {};
    for (size_t off = 0; off < 8; ++off) {
        for (size_t i = 0; i < WINDOW; ++i) {
            got.values[i] = (float)(i + 1U);
            expected.values[i] = (float)(i + 1U);
        }
        __unsafe {
            const struct ByteBuffer *got_bytes = (const struct ByteBuffer *)&got;
            const struct ByteBuffer *expected_bytes = (const struct ByteBuffer *)&expected;
            decode_pcm16(got.values[off..off+33], got_bytes->bytes[0..66]);
            scalar_decode(expected.values[off..off+33], expected_bytes->bytes[0..66]);
        }
        compare(got.values, expected.values, sizeof(got.values), "overlap", 33, off);
    }
    const uint8_t stereo[132] = { 0, 128, 255, 127, 23, 1, 243, 155 };
    for (size_t off = 1; off < 8; ++off) {
        for (size_t i = 0; i < WINDOW; ++i) {
            got.values[i] = 9.0;
            expected.values[i] = 9.0;
        }
        for (size_t i = 0; i < 33; ++i) {
            size_t at = i * 4;
            expected.values[i] = (float)signed_word(stereo[at], stereo[at + 1]);
            expected.values[i + off] = (float)signed_word(stereo[at + 2], stereo[at + 3]);
        }
        __unsafe {
            struct FloatBuffer *alias = &got;
            decode_stereo_pcm16(got.values[0..33], alias->values[off..off+33], stereo[0..132]);
        }
        compare(got.values, expected.values, sizeof(got.values), "stereo destinations overlap", 33, off);
    }
}

static void decode_unproven(float[_Slice] out, const uint8_t[_Slice] in) {
    for (size_t i = 0; i < out.len; ++i) {
        out[i] = (float)(int16_t)((uint32_t)in[i * 2] | ((uint32_t)in[i * 2 + 1] << 8));
    }
}

int main(int argc, char **argv) {
    if (argc == 1) {
        matrix();
        overlap();
        sc_print("narrow matrix and overlap passed\n");
        return 0;
    }
    const uint8_t one[1] = { 7 };
    float output[17] = {};
    if (argv[1][0] == 'z') {
        decode_unproven(output[0..0], one[0..1]);
        return 0;
    }
    sc_print("before\n");
    decode_unproven(output[0..17], one[0..1]);
    sc_print("after\n");
    return 0;
}

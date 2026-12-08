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

static void serialize_big_endian(char[_Slice] output, const int16_t[_Slice] input) {
    size_t complete = output.len / 2;
    if (input.len > complete) return;
    for (size_t i = 0; i < input.len; ++i) {
        uint16_t word = (uint16_t)input[i];
        output[i * 2] = (char)(uint8_t)(word >> 8);
        output[i * 2 + 1] = (char)(uint8_t)word;
    }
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
            char serialized[INPUT_BYTES] = {};
            char expected_bytes[INPUT_BYTES] = {};
            for (size_t i = 0; i < INPUT_BYTES; ++i) {
                serialized[i] = 'X'; expected_bytes[i] = 'X';
            }
            for (size_t i = 0; i < n; ++i) {
                uint16_t word = (uint16_t)reference[off + i];
                expected_bytes[src + 2 * i] = (char)(uint8_t)word;
                expected_bytes[src + 2 * i + 1] = (char)(uint8_t)(word >> 8);
            }
            serialize_pcm16(serialized[src..src+2*n], packed[off..off+n]);
            compare(serialized, expected_bytes, sizeof(serialized), "serialize", n, off);
            for (size_t i = 0; i < n; ++i) {
                size_t pos = src + 2 * i;
                char lo = expected_bytes[pos];
                expected_bytes[pos] = expected_bytes[pos + 1];
                expected_bytes[pos + 1] = lo;
            }
            serialize_big_endian(serialized[src..src+2*n], packed[off..off+n]);
            compare(serialized, expected_bytes, sizeof(serialized), "big-endian serialize", n, off);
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

#define OVERLAP_WORDS 66U
#define OVERLAP_BYTES 132U
#define OVERLAP_SRC 32U
#define OVERLAP_LENGTH 33U

struct PcmBuffer { int16_t words[OVERLAP_WORDS]; };
struct CharBuffer { char bytes[OVERLAP_BYTES]; };

static void serialize_overlap(void) {
    struct PcmBuffer got = {};
    char expected[OVERLAP_BYTES] = {};
    /* Exercise exact alias and both directions at every offset of 1..31 bytes. */
    for (size_t off = 1; off < 2 * OVERLAP_SRC; ++off) {
        for (size_t i = 0; i < OVERLAP_WORDS; ++i) {
            uint16_t word = words[i & 7U];
            got.words[i] = (int16_t)word;
            expected[i * 2] = (char)(uint8_t)word;
            expected[i * 2 + 1] = (char)(uint8_t)(word >> 8);
        }
        for (size_t i = 0; i < OVERLAP_LENGTH; ++i) {
            char lo = expected[OVERLAP_SRC + i * 2];
            char hi = expected[OVERLAP_SRC + i * 2 + 1];
            expected[off + i * 2] = lo;
            expected[off + i * 2 + 1] = hi;
        }
        __unsafe {
            struct CharBuffer *alias = (struct CharBuffer *)&got;
            serialize_pcm16(alias->bytes[off..off+2*OVERLAP_LENGTH],
                            got.words[OVERLAP_SRC/2..OVERLAP_SRC/2+OVERLAP_LENGTH]);
        }
        compare(got.words, expected, sizeof(expected), "serialize overlap", OVERLAP_LENGTH, off);
    }
}

static void serialize_unproven(char[_Slice] out, const int16_t[_Slice] in) {
    for (size_t i = 0; i < in.len; ++i) {
        uint16_t word = (uint16_t)in[i];
        out[i * 2] = (char)(uint8_t)word;
        out[i * 2 + 1] = (char)(uint8_t)(word >> 8);
    }
}

int main(int argc, char **argv) {
    if (argc == 1) {
        matrix();
        overlap();
        serialize_overlap();
        sc_print("narrow matrix and overlap passed\n");
        return 0;
    }
    const uint8_t one[1] = { 7 };
    float output[17] = {};
    const int16_t samples[17] = { -32768 };
    char serialized[1] = { 'X' };
    if (argv[1][0] == 'z') {
        decode_unproven(output[0..0], one[0..1]);
        serialize_unproven(serialized[0..0], samples[0..0]);
        serialize_pcm16(serialized[0..1], samples[0..17]);
        return serialized[0] == 'X' ? 0 : 1;
    }
    sc_print("before\n");
    if (argv[1][0] == 's') serialize_unproven(serialized[0..1], samples[0..17]);
    else decode_unproven(output[0..17], one[0..1]);
    sc_print("after\n");
    return 0;
}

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

static void mismatch(size_t length, size_t offset) {
    sc_print("narrow PCM mismatch");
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
                fp[i] = sc_bit_cast(float, float_patterns[(i + n + off) & (CASES - 1)]);
                got[i] = 9.0; expected[i] = 9.0;
                packed[i] = 9; reference[i] = 9;
            }
            for (size_t i = 0; i < INPUT_BYTES / 2; ++i) {
                uint16_t value = words[(i + n + off) & 7U];
                bytes[i * 2] = (uint8_t)value;
                bytes[i * 2 + 1] = (uint8_t)(value >> 8);
            }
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
            for (size_t i = 0; i < WINDOW; ++i) {
                if (sc_bit_cast(uint32_t, got[i]) != sc_bit_cast(uint32_t, expected[i])) mismatch(n, off);
                got[i] = 9.0; expected[i] = 9.0;
                got_right[i] = 9.0; expected_right[i] = 9.0;
            }
            for (size_t i = 0; i < n; ++i) {
                size_t pos = src + i * 4;
                expected[off + i] = (float)signed_word(bytes[pos], bytes[pos + 1]);
                expected_right[src + i] = (float)signed_word(bytes[pos + 2], bytes[pos + 3]);
            }
            decode_stereo_pcm16(got[off..off+n], got_right[src..src+n], bytes[src..src+4*n]);
            quantize_pcm16(packed[off..off+n], fp[src..src+n]);
            for (size_t i = 0; i < WINDOW; ++i) {
                if (sc_bit_cast(uint32_t, got[i]) != sc_bit_cast(uint32_t, expected[i]) ||
                    sc_bit_cast(uint32_t, got_right[i]) != sc_bit_cast(uint32_t, expected_right[i]) ||
                    packed[i] != reference[i]) mismatch(n, off);
            }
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
            for (size_t i = 0; i < INPUT_BYTES; ++i) if (serialized[i] != expected_bytes[i]) mismatch(n, off);
            for (size_t i = 0; i < n; ++i) {
                size_t pos = src + 2 * i;
                char lo = expected_bytes[pos];
                expected_bytes[pos] = expected_bytes[pos + 1];
                expected_bytes[pos + 1] = lo;
            }
            serialize_big_endian(serialized[src..src+2*n], packed[off..off+n]);
            for (size_t i = 0; i < INPUT_BYTES; ++i) if (serialized[i] != expected_bytes[i]) mismatch(n, off);
            if (peak_pcm16(packed[off..off+n], 0) != peak ||
                peak_pcm16(packed[off..off+n], 0xf0000000U) != 0xf0000000U ||
                sum_squares(packed[off..off+n]) != squares) sc_exit(3);
        }
    }
}

static void decode_unproven(float[_Slice] out, const uint8_t[_Slice] in) {
    for (size_t i = 0; i < out.len; ++i) {
        out[i] = (float)(int16_t)((uint32_t)in[i * 2] | ((uint32_t)in[i * 2 + 1] << 8));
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
        sc_print("narrow PCM matrix passed\n");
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

#include "../../tools/sc_wav/dsp.sc"

#define FRAMES 33U
#define PCM_BYTES 132U
#define WINDOW 42U
#define PADDED_BYTES 336U
#define SHARED_WORDS 160U
#define SHARED_BYTES 320U
#define INPUT_OFFSET 64U

static void big_endian(char[_Slice] out, const int16_t[_Slice] left, const int16_t[_Slice] right) {
    size_t complete = out.len / 4;
    if (left.len > complete || left.len > right.len) return;
    for (size_t i = 0; i < left.len; ++i) {
        uint16_t lword = (uint16_t)left[i];
        uint16_t rword = (uint16_t)right[i];
        out[i * 4] = (char)(uint8_t)(lword >> 8);
        out[i * 4 + 1] = (char)(uint8_t)lword;
        out[i * 4 + 2] = (char)(uint8_t)(rword >> 8);
        out[i * 4 + 3] = (char)(uint8_t)rword;
    }
}

static void crossed_channels(char[_Slice] out, const int16_t[_Slice] left, const int16_t[_Slice] right) {
    size_t complete = out.len / 4;
    if (left.len > complete || left.len > right.len) return;
    for (size_t i = 0; i < left.len; ++i) {
        uint16_t lword = (uint16_t)left[i];
        uint16_t rword = (uint16_t)right[i];
        out[i * 4] = (char)(uint8_t)lword;
        out[i * 4 + 1] = (char)(uint8_t)(rword >> 8);
        out[i * 4 + 2] = (char)(uint8_t)rword;
        out[i * 4 + 3] = (char)(uint8_t)(lword >> 8);
    }
}

static void padded_stride(char[_Slice] out, const int16_t[_Slice] left, const int16_t[_Slice] right) {
    size_t complete = out.len / 8;
    if (left.len > complete || left.len > right.len) return;
    for (size_t i = 0; i < left.len; ++i) {
        uint16_t lword = (uint16_t)left[i];
        uint16_t rword = (uint16_t)right[i];
        out[i * 8] = (char)(uint8_t)lword;
        out[i * 8 + 1] = (char)(uint8_t)(lword >> 8);
        out[i * 8 + 2] = (char)(uint8_t)rword;
        out[i * 8 + 3] = (char)(uint8_t)(rword >> 8);
    }
}

static void unproven(char[_Slice] out, const int16_t[_Slice] left, const int16_t[_Slice] right) {
    for (size_t i = 0; i < left.len; ++i) {
        uint16_t lword = (uint16_t)left[i];
        uint16_t rword = (uint16_t)right[i];
        out[i * 4] = (char)(uint8_t)lword;
        out[i * 4 + 1] = (char)(uint8_t)(lword >> 8);
        out[i * 4 + 2] = (char)(uint8_t)rword;
        out[i * 4 + 3] = (char)(uint8_t)(rword >> 8);
    }
}

static void same_bytes(const void *actual, const void *expected, size_t count) {
    __unsafe {
        if (sc_memcmp((const uint8_t *)actual, (const uint8_t *)expected, count) == 0) return;
    }
    sc_print("stereo byte mismatch\n");
    sc_exit(1);
}

static int16_t sample(size_t i, bool right) {
    if (i == 0) return right ? 32767 : -32768;
    if (i == 1) return right ? -32768 : 32767;
    return (int16_t)(i * (right ? 2087U : 1021U) + (right ? 29U : 471U));
}

static void matrix(void) {
    int16_t left[WINDOW] = {};
    int16_t right[WINDOW] = {};
    for (size_t n = 0; n <= FRAMES; ++n) {
        for (size_t off = 0; off < 8; ++off) {
            size_t lhs = (off + 1U) & 7U;
            size_t rhs = (off + 6U) & 7U;
            for (size_t i = 0; i < n; ++i) {
                left[lhs + i] = sample(i, false);
                right[rhs + i] = sample(i, true);
            }
            const int16_t[_Slice] lview = left[lhs..lhs+n];
            const int16_t[_Slice] rview = right[rhs..rhs+n];
            for (size_t variant = 0; variant < 5; ++variant) {
                char got[PADDED_BYTES] = {};
                char want[PADDED_BYTES] = {};
                for (size_t i = 0; i < sizeof(got); ++i) { got[i] = 'X'; want[i] = 'X'; }
                size_t stride = variant == 3 ? 8 : 4;
                for (size_t i = 0; i < n; ++i) {
                    size_t pos = off + stride * i;
                    uint32_t lword = (uint16_t)sample(i, false);
                    uint32_t rword = (uint16_t)sample(i, variant != 4);
                    want[pos] = (char)(uint8_t)(variant == 1 ? lword / 256 : lword % 256);
                    want[pos + 1] = (char)(uint8_t)(variant == 1 ? lword % 256 :
                                                  (variant == 2 ? rword : lword) / 256);
                    want[pos + 2] = (char)(uint8_t)(variant == 1 ? rword / 256 : rword % 256);
                    want[pos + 3] = (char)(uint8_t)(variant == 1 ? rword % 256 :
                                                  (variant == 2 ? lword : rword) / 256);
                }
                char[_Slice] output = got[off..off+stride*n];
                if (variant == 0) serialize_stereo_pcm16(output, lview, rview);
                else if (variant == 1) big_endian(output, lview, rview);
                else if (variant == 2) crossed_channels(output, lview, rview);
                else if (variant == 3) padded_stride(output, lview, rview);
                else serialize_stereo_pcm16(output, lview, lview);
                same_bytes(got, want, sizeof(got));
            }
        }
    }
}

struct Shared { int16_t words[SHARED_WORDS]; };
struct Bytes { char bytes[SHARED_BYTES]; };

static void alias_case(size_t dest, bool alias_right) {
    struct Shared got = {};
    char want[SHARED_BYTES] = {};
    int16_t other[FRAMES] = {};
    for (size_t i = 0; i < SHARED_BYTES / 2; ++i) {
        uint16_t word = (uint16_t)sample(i, alias_right);
        got.words[i] = (int16_t)word;
        want[i * 2] = (char)(uint8_t)word;
        want[i * 2 + 1] = (char)(uint8_t)(word / 256U);
    }
    for (size_t i = 0; i < FRAMES; ++i) {
        other[i] = sample(i, !alias_right);
        char shared_lo = want[INPUT_OFFSET + 2 * i];
        char shared_hi = want[INPUT_OFFSET + 2 * i + 1];
        uint16_t word = (uint16_t)other[i];
        char other_lo = (char)(uint8_t)word;
        char other_hi = (char)(uint8_t)(word / 256U);
        want[dest + 4 * i] = alias_right ? other_lo : shared_lo;
        want[dest + 4 * i + 1] = alias_right ? other_hi : shared_hi;
        want[dest + 4 * i + 2] = alias_right ? shared_lo : other_lo;
        want[dest + 4 * i + 3] = alias_right ? shared_hi : other_hi;
    }
    __unsafe {
        struct Bytes *alias = (struct Bytes *)&got;
        char[_Slice] output = alias->bytes[dest..dest+132U];
        const int16_t[_Slice] shared = got.words[INPUT_OFFSET/2..INPUT_OFFSET/2+FRAMES];
        if (alias_right) serialize_stereo_pcm16(output, other[0..FRAMES], shared);
        else serialize_stereo_pcm16(output, shared, other[0..FRAMES]);
    }
    same_bytes(got.words, want, sizeof(want));
}

static void overlap(void) {
    for (size_t dest = INPUT_OFFSET - 31; dest <= INPUT_OFFSET + 31; ++dest) {
        alias_case(dest, false);
        alias_case(dest, true);
    }
    /* Only the final input sample aliases output. A vector-prefix guard would miss it. */
    alias_case(INPUT_OFFSET + 2 * (FRAMES - 1), false);
    alias_case(INPUT_OFFSET + 2 * (FRAMES - 1), true);
}

int main(int argc, char **argv) {
    if (argc == 1) {
        matrix();
        overlap();
        sc_print("stereo matrix and overlap passed\n");
        return 0;
    }
    char mode = argv[1][0];
    int16_t left[FRAMES] = {-32768};
    int16_t right[FRAMES] = {32767};
    char output[PCM_BYTES] = {'X'};
    if (mode == 'o') {
        overlap();
    } else if (mode == 'd') {
        serialize_stereo_pcm16(output[0..PCM_BYTES], left[0..FRAMES], right[0..FRAMES]);
    } else if (mode == 'z') {
        unproven(output[0..0], left[0..0], right[0..0]);
        serialize_stereo_pcm16(output[0..PCM_BYTES-1], left[0..FRAMES], right[0..FRAMES]);
        serialize_stereo_pcm16(output[0..PCM_BYTES], left[0..FRAMES], right[0..FRAMES-1]);
        return output[0] == 'X' && output[PCM_BYTES - 1] == 0 ? 0 : 1;
    } else {
        sc_print("before\n");
        if (mode == 's') unproven(output[0..PCM_BYTES], left[0..FRAMES], right[0..FRAMES-1]);
        else unproven(output[0..PCM_BYTES-1], left[0..FRAMES], right[0..FRAMES]);
        sc_print("after\n");
    }
    return 0;
}

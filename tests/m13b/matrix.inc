static void word32(float value) {
    uint32_t bits = 0;
    __unsafe { sc_memcpy((uint8_t *)&bits, (const uint8_t *)&value, sizeof(bits)); }
    sc_print_hex64((uint64_t)bits);
    sc_print(" ");
}

static void word64(double value) {
    sc_print_hex64(sc_bit_cast(uint64_t, value));
    sc_print(" ");
}

static void matrix(void) {
    float a32[42] = {};
    float b32[42] = {};
    double a64[42] = {};
    double b64[42] = {};
    float zeros32[33] = {};
    float ones32[33] = {};
    double zeros64[33] = {};
    double ones64[33] = {};
    for (size_t i = 0; i < 42; ++i) {
        a32[i] = pattern32[i & 15U];
        b32[i] = weights32[(i * 5U + 1) & 15U];
        a64[i] = pattern64[i & 15U];
        b64[i] = weights64[(i * 5U + 1) & 15U];
    }
    for (size_t i = 0; i < 33; ++i) {
        zeros32[i] = -0.0;
        zeros64[i] = -0.0;
        ones32[i] = 1.0;
        ones64[i] = 1.0;
    }
    for (size_t n = 0; n <= 33; ++n) {
        for (size_t off = 0; off < 8; ++off) {
            size_t b = (off + 1U) & 7U;
            word32(sum_f32(a32[off..off+n], seeds32[off & 3U]));
            word64(sum_f64(a64[off..off+n], seeds64[off & 3U]));
            word32(dot_f32(a32[off..off+n], b32[b..b+n], seeds32[off & 3U]));
            word64(dot_f64(a64[off..off+n], b64[b..b+n], seeds64[off & 3U]));
            sc_print("\n");
        }
        word32(sum_f32(zeros32[0..n], -0.0));
        word64(sum_f64(zeros64[0..n], -0.0));
        word32(dot_f32(zeros32[0..n], ones32[0..n], -0.0));
        word64(dot_f64(zeros64[0..n], ones64[0..n], -0.0));
        sc_print("\n");
    }
}

int main(int argc, char **argv) {
    if (argc == 1) { matrix(); return 0; }
    if (argc != 2) return 2;
    const float a32[8] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0};
    const double a64[8] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0};
    sc_print("entered\n");
    if (argv[1][0] == 'f') word32(unchecked_dot_f32(a32[0..8], a32[0..3]));
    else if (argv[1][0] == 'd') word64(unchecked_dot_f64(a64[0..8], a64[0..3]));
    else {
        if (unchecked_dot_f32(a32[0..8], a32[0..8]) != 204.0) return 3;
        if (unchecked_dot_f64(a64[0..8], a64[0..8]) != 204.0) return 4;
    }
    sc_print("done\n");
    return 0;
}

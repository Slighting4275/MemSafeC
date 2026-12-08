typedef uint64_t (*PackObserver)(uint64_t count);

static uint64_t direct_observer(uint64_t count) {
    volatile uint64_t result = count + 5U;
    return result;
}

uint64_t indirect_observer(uint64_t count) {
    return count + 7U;
}

void trunc_bytes(uint8_t[_Slice] out, const float[_Slice] input) {
    for (size_t i = 0; i < out.len; ++i) {
        int32_t truncated = (int32_t)input[i];
        int32_t lower = truncated > 0 ? truncated : 0;
        int32_t bounded = lower < 255 ? lower : 255;
        out[i] = (uint8_t)bounded;
    }
}

uint64_t trunc_with_call(uint8_t[_Slice] out, const float[_Slice] input, PackObserver observer, bool indirect) {
    for (size_t i = 0; i < out.len; ++i) {
        int32_t truncated = (int32_t)input[i];
        int32_t lower = truncated > 0 ? truncated : 0;
        int32_t bounded = lower < 255 ? lower : 255;
        out[i] = (uint8_t)bounded;
    }
    if (indirect) return observer(out.len);
    return direct_observer(out.len);
}

void trunc_other_bound(uint8_t[_Slice] out, const float[_Slice] input) {
    for (size_t i = 0; i < out.len; ++i) {
        int32_t truncated = (int32_t)input[i];
        int32_t lower = truncated > 0 ? truncated : 0;
        int32_t bounded = lower < 254 ? lower : 254;
        out[i] = (uint8_t)bounded;
    }
}

void trunc_unsigned(uint8_t[_Slice] out, const float[_Slice] input) {
    for (size_t i = 0; i < out.len; ++i) {
        uint32_t truncated = (uint32_t)input[i];
        uint32_t lower = truncated > 0U ? truncated : 0U;
        uint32_t bounded = lower < 255U ? lower : 255U;
        out[i] = (uint8_t)bounded;
    }
}

struct ByteStats { uint64_t sum; uint32_t low; uint32_t high; };

struct ByteStats byte_stats(const uint8_t[_Slice] input) {
    uint64_t sum = 18446744073709551602ULL;
    uint8_t low = 200;
    uint16_t high = 10;
    for (size_t i = 0; i < input.len; ++i) {
        uint8_t sample = input[i];
        sum += sample;
        low = sample < low ? sample : low;
        high = sample > high ? sample : high;
    }
    return (struct ByteStats){sum, low, high};
}

struct ByteStats weighted_stats(const uint8_t[_Slice] input) {
    uint64_t sum = 0;
    uint32_t low = 255;
    uint32_t high = 0;
    for (size_t i = 0; i < input.len; ++i) {
        uint8_t sample = input[i];
        sum += 2U * sample;
        low = sample < low ? sample : low;
        high = sample > high ? sample : high;
    }
    return (struct ByteStats){sum, low, high};
}

uint32_t index_step_peak(const uint8_t[_Slice] input) {
    uint32_t peak = 12;
    for (size_t i = 0; i < input.len; ++i) {
        uint8_t sample = input[i];
        i += sample;
        peak = sample > peak ? sample : peak;
    }
    return peak;
}

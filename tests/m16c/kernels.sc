void clamp_bytes(uint8_t[_Slice] out, const float[_Slice] input) {
    for (size_t i = 0; i < out.len; ++i) {
        float sample = input[i];
        float lower = sample > (float)0 ? sample : (float)0;
        float bounded = lower < (float)255 ? lower : (float)255;
        out[i] = (uint8_t)(int32_t)bounded;
    }
}

void other_clamp(uint8_t[_Slice] out, const float[_Slice] input) {
    for (size_t i = 0; i < out.len; ++i) {
        float sample = input[i];
        float lower = sample > (float)0 ? sample : (float)0;
        float bounded = lower < (float)254 ? lower : (float)254;
        out[i] = (uint8_t)(int32_t)bounded;
    }
}

void unsigned_widen(float[_Slice] out, const uint8_t[_Slice] input) {
    for (size_t i = 0; i < out.len; ++i) {
        out[i] = (float)input[i];
    }
}

void signed_widen(float[_Slice] out, const int8_t[_Slice] input) {
    for (size_t i = 0; i < out.len; ++i) {
        out[i] = (float)input[i];
    }
}

void wide4(float[_Slice] b, float[_Slice] g, float[_Slice] r, float[_Slice] a,
           const uint8_t[_Slice] input) {
    for (size_t i = 0; i < b.len; ++i) {
        size_t pos = i * 4;
        b[i] = (float)input[pos];
        g[i] = (float)input[pos + 1];
        r[i] = (float)input[pos + 2];
        a[i] = (float)input[pos + 3];
    }
}

void padded4(float[_Slice] b, float[_Slice] g, float[_Slice] r, float[_Slice] a,
             const uint8_t[_Slice] input) {
    for (size_t i = 0; i < b.len; ++i) {
        size_t pos = i * 5;
        b[i] = (float)input[pos];
        g[i] = (float)input[pos + 1];
        r[i] = (float)input[pos + 2];
        a[i] = (float)input[pos + 3];
    }
}

/* A late store uses an earlier snapshot even if the first store overwrites
   that same descriptor. Distinct overlapping descriptors run scalar. */
void transform(float[_Slice] x, float[_Slice] y, bool change) {
    for (size_t i = 0; i < x.len; ++i) {
        float prior = x[i];
        float other = y[i];
        if (change) {
            prior = prior * (float)2;
        }
        x[i] = other;
        y[i] = prior + (float)1;
    }
}

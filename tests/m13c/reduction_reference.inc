/* Instantiate the same scalar lane-order reference at both precisions.
 * The dynamic lane index and the explicit tree keep this loop scalar. */
static FP_TYPE FP_REFERENCE(const FP_TYPE[_Slice] a, const FP_TYPE[_Slice] b,
                            bool dot, FP_TYPE seed, size_t lanes) {
    size_t prefix = 0;
    if (lanes != 0) prefix = a.len - a.len % lanes;
    if (prefix != 0) {
        FP_TYPE sums[8] = {};
        sums[0] = seed;
        for (size_t j = 1; j < lanes; ++j) sums[j] = -0.0;
        for (size_t i = 0; i < prefix; ++i) {
            size_t lane = i % lanes;
            FP_TYPE term = a[i];
            if (dot) term = a[i] * b[i];
            sums[lane] = sums[lane] + term;
        }
        size_t pairs = lanes;
        if (lanes > FP_HALF_LANES) {
            for (size_t j = 0; j < FP_HALF_LANES; ++j) sums[j] = sums[j] + sums[j + FP_HALF_LANES];
            pairs = FP_HALF_LANES;
        }
        while (pairs > 1) {
            pairs = pairs / 2;
            for (size_t j = 0; j < pairs; ++j) sums[j] = sums[j * 2U] + sums[j * 2U + 1U];
        }
        seed = sums[0];
    }
    for (volatile size_t i = prefix; i < a.len; i = i + 1) {
        FP_TYPE term = a[i];
        if (dot) term = a[i] * b[i];
        seed = seed + term;
    }
    return seed;
}

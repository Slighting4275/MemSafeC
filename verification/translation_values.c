#include <limits.h>

/* The implementation refinement checker uses exactly these integer models. */
static_assert(UINT_MAX == 4294967295ULL);
static_assert(ULLONG_MAX == 18446744073709551615ULL);

#include "translation_model.h"

TvAffine tv_add(TvAffine a, TvAffine b) {
    a.constant = a.constant + b.constant;
    for (unsigned i = 0; i < TV_SYMBOLS; ++i) {
        a.coefficient[i] = a.coefficient[i] + b.coefficient[i];
    }
    return a;
}

TvAffine tv_scale(TvAffine a, uint64_t factor) {
    a.constant = a.constant * factor;
    for (unsigned i = 0; i < TV_SYMBOLS; ++i) {
        a.coefficient[i] = a.coefficient[i] * factor;
    }
    return a;
}

bool tv_same(TvAffine a, TvAffine b) {
    bool same = a.constant == b.constant;
    for (unsigned i = 0; i < TV_SYMBOLS; ++i) {
        same = same && a.coefficient[i] == b.coefficient[i];
    }
    return same;
}

bool tv_constant(TvAffine a) {
    bool same = true;
    for (unsigned i = 0; i < TV_SYMBOLS; ++i) {
        same = same && a.coefficient[i] == 0;
    }
    return same;
}

bool tv_observations_match(TvObservation a, TvObservation b) {
    return a.arguments == b.arguments && a.trapped == b.trapped &&
           (a.trapped || tv_same(a.value, b.value));
}

TvStatus tv_translation_decision(TvStatus first, TvStatus second, TvObservation a, TvObservation b) {
    if (first == TV_INVALID || second == TV_INVALID) return TV_INVALID;
    if (first == TV_UNSUPPORTED || second == TV_UNSUPPORTED) return TV_UNSUPPORTED;
    if (tv_observations_match(a, b)) return TV_VERIFIED;
    return TV_INVALID;
}

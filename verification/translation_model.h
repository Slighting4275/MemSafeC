#ifndef MEMSAFEC_TRANSLATION_MODEL_H
#define MEMSAFEC_TRANSLATION_MODEL_H

#include <stdint.h>

enum { TV_ARGUMENTS = 4, TV_SYMBOLS = TV_ARGUMENTS + 6 };
typedef struct TvAffine {
    uint64_t constant;
    uint64_t coefficient[TV_SYMBOLS];
} TvAffine;

static inline TvAffine tv_add(TvAffine a, TvAffine b) {
    a.constant += b.constant;
    for (unsigned i = 0; i < TV_SYMBOLS; ++i) a.coefficient[i] += b.coefficient[i];
    return a;
}

static inline TvAffine tv_scale(TvAffine a, uint64_t factor) {
    a.constant *= factor;
    for (unsigned i = 0; i < TV_SYMBOLS; ++i) a.coefficient[i] *= factor;
    return a;
}

static inline bool tv_same(TvAffine a, TvAffine b) {
    if (a.constant != b.constant) return false;
    for (unsigned i = 0; i < TV_SYMBOLS; ++i) {
        if (a.coefficient[i] != b.coefficient[i]) return false;
    }
    return true;
}

static inline bool tv_constant(TvAffine a) {
    return tv_same(a, (TvAffine){ .constant = a.constant });
}

#endif

#ifndef MEMSAFEC_TRANSLATION_MODEL_H
#define MEMSAFEC_TRANSLATION_MODEL_H

#include <stdint.h>

enum TvDimensions { TV_ARGUMENTS = 4, TV_SYMBOLS = TV_ARGUMENTS + 6 };
typedef struct TvAffine {
    uint64_t constant;
    uint64_t coefficient[TV_SYMBOLS];
} TvAffine;

typedef struct TvObservation {
    TvAffine value;
    unsigned arguments;
    bool trapped;
} TvObservation;

typedef enum TvStatus { TV_VERIFIED, TV_INVALID, TV_UNSUPPORTED } TvStatus;

TvAffine tv_add(TvAffine a, TvAffine b);
TvAffine tv_scale(TvAffine a, uint64_t factor);
bool tv_same(TvAffine a, TvAffine b);
bool tv_constant(TvAffine a);
bool tv_observations_match(TvObservation a, TvObservation b);
TvStatus tv_translation_decision(TvStatus first, TvStatus second, TvObservation a, TvObservation b);

#endif

#ifndef MEMSAFEC_TRANSLATION_INPUT_H
#define MEMSAFEC_TRANSLATION_INPUT_H

#include "translation_model.h"

enum TvArtifactLimits {
    TV_FIELDS = 5, TV_REGISTER_LIMIT = 256, TV_LOCAL_WORDS = 256, TV_WORD_BYTES = 8,
};

typedef enum TvOpcode {
    TV_ARG, TV_CONST, TV_SLOT, TV_COPY, TV_LOAD, TV_STORE, TV_ADD, TV_SUB, TV_MUL, TV_SHL, TV_SHR,
    TV_RET, TV_TRAP, TV_UNSUPPORTED_OP, TV_UNKNOWN_OP,
} TvOpcode;

typedef struct TvFields {
    const char *part[TV_FIELDS];
    unsigned count;
} TvFields;

typedef struct TvPair {
    TvObservation before, after;
    TvStatus first, second;
} TvPair;

bool tv_split_record(char *line, TvFields *fields);
bool tv_number(const char *text, uint64_t *value);
TvOpcode tv_opcode(const char *text);
bool tv_slot_index(unsigned base, unsigned length, unsigned offset, unsigned *index);
bool tv_slot_displace(unsigned length, unsigned offset, uint64_t displacement, unsigned *next);
bool tv_slot_allocate(unsigned allocated, uint64_t words, unsigned *next);
TvStatus tv_eval_word(TvOpcode op, TvAffine left, TvAffine right, TvAffine *value);
TvStatus tv_lir_pair(const char *before, const char *after, TvPair *pair);

#endif

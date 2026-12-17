#ifndef MSC_REFINEMENT_H
#define MSC_REFINEMENT_H

#include "certificate.h"

enum { REF_MAX_TERMS = 128, REF_MAX_STEPS = 256 };

typedef struct RefTerm {
    Symbol symbol;
    bool unchecked;
} RefTerm;

typedef enum RefRule {
    REF_SAME, REF_SYMMETRY, REF_TRANSITIVITY, REF_CONGRUENCE,
    REF_ADD_ZERO, REF_FOLD, REF_SELECT, REF_BOUNDS
} RefRule;

typedef struct RefStep {
    RefRule rule;
    size_t left, right;
    size_t first, second, third;
} RefStep;

typedef struct RefProof {
    RefTerm terms[REF_MAX_TERMS];
    ProofStep ranges[REF_MAX_TERMS];
    RefStep steps[REF_MAX_STEPS];
    size_t term_count, step_count, source, target;
    Interval input;
} RefProof;

bool ref_check(const RefProof *proof);

#endif

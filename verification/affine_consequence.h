#ifndef MSC_VERIFICATION_AFFINE_CONSEQUENCE_H
#define MSC_VERIFICATION_AFFINE_CONSEQUENCE_H

/* A row denotes a nonnegative affine form on natural-valued metadata. */
enum { COEFFS = 6 };
typedef struct Form { int term[COEFFS]; } Form;

static inline bool consequence(Form goal, const Form *premise, const unsigned *weight, unsigned count) {
    for (unsigned i = 0; i < COEFFS; ++i) {
        int coefficient = 0;
        for (unsigned j = 0; j < count; ++j) coefficient += (int)weight[j] * premise[j].term[i];
        if (coefficient != goal.term[i]) return false;
    }
    return true;
}
#endif

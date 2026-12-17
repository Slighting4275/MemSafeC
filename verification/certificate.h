#ifndef MSC_VERIFICATION_CERTIFICATE_H
#define MSC_VERIFICATION_CERTIFICATE_H

#include <stddef.h>
#include <stdint.h>

typedef enum CoreOp {
    LITERAL, INPUT, ADD, DIVIDE, READ, IF_ZERO
} CoreOp;

typedef struct Interval {
    uint32_t low, high;
} Interval;

typedef struct Symbol {
    CoreOp op;
    uint32_t literal;
    size_t first, second, third;
} Symbol;

typedef struct ProofStep {
    CoreOp op;
    Interval claim;
} ProofStep;

bool check_certificate(const Symbol *symbols, const ProofStep *proof, size_t count, Interval input);

#endif

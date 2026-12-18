#ifndef MSC_VERIFICATION_ARENA_GUARD_LOGIC_H
#define MSC_VERIFICATION_ARENA_GUARD_LOGIC_H

#include <stdint.h>

/* Common mathematical interpretation for both LIR and machine guard proofs.
 * Bits represent arbitrary assignments to the three predicates on a raw
 * Word64 result. All assignments are checked, including infeasible ones. */
enum { GUARD_ALIGNED=0xaa, GUARD_NONZERO=0xcc, GUARD_FITS=0xf0 };
typedef enum GuardKind { GUARD_UNKNOWN, GUARD_RAW, GUARD_CONST, GUARD_RESIDUE, GUARD_BOOL, GUARD_LOW_BOOL } GuardKind;
typedef struct GuardValue { GuardKind kind; uint64_t value; } GuardValue;
typedef struct GuardFlags { int zero, below_equal; } GuardFlags;

static inline int guard_not(int truth) { return truth < 0 ? -1 : truth ^ 255; }

static inline GuardFlags guard_compare(GuardValue left, GuardValue right, uint64_t length) {
    GuardFlags f = {-1,-1};
    if (right.kind != GUARD_CONST) return f;
    if (left.kind == GUARD_RAW && right.value == 0)
        return (GuardFlags){guard_not(GUARD_NONZERO),guard_not(GUARD_NONZERO)};
    if (left.kind == GUARD_RAW && right.value == UINT64_MAX-length)
        f.below_equal = GUARD_FITS;
    if (left.kind == GUARD_RESIDUE && right.value == 0)
        return (GuardFlags){GUARD_ALIGNED,GUARD_ALIGNED};
    if (left.kind == GUARD_BOOL && right.value == 0)
        return (GuardFlags){guard_not((int)left.value),guard_not((int)left.value)};
    if (left.kind == GUARD_CONST)
        return (GuardFlags){left.value == right.value ? 255 : 0,left.value <= right.value ? 255 : 0};
    return f;
}
static inline int guard_expected(bool mapping) {
    return mapping ? (GUARD_ALIGNED&GUARD_NONZERO&GUARD_FITS) : guard_not(GUARD_NONZERO);
}
#endif

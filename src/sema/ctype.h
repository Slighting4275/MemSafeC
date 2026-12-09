#ifndef SC_SEMA_CTYPE_H
#define SC_SEMA_CTYPE_H

/*
 * The C integer type rules, shared by every pass that reasons about integer
 * values: which types are unsigned (plain char follows the target), integer
 * promotion, and the usual arithmetic conversions.
 *
 * Value-range analysis proves bounds checks redundant using these rules and
 * native lowering emits arithmetic using them, so the two must agree: keep
 * every such rule here rather than in a pass.
 */

#include "common/target.h"
#include "sema/type.h"

#include <stdint.h>

/* An integer type as the conversion rules see it. */
typedef struct ScCInt {
    uint32_t bits;    /* Width before promotion; 0 for a type that is not an integer. */
    bool is_unsigned;
    bool bit_precise; /* _BitInt(N): exempt from integer promotion (C23 6.3.1.1). */
} ScCInt;

/* True for bool, the unsigned fixed-width and standard types, plain char on
 * targets where it is unsigned, and unsigned _BitInt. False for everything
 * else, including enums, signed types, pointers and non-integers. */
bool sc_ctype_is_unsigned(const ScTargetInfo *target, const ScType *ty);

/* Integer promotion: an integer narrower than int becomes int. */
ScCInt sc_ctype_promote(ScCInt t);

/* The usual arithmetic conversions of two integer types: both are promoted;
 * equal widths are unsigned if either is; otherwise the wider type wins,
 * since a wider signed type represents every value of a narrower unsigned
 * one at the widths the targets have (32 and 64 bits). Either input with
 * bits == 0 gives bits == 0. */
ScCInt sc_ctype_common(ScCInt a, ScCInt b);

#endif /* SC_SEMA_CTYPE_H */

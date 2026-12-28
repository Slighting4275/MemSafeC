#ifndef SC_SEMA_CTYPE_H
#define SC_SEMA_CTYPE_H

/*
 * The C type rules every pass that reasons about scalar values shares: which
 * types are unsigned (plain char follows the target), integer promotion, the
 * usual arithmetic conversions, and the C type of an expression.
 *
 * The type checker records Safe C's types, which are not C's arithmetic
 * types: a binary operator gets its left operand's type and unary - and ~
 * their operand's (u16 * u16 is int in C; i8 + u32 is unsigned int). Native
 * lowering, Backend A's overflow checks and value-range analysis need C's
 * type, so they ask sc_ctype_of_expr here instead of deriving it themselves.
 */

#include "common/diag.h"
#include "common/target.h"
#include "sema/type.h"

#include <stdint.h>

typedef enum ScCKind : uint8_t { SC_C_OTHER = 0, SC_C_INT, SC_C_BOOL, SC_C_FLOAT } ScCKind;

/* A scalar type as C's conversion rules see it. */
typedef struct ScCType {
    ScCKind kind;
    uint32_t bits;    /* Width before promotion; 0 for an unknown integer. */
    bool is_u;
    bool bit_precise; /* _BitInt(N): exempt from integer promotion (C23 6.3.1.1); wraps at N bits. */
} ScCType;

/* An integer or bool: the types integer promotion and the usual arithmetic
 * conversions apply to. */
static inline bool sc_ctype_is_int(ScCType c) { return c.kind == SC_C_INT || c.kind == SC_C_BOOL; }

/* True for bool, the unsigned fixed-width and standard types, plain char on
 * targets where it is unsigned, and unsigned _BitInt. False for everything
 * else, including enums, signed types, pointers and non-integers. */
bool sc_ctype_is_unsigned(const ScTargetInfo *target, const ScType *ty);

/* The C type of a value of type ty: bool, an integer of its storage width
 * (enums included), _BitInt(N) of width N, a float of 32 or 64 bits, or
 * SC_C_OTHER of 64 bits (pointers are unsigned). */
ScCType sc_ctype_of_type(const ScTargetInfo *target, const ScType *ty);

/* Integer promotion: an integer or bool narrower than int becomes int.
 * Other kinds pass through. */
ScCType sc_ctype_promote(ScCType t);

/* The usual arithmetic conversions of two integers: both are promoted; equal
 * widths are unsigned if either is; otherwise the wider type wins, since a
 * wider signed type represents every value of a narrower unsigned one at the
 * widths the targets have (32 and 64 bits). A non-integer or unknown (0-bit)
 * input gives { SC_C_OTHER, 0 }. */
ScCType sc_ctype_common(ScCType a, ScCType b);

/* Common floating type of two arithmetic operands, or SC_C_OTHER. */
ScCType sc_ctype_common_float(ScCType a, ScCType b);

/* The bitfield a member expression names, or nullptr. */
const ScStructField *sc_expr_bitfield(const ScExpr *e);
bool sc_expr_packed_member(const ScExpr *e);
bool sc_address_calls(const ScExpr *e);

/*
 * The C type of a type-checked expression: arithmetic gets its operands'
 * common type (shifts and unary - + ~ the promoted operand), comparisons and
 * ! get int, ?: gets its arms' common type, and a bitfield of a declared type
 * of at most 32 bits gets its own width so that it promotes to int. Every
 * other expression has the C type of its recorded type. Nesting beyond the
 * recursion limit reports through diag and gives { SC_C_OTHER, 64 }.
 */
ScCType sc_ctype_of_expr(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *e);

/* Whether two types are the same apart from the qualifiers of the outermost
 * object, which decide what a conversion may do and are the caller's to check.
 * Everything below them must match exactly. */
bool sc_types_equal(const ScType *a, const ScType *b);

/* How a reference to `to` can come from a reference to `from`, by the objects
 * they refer to. Safe code has no pointer casts, so two objects of one type
 * are the same or disjoint, unless one can own the other. A type that is not
 * known can be anything. */
typedef struct ScRefRelation {
    bool copied;  /* It can be the same reference. */
    bool derived; /* It can refer to a part of the object, or to what a part owns. */
} ScRefRelation;
ScRefRelation sc_type_ref_relation(const ScType *from, const ScType *to);

/* Strict type identity for typedef redefinition checks: permits identical
 * re-declarations from a shared header while rejecting any differing type or
 * qualifier target. */
bool sc_typedef_types_same(const ScType *a, const ScType *b);

/* Whether two functions require the same locks, in any order. */
bool sc_func_locks_equal(const ScSymId *a, uint8_t ac, const ScSymId *b, uint8_t bc);

/* Type compatibility for _Generic, including nominal integer types and
 * qualifiers. The caller applies the controlling expression's conversions. */
bool sc_ctype_generic_compatible(const ScTargetInfo *target, const ScType *a, const ScType *b);

/* The type of a checked expression, retaining names such as long and
 * long long after the usual arithmetic conversions. */
ScType sc_ctype_value_type(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *expr);

#endif /* SC_SEMA_CTYPE_H */

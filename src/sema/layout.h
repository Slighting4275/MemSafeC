#ifndef SC_SEMA_LAYOUT_H
#define SC_SEMA_LAYOUT_H

#include "common/target.h"
#include "sema/type.h"

#include <stdint.h>

typedef struct ScLayout {
    uint64_t size;
    uint32_t align;
    bool has_padding;
} ScLayout;

[[nodiscard]] ScLayout sc_layout_prim(const ScTargetInfo *target, ScPrimKind prim);
[[nodiscard]] ScLayout sc_layout_of(const ScTargetInfo *target, ScType *ty);
void sc_layout_compute_struct(const ScTargetInfo *target, ScStructInfo *si);

/*
 * Safe sc_bit_cast type predicate (Q13 + Q17):
 * Returns true iff `ty` is a plain all-bit-patterns-valid numeric/byte type
 * (or zero-padding struct/array of such types) with zero interior, tail, or
 * recursive padding under `target`.
 */
[[nodiscard]] bool sc_type_is_bit_cast_valid(const ScTargetInfo *target, ScType *ty);

#endif /* SC_SEMA_LAYOUT_H */

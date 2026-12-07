#ifndef SC_STDLIB_SLICE_H
#define SC_STDLIB_SLICE_H

#include "safec23.h"
#include <stddef.h>

/*
 * Safe mutable slice split helper (Q6):
 * Splits a mutable slice `s` at `mid` into two disjoint non-overlapping slices
 * `[0..mid)` and `[mid..s.len)`, trapping if `mid > s.len`.
 */
#define SC_SPLIT_AT_MUT(SliceT, s, mid, out_left, out_right) \
    do {                                                     \
        SliceT _sc_s = (s);                                  \
        size_t _sc_m = (size_t)(mid);                        \
        if (_sc_m > _sc_s.len) SC_TRAP();                    \
        *(out_left) = (SliceT){ .ptr = _sc_s.ptr, .len = _sc_m }; \
        *(out_right) = (SliceT){ .ptr = _sc_s.ptr + _sc_m, .len = _sc_s.len - _sc_m }; \
    } while (0)

#endif /* SC_STDLIB_SLICE_H */

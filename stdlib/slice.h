#ifndef SC_STDLIB_SLICE_H
#define SC_STDLIB_SLICE_H

#include "safec23.h"
#include <stddef.h>

/*
 * Safe mutable slice split helper (Q6):
 * Splits a mutable slice `s` at `mid` into two disjoint non-overlapping slices
 * `[0..mid)` and `[mid..s.len)`, trapping on nullptr/aliased outputs, invalid
 * `{nullptr, >0}` slices, or `mid > s.len`.
 */
#define SC_SPLIT_AT_MUT(SliceT, s, mid, out_left, out_right)                               \
    do {                                                                                   \
        SliceT _sc_split_s = (s);                                                          \
        size_t _sc_split_m = (size_t)(mid);                                                \
        SliceT *_sc_split_l = (out_left);                                                  \
        SliceT *_sc_split_r = (out_right);                                                 \
        if (_sc_split_l == nullptr || _sc_split_r == nullptr ||                            \
            (const void *)_sc_split_l == (const void *)_sc_split_r ||                      \
            (_sc_split_s.ptr == nullptr && _sc_split_s.len != 0) ||                        \
            _sc_split_m > _sc_split_s.len) {                                               \
            SC_TRAP();                                                                     \
        }                                                                                  \
        *_sc_split_l = (SliceT){ .ptr = _sc_split_s.ptr, .len = _sc_split_m };             \
        *_sc_split_r = (SliceT){                                                           \
            .ptr = _sc_split_s.ptr != nullptr ? _sc_split_s.ptr + _sc_split_m : nullptr,   \
            .len = _sc_split_s.len - _sc_split_m,                                          \
        };                                                                                 \
    } while (0)

#endif /* SC_STDLIB_SLICE_H */

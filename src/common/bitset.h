#ifndef SC_COMMON_BITSET_H
#define SC_COMMON_BITSET_H

#include "common/arena.h"

#include <stddef.h>
#include <stdint.h>

typedef struct ScBitSet {
    uint64_t *words;
    uint32_t num_bits;
    uint32_t num_words;
} ScBitSet;

[[nodiscard]] ScBitSet sc_bitset_new(ScArena *arena, uint32_t num_bits);
[[nodiscard]] ScBitSet sc_bitset_clone(ScArena *arena, const ScBitSet *src);

void sc_bitset_clear_all(ScBitSet *bs);
void sc_bitset_set(ScBitSet *bs, uint32_t bit);
void sc_bitset_clear(ScBitSet *bs, uint32_t bit);
[[nodiscard]] bool sc_bitset_test(const ScBitSet *bs, uint32_t bit);

/* Returns true if `dst` changed (for Kildall fixed-point dataflow). */
[[nodiscard]] bool sc_bitset_union_with(ScBitSet *dst, const ScBitSet *src);
[[nodiscard]] bool sc_bitset_intersect_with(ScBitSet *dst, const ScBitSet *src);
[[nodiscard]] bool sc_bitset_diff_with(ScBitSet *dst, const ScBitSet *src);
[[nodiscard]] bool sc_bitset_equals(const ScBitSet *a, const ScBitSet *b);
[[nodiscard]] bool sc_bitset_intersects(const ScBitSet *a, const ScBitSet *b);
[[nodiscard]] uint32_t sc_bitset_count(const ScBitSet *bs);

#endif /* SC_COMMON_BITSET_H */

/*
 * The C API of bitset.h over the Safe C23 word loops in bitset.sc. This file only
 * allocates the words of a set and passes them on as a slice.
 *
 * build/safec23 links this file. Stage 0 links bitset.c. The proofs in verification/
 * read this file and the C of bitset.sc after preprocessing, and the linked objects are
 * compiled from those same .i files.
 */

#include "common/bitset.h"
#include "bitset_sc.h" /* Generated from bitset.sc by the bootstrap. */

#include <limits.h>
#include <stddef.h>

/* A set and its slice have the same words, and every word count fits a length. */
#define SAME_WORDS(slice, pointer)                                                                   \
    static_assert(_Generic(((slice){}).ptr, pointer: true, default: false) &&                        \
                  offsetof(slice, ptr) == offsetof(ScBitSet, words) &&                               \
                  sizeof(((slice){}).ptr) == sizeof(((ScBitSet){}).words) &&                         \
                  sizeof(((slice){}).len) >= sizeof(((ScBitSet){}).num_words))
static_assert(_Generic(((ScBitSet){}).words, uint64_t *: true, default: false));
SAME_WORDS(sc_slice_uint64_t, uint64_t *);
SAME_WORDS(sc_slice_c_uint64_t, const uint64_t *);
#undef SAME_WORDS
static_assert(sizeof(uint64_t) * CHAR_BIT == 64); /* bitset.sc finds bit b in word b >> 6. */

static uint32_t sc_words_for_bits(uint32_t num_bits) {
    return (uint32_t)(((uint64_t)num_bits + 63U) / 64U);
}

static sc_slice_uint64_t words_of(ScBitSet *bs) {
    return (sc_slice_uint64_t){ .ptr = bs->words, .len = bs->num_words };
}

static sc_slice_c_uint64_t const_words_of(const ScBitSet *bs) {
    return (sc_slice_c_uint64_t){ .ptr = bs->words, .len = bs->num_words };
}

ScBitSet sc_bitset_new(ScArena *arena, uint32_t num_bits) {
    uint32_t nw = sc_words_for_bits(num_bits);
    uint64_t *words = nw > 0 ? sc_arena_alloc_array(arena, uint64_t, nw) : nullptr;
    return (ScBitSet){
        .words = words,
        .num_bits = num_bits,
        .num_words = nw,
    };
}

ScBitSet sc_bitset_clone(ScArena *arena, const ScBitSet *src) {
    ScBitSet dst = sc_bitset_new(arena, src->num_bits);
    sc_bitset_core_copy(words_of(&dst), const_words_of(src));
    return dst;
}

void sc_bitset_clear_all(ScBitSet *bs) {
    sc_bitset_core_clear_all(words_of(bs));
}

void sc_bitset_set(ScBitSet *bs, uint32_t bit) {
    sc_bitset_core_set(words_of(bs), bs->num_bits, bit);
}

void sc_bitset_clear(ScBitSet *bs, uint32_t bit) {
    sc_bitset_core_clear(words_of(bs), bs->num_bits, bit);
}

bool sc_bitset_test(const ScBitSet *bs, uint32_t bit) {
    return sc_bitset_core_test(const_words_of(bs), bs->num_bits, bit);
}

/* `dst` and `src` may be the same set: see bitset.sc. */
bool sc_bitset_union_with(ScBitSet *dst, const ScBitSet *src) {
    return sc_bitset_core_union_with(words_of(dst), const_words_of(src));
}

bool sc_bitset_intersect_with(ScBitSet *dst, const ScBitSet *src) {
    return sc_bitset_core_intersect_with(words_of(dst), const_words_of(src));
}

bool sc_bitset_diff_with(ScBitSet *dst, const ScBitSet *src) {
    return sc_bitset_core_diff_with(words_of(dst), const_words_of(src));
}

bool sc_bitset_equals(const ScBitSet *a, const ScBitSet *b) {
    if (a->num_bits != b->num_bits) return false;
    return sc_bitset_core_equals(const_words_of(a), const_words_of(b));
}

bool sc_bitset_intersects(const ScBitSet *a, const ScBitSet *b) {
    return sc_bitset_core_intersects(const_words_of(a), const_words_of(b));
}

uint32_t sc_bitset_count(const ScBitSet *bs) {
    return sc_bitset_core_count(const_words_of(bs));
}

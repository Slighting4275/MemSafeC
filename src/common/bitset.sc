/*
 * The word loops of the bit sets that the borrow checker, the region checker and the
 * back ends use. The bootstrap emits this unit with `emit-c --lib`; bitset_host.c
 * allocates the words and adapts it to the C API in bitset.h.
 *
 * A set of `num_bits` bits is a slice of num_bits / 64 words, rounded up. Bit b is
 * bit b % 64 of word b / 64. The bits past `num_bits` in the last word stay zero.
 *
 * Stage 0 cannot link this module, because it needs bit sets to emit it. It has
 * bitset.c instead, which nothing else links. The proofs in verification/ read the C
 * that this unit becomes, not bitset.c.
 *
 * An operation on two sets reads both words at i before it writes the one in `dst`,
 * and slices are not `restrict` in C. So C may pass the same set twice.
 */

#include <stddef.h>
#include <stdint.h>

static uint64_t mask_of(uint32_t bit) {
    return (uint64_t)1 << (bit & 63);
}

static size_t shorter(size_t a, size_t b) {
    return a < b ? a : b;
}

void sc_bitset_core_clear_all(uint64_t[_Slice] words) {
    for (size_t i = 0; i < words.len; ++i) words[i] = 0;
}

/* A bit past the end is ignored. */
void sc_bitset_core_set(uint64_t[_Slice] words, uint32_t num_bits, uint32_t bit) {
    if (bit >= num_bits) return;
    words[bit >> 6] |= mask_of(bit);
}

void sc_bitset_core_clear(uint64_t[_Slice] words, uint32_t num_bits, uint32_t bit) {
    if (bit >= num_bits) return;
    words[bit >> 6] &= ~mask_of(bit);
}

/* A bit past the end is not in the set. */
bool sc_bitset_core_test(const uint64_t[_Slice] words, uint32_t num_bits, uint32_t bit) {
    if (bit >= num_bits) return false;
    return (words[bit >> 6] & mask_of(bit)) != 0;
}

/* Copies the words that both have. */
void sc_bitset_core_copy(uint64_t[_Slice] dst, const uint64_t[_Slice] src) {
    size_t n = shorter(dst.len, src.len);
    for (size_t i = 0; i < n; ++i) dst[i] = src[i];
}

/* These three return whether `dst` changed. Words that `src` does not have are zero. */
bool sc_bitset_core_union_with(uint64_t[_Slice] dst, const uint64_t[_Slice] src) {
    size_t n = shorter(dst.len, src.len);
    bool changed = false;
    for (size_t i = 0; i < n; ++i) {
        uint64_t old = dst[i];
        uint64_t updated = old | src[i];
        if (updated != old) {
            dst[i] = updated;
            changed = true;
        }
    }
    return changed;
}

bool sc_bitset_core_intersect_with(uint64_t[_Slice] dst, const uint64_t[_Slice] src) {
    size_t n = shorter(dst.len, src.len);
    bool changed = false;
    for (size_t i = 0; i < n; ++i) {
        uint64_t old = dst[i];
        uint64_t updated = old & src[i];
        if (updated != old) {
            dst[i] = updated;
            changed = true;
        }
    }
    for (size_t i = n; i < dst.len; ++i) {
        if (dst[i] != 0) {
            dst[i] = 0;
            changed = true;
        }
    }
    return changed;
}

bool sc_bitset_core_diff_with(uint64_t[_Slice] dst, const uint64_t[_Slice] src) {
    size_t n = shorter(dst.len, src.len);
    bool changed = false;
    for (size_t i = 0; i < n; ++i) {
        uint64_t old = dst[i];
        uint64_t updated = old & ~src[i];
        if (updated != old) {
            dst[i] = updated;
            changed = true;
        }
    }
    return changed;
}

/* Sets of different lengths differ. */
bool sc_bitset_core_equals(const uint64_t[_Slice] a, const uint64_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

bool sc_bitset_core_intersects(const uint64_t[_Slice] a, const uint64_t[_Slice] b) {
    size_t n = shorter(a.len, b.len);
    for (size_t i = 0; i < n; ++i) {
        if ((a[i] & b[i]) != 0) return true;
    }
    return false;
}

uint32_t sc_bitset_core_count(const uint64_t[_Slice] words) {
    uint32_t total = 0;
    for (size_t i = 0; i < words.len; ++i) total += (uint32_t)sc_popcount64(words[i]);
    return total;
}

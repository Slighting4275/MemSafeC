#include "common/bitset.h"

#include <string.h>

static uint32_t sc_words_for_bits(uint32_t num_bits) {
    return (uint32_t)(((uint64_t)num_bits + 63U) / 64U);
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
    if (src->num_words > 0) {
        memcpy(dst.words, src->words, src->num_words * sizeof(uint64_t));
    }
    return dst;
}

void sc_bitset_clear_all(ScBitSet *bs) {
    if (bs->num_words > 0) {
        memset(bs->words, 0, bs->num_words * sizeof(uint64_t));
    }
}

void sc_bitset_set(ScBitSet *bs, uint32_t bit) {
    if (bit >= bs->num_bits) {
        return;
    }
    bs->words[bit / 64U] |= (1ULL << (bit % 64U));
}

void sc_bitset_clear(ScBitSet *bs, uint32_t bit) {
    if (bit >= bs->num_bits) {
        return;
    }
    bs->words[bit / 64U] &= ~(1ULL << (bit % 64U));
}

bool sc_bitset_test(const ScBitSet *bs, uint32_t bit) {
    if (bit >= bs->num_bits) {
        return false;
    }
    return (bs->words[bit / 64U] & (1ULL << (bit % 64U))) != 0;
}

bool sc_bitset_union_with(ScBitSet *dst, const ScBitSet *src) {
    uint32_t n = dst->num_words < src->num_words ? dst->num_words : src->num_words;
    bool changed = false;
    for (uint32_t i = 0; i < n; ++i) {
        uint64_t old = dst->words[i];
        uint64_t updated = old | src->words[i];
        if (updated != old) {
            dst->words[i] = updated;
            changed = true;
        }
    }
    return changed;
}

bool sc_bitset_intersect_with(ScBitSet *dst, const ScBitSet *src) {
    uint32_t n = dst->num_words < src->num_words ? dst->num_words : src->num_words;
    bool changed = false;
    for (uint32_t i = 0; i < n; ++i) {
        uint64_t old = dst->words[i];
        uint64_t updated = old & src->words[i];
        if (updated != old) {
            dst->words[i] = updated;
            changed = true;
        }
    }
    for (uint32_t i = n; i < dst->num_words; ++i) {
        if (dst->words[i] != 0) {
            dst->words[i] = 0;
            changed = true;
        }
    }
    return changed;
}

bool sc_bitset_diff_with(ScBitSet *dst, const ScBitSet *src) {
    uint32_t n = dst->num_words < src->num_words ? dst->num_words : src->num_words;
    bool changed = false;
    for (uint32_t i = 0; i < n; ++i) {
        uint64_t old = dst->words[i];
        uint64_t updated = old & ~src->words[i];
        if (updated != old) {
            dst->words[i] = updated;
            changed = true;
        }
    }
    return changed;
}

bool sc_bitset_equals(const ScBitSet *a, const ScBitSet *b) {
    if (a->num_bits != b->num_bits) {
        return false;
    }
    if (a->num_words == 0) {
        return true;
    }
    return memcmp(a->words, b->words, a->num_words * sizeof(uint64_t)) == 0;
}

bool sc_bitset_intersects(const ScBitSet *a, const ScBitSet *b) {
    uint32_t n = a->num_words < b->num_words ? a->num_words : b->num_words;
    for (uint32_t i = 0; i < n; ++i) {
        if ((a->words[i] & b->words[i]) != 0) {
            return true;
        }
    }
    return false;
}

uint32_t sc_bitset_count(const ScBitSet *bs) {
    uint32_t total = 0;
    for (uint32_t i = 0; i < bs->num_words; ++i) {
        total += (uint32_t)__builtin_popcountll(bs->words[i]);
    }
    return total;
}

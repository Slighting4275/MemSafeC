/* See selfhost_bitset.h. */

#include "selfhost_bitset.h"
#include "bitset_sc.h"
#include "common/bitset.h"
#include "test_process.h"

#include <inttypes.h>
#include <string.h>

#define sc_bitset_new stage0_bitset_new
#define sc_bitset_clone stage0_bitset_clone
#define sc_bitset_clear_all stage0_bitset_clear_all
#define sc_bitset_set stage0_bitset_set
#define sc_bitset_clear stage0_bitset_clear
#define sc_bitset_test stage0_bitset_test
#define sc_bitset_union_with stage0_bitset_union_with
#define sc_bitset_intersect_with stage0_bitset_intersect_with
#define sc_bitset_diff_with stage0_bitset_diff_with
#define sc_bitset_equals stage0_bitset_equals
#define sc_bitset_intersects stage0_bitset_intersects
#define sc_bitset_count stage0_bitset_count
#include "common/bitset.c"
#undef sc_bitset_new
#undef sc_bitset_clone
#undef sc_bitset_clear_all
#undef sc_bitset_set
#undef sc_bitset_clear
#undef sc_bitset_test
#undef sc_bitset_union_with
#undef sc_bitset_intersect_with
#undef sc_bitset_diff_with
#undef sc_bitset_equals
#undef sc_bitset_intersects
#undef sc_bitset_count

typedef struct Api {
    ScBitSet (*make)(ScArena *arena, uint32_t num_bits);
    ScBitSet (*clone)(ScArena *arena, const ScBitSet *src);
    void (*clear_all)(ScBitSet *bs);
    void (*set)(ScBitSet *bs, uint32_t bit);
    void (*clear)(ScBitSet *bs, uint32_t bit);
    bool (*test)(const ScBitSet *bs, uint32_t bit);
    bool (*updates[3])(ScBitSet *dst, const ScBitSet *src); /* Union, intersection and difference. */
    bool (*equals)(const ScBitSet *a, const ScBitSet *b);
    bool (*intersects)(const ScBitSet *a, const ScBitSet *b);
    uint32_t (*count)(const ScBitSet *bs);
} Api;

static const Api STAGE0 = {
    stage0_bitset_new, stage0_bitset_clone, stage0_bitset_clear_all, stage0_bitset_set, stage0_bitset_clear, stage0_bitset_test,
    { stage0_bitset_union_with, stage0_bitset_intersect_with, stage0_bitset_diff_with },
    stage0_bitset_equals, stage0_bitset_intersects, stage0_bitset_count,
};
static const Api SHIPPED = {
    sc_bitset_new, sc_bitset_clone, sc_bitset_clear_all, sc_bitset_set, sc_bitset_clear, sc_bitset_test,
    { sc_bitset_union_with, sc_bitset_intersect_with, sc_bitset_diff_with },
    sc_bitset_equals, sc_bitset_intersects, sc_bitset_count,
};

/* ==== Sets ==== */

static const uint32_t WIDTHS[] = { 0, 1, 63, 64, 65, 127, 128, 129, 256, 1000 };
static constexpr size_t WIDTH_COUNT = sizeof WIDTHS / sizeof *WIDTHS;

/* DIRTY also has the bits past the width, which no operation in bitset.h sets. */
typedef enum Pattern { EMPTY, FULL, FIRST, LAST, THIRDS, MIXED, DIRTY, PATTERNS } Pattern;

static bool has(Pattern p, uint32_t width, uint32_t bit) {
    switch (p) {
    case FULL: return true;
    case FIRST: return bit == 0;
    case LAST: return bit == width - 1;
    case THIRDS: return bit % 3 == 0;
    case MIXED: return (bit * 2654435761U + width) >> 31 != 0;
    default: return false;
    }
}

static void fill(ScBitSet *s, Pattern p) {
    for (uint32_t w = 0; w < s->num_words; ++w) {
        s->words[w] = p == DIRTY ? UINT64_MAX : 0;
        for (uint32_t i = 0; i < 64 && w * 64 + i < s->num_bits; ++i) s->words[w] |= (uint64_t)has(p, s->num_bits, w * 64 + i) << i;
    }
}

static bool same_set(const ScBitSet *a, const ScBitSet *b) {
    return a->num_bits == b->num_bits && a->num_words == b->num_words && (a->words == nullptr) == (b->words == nullptr) &&
           (a->num_words == 0 || memcmp(a->words, b->words, a->num_words * sizeof *a->words) == 0);
}

/* Bits in and past a set of `width`, the last of them past any set. */
static constexpr size_t EDGES = 14;
static uint32_t edge(uint32_t width, size_t i) {
    const uint32_t bits[] = { 0, 1, 62, 63, 64, 65, 127, 128, width - 1, width, width + 1, width + 63, width + 64, UINT32_MAX };
    static_assert(sizeof bits / sizeof *bits == EDGES);
    return bits[i];
}

/* ==== The comparison ==== */

typedef struct Pair {
    ScBitSet a, b; /* The same set, for either API. */
} Pair;

static Pair make(ScArena *arena, const Api *a, const Api *b, uint32_t width, Pattern p) {
    Pair s = { a->make(arena, width), b->make(arena, width) };
    fill(&s.a, p);
    fill(&s.b, p);
    return s;
}

static bool one_bit(ScArena *arena, const Api *a, const Api *b, uint32_t width, uint32_t bit) {
    Pair s = make(arena, a, b, width, EMPTY), full = make(arena, a, b, width, FULL);
    a->set(&s.a, bit);
    b->set(&s.b, bit);
    a->clear(&full.a, bit);
    b->clear(&full.b, bit);
    return same_set(&s.a, &s.b) && a->test(&s.a, bit) == b->test(&s.b, bit) && same_set(&full.a, &full.b) &&
           a->test(&full.a, bit) == b->test(&full.b, bit) && a->count(&s.a) == b->count(&s.b);
}

static bool one_set(ScArena *arena, const Api *a, const Api *b, uint32_t width, Pattern p) {
    Pair s = make(arena, a, b, width, p);
    const ScBitSet clone_a = a->clone(arena, &s.a), clone_b = b->clone(arena, &s.b);
    bool same = same_set(&clone_a, &clone_b) && (width == 0 || clone_b.words != s.b.words) && a->count(&s.a) == b->count(&s.b) &&
                /* The same set twice. */
                a->equals(&s.a, &s.a) == b->equals(&s.b, &s.b) && a->intersects(&s.a, &s.a) == b->intersects(&s.b, &s.b);
    for (size_t i = 0; i < 3; ++i) {
        Pair self = make(arena, a, b, width, p);
        same &= a->updates[i](&self.a, &self.a) == b->updates[i](&self.b, &self.b) && same_set(&self.a, &self.b);
    }
    a->clear_all(&s.a);
    b->clear_all(&s.b);
    return same && same_set(&s.a, &s.b);
}

static bool two_sets(ScArena *arena, const Api *a, const Api *b, uint32_t width, Pattern p, uint32_t other_width, Pattern q) {
    Pair s = make(arena, a, b, width, p), other = make(arena, a, b, other_width, q);
    bool same = a->equals(&s.a, &other.a) == b->equals(&s.b, &other.b) && a->intersects(&s.a, &other.a) == b->intersects(&s.b, &other.b);
    for (size_t i = 0; i < 3; ++i) {
        Pair dst = make(arena, a, b, width, p);
        same &= a->updates[i](&dst.a, &other.a) == b->updates[i](&dst.b, &other.b) && same_set(&dst.a, &dst.b);
        same &= a->updates[i](&dst.a, &other.a) == b->updates[i](&dst.b, &other.b); /* Now without a change. */
    }
    return same && same_set(&other.a, &other.b);
}

/* How many comparisons fail, and in `total` how many there were. */
static size_t differences(const Api *a, const Api *b, size_t *total) {
    size_t failed = 0;
    for (size_t i = 0; i < WIDTH_COUNT; ++i) {
        const uint32_t width = WIDTHS[i];
        ScArena arena;
        sc_arena_init(&arena, 1 << 20);
        const ScBitSet new_a = a->make(&arena, width), new_b = b->make(&arena, width);
        failed += !same_set(&new_a, &new_b);
        ++*total;
        for (uint32_t bit = 0; bit < width + 130; ++bit, ++*total) failed += !one_bit(&arena, a, b, width, bit);
        for (size_t e = 0; e < EDGES; ++e, ++*total) failed += !one_bit(&arena, a, b, width, edge(width, e));
        for (Pattern p = EMPTY; p < PATTERNS; ++p) {
            failed += !one_set(&arena, a, b, width, p);
            ++*total;
            for (size_t k = 0; k < WIDTH_COUNT; ++k)
                for (Pattern q = EMPTY; q < PATTERNS; ++q, ++*total) failed += !two_sets(&arena, a, b, width, p, WIDTHS[k], q);
        }
        sc_arena_destroy(&arena);
    }
    return failed;
}

/* ==== Faults, one for each operation ==== */

static ScBitSet used_make(ScArena *arena, uint32_t num_bits) {
    ScBitSet s = stage0_bitset_new(arena, num_bits);
    if (num_bits > 256) s.words[s.num_words - 1] = 1;
    return s;
}
static ScBitSet short_clone(ScArena *arena, const ScBitSet *src) {
    ScBitSet s = stage0_bitset_clone(arena, src);
    if (s.num_words > 1) s.words[s.num_words - 1] = 0;
    return s;
}
static void short_clear_all(ScBitSet *bs) {
    if (bs->num_words > 0) memset(bs->words, 0, (bs->num_words - 1) * sizeof *bs->words);
}
static void padding_set(ScBitSet *bs, uint32_t bit) { /* The guard rounds up to whole words. */
    if (bit / 64 < bs->num_words) bs->words[bit / 64] |= (uint64_t)1 << (bit % 64);
}
static void low_clear(ScBitSet *bs, uint32_t bit) { /* The mask is that of bit % 32. */
    if (bit < bs->num_bits) bs->words[bit / 64] &= ~((uint64_t)1 << (bit % 32));
}
static bool wrapped_test(const ScBitSet *bs, uint32_t bit) {
    return bs->num_bits != 0 && stage0_bitset_test(bs, bit % bs->num_bits);
}
static bool quiet_union(ScBitSet *dst, const ScBitSet *src) {
    return stage0_bitset_union_with(dst, src) && dst != src && dst->num_words != 1;
}
static bool prefix_intersect(ScBitSet *dst, const ScBitSet *src) { /* Keeps the words that src does not have. */
    bool changed = false;
    for (uint32_t i = 0; i < dst->num_words && i < src->num_words; ++i) {
        changed |= (dst->words[i] & ~src->words[i]) != 0;
        dst->words[i] &= src->words[i];
    }
    return changed;
}
static bool alias_diff(ScBitSet *dst, const ScBitSet *src) { /* Wrong only for the same set twice. */
    return dst != src && stage0_bitset_diff_with(dst, src);
}
static bool words_equal(const ScBitSet *a, const ScBitSet *b) { /* Ignores the widths. */
    return a->num_words == b->num_words && (a->num_words == 0 || memcmp(a->words, b->words, a->num_words * sizeof *a->words) == 0);
}
static bool first_intersects(const ScBitSet *a, const ScBitSet *b) {
    return a->num_words != 0 && b->num_words != 0 && (a->words[0] & b->words[0]) != 0;
}
static uint32_t low_count(const ScBitSet *bs) { /* Without the bits past the width. */
    uint32_t total = 0;
    for (uint32_t i = 0; i < bs->num_bits; ++i) total += stage0_bitset_test(bs, i);
    return total;
}

static size_t find_faults(void) {
    Api faults[12];
    for (size_t i = 0; i < sizeof faults / sizeof *faults; ++i) faults[i] = SHIPPED;
    faults[0].make = used_make;
    faults[1].clone = short_clone;
    faults[2].clear_all = short_clear_all;
    faults[3].set = padding_set;
    faults[4].clear = low_clear;
    faults[5].test = wrapped_test;
    faults[6].updates[0] = quiet_union;
    faults[7].updates[1] = prefix_intersect;
    faults[8].updates[2] = alias_diff;
    faults[9].equals = words_equal;
    faults[10].intersects = first_intersects;
    faults[11].count = low_count;
    for (size_t i = 0; i < sizeof faults / sizeof *faults; ++i) {
        size_t total = 0;
        const size_t found = differences(&STAGE0, &faults[i], &total);
        if (found == 0) fprintf(stderr, "bitset fault %zu is not found\n", i);
        REQUIRE(found > 0 && found < total);
    }
    return sizeof faults / sizeof *faults;
}

/* ==== What bitset.sc does to a slice that bitset.h does not show ==== */

static void check_copy(void) {
    ScArena arena;
    sc_arena_init(&arena, 1 << 16);
    for (size_t i = 0; i < WIDTH_COUNT; ++i) for (size_t k = 0; k < WIDTH_COUNT; ++k) {
        ScBitSet dst = stage0_bitset_new(&arena, WIDTHS[i]), src = stage0_bitset_new(&arena, WIDTHS[k]);
        fill(&dst, THIRDS);
        fill(&src, MIXED);
        const ScBitSet before = stage0_bitset_clone(&arena, &dst);
        /* A set onto itself, then onto another. */
        sc_bitset_core_copy((sc_slice_uint64_t){ dst.words, dst.num_words }, (sc_slice_c_uint64_t){ dst.words, dst.num_words });
        REQUIRE(same_set(&dst, &before));
        sc_bitset_core_copy((sc_slice_uint64_t){ dst.words, dst.num_words }, (sc_slice_c_uint64_t){ src.words, src.num_words });
        for (uint32_t w = 0; w < dst.num_words; ++w) REQUIRE(dst.words[w] == (w < src.num_words ? src.words[w] : before.words[w]));
    }
    sc_arena_destroy(&arena);
}

/* ==== Queries ==== */

static void print_words(FILE *out, const ScBitSet *s) {
    for (uint32_t i = 0; i < s->num_words; ++i) fprintf(out, " %" PRIu64, s->words[i]);
}

/* A line for the harness, and what bitset.c makes of it. */
static void ask(FILE *queries, FILE *answers, uint32_t width, Pattern p, uint32_t other_width, Pattern q, uint32_t bit) {
    ScArena arena;
    sc_arena_init(&arena, 1 << 14);
    ScBitSet a = stage0_bitset_new(&arena, width), b = stage0_bitset_new(&arena, other_width);
    fill(&a, p);
    fill(&b, q);
    fprintf(queries, "%" PRIu32, width);
    print_words(queries, &a);
    fprintf(queries, " %" PRIu32, other_width);
    print_words(queries, &b);
    fprintf(queries, " %" PRIu32 "\n", bit);

    ScBitSet x = stage0_bitset_clone(&arena, &a);
    stage0_bitset_set(&x, bit);
    fputs("set", answers);
    print_words(answers, &x);
    x = stage0_bitset_clone(&arena, &a);
    stage0_bitset_clear(&x, bit);
    fputs(" clear", answers);
    print_words(answers, &x);
    static const char *const NAMES[] = { "union", "intersect", "diff" };
    for (size_t i = 0; i < 3; ++i) {
        x = stage0_bitset_clone(&arena, &a);
        fprintf(answers, " %s %d", NAMES[i], STAGE0.updates[i](&x, &b));
        print_words(answers, &x);
    }
    x = stage0_bitset_clone(&arena, &a);
    for (uint32_t i = 0; i < a.num_words && i < b.num_words; ++i) x.words[i] = b.words[i];
    fputs(" copy", answers);
    print_words(answers, &x);
    stage0_bitset_clear_all(&x);
    fputs(" none", answers);
    print_words(answers, &x);
    fprintf(answers, " test %d equals %d intersects %d count %" PRIu32 " self %d %d\n", stage0_bitset_test(&a, bit),
            stage0_bitset_equals(&a, &b), stage0_bitset_intersects(&a, &b), stage0_bitset_count(&a), stage0_bitset_equals(&a, &a),
            stage0_bitset_intersects(&a, &a));
    sc_arena_destroy(&arena);
}

BitsetCounts selfhost_bitset_cases(FILE *queries, FILE *answers) {
    BitsetCounts counts = { .widths = WIDTH_COUNT };
    REQUIRE(differences(&STAGE0, &SHIPPED, &counts.comparisons) == 0);
    counts.faults = find_faults();
    check_copy();
    for (size_t i = 0; i < WIDTH_COUNT; ++i) {
        for (size_t e = 0; e < EDGES; ++e, ++counts.queries) ask(queries, answers, WIDTHS[i], THIRDS, WIDTHS[i], THIRDS, edge(WIDTHS[i], e));
        for (size_t k = 0; k < WIDTH_COUNT; ++k)
            for (Pattern p = EMPTY; p < PATTERNS; ++p, ++counts.queries)
                ask(queries, answers, WIDTHS[i], p, WIDTHS[k], (Pattern)((p * 3 + k) % PATTERNS), edge(WIDTHS[i], (k + p) % EDGES));
    }
    return counts;
}

#ifndef MSC_VERIFICATION_BITSET_UNITS_H
#define MSC_VERIFICATION_BITSET_UNITS_H

/* The two units behind bitset.h in build/safec23, read from the .i files that their
 * objects are compiled from:
 *
 *   core  selfhost/bitset_sc.i    what stage 0 emits for bitset.sc
 *   host  common/bitset_host.i    the C API, which passes each set on as a slice
 *
 * The emitter wraps comparisons, shifts, checked subscripts and compound assignments
 * in statement expressions. bu_plain() replaces each known wrapper, matched token by
 * token, with the C it stands for. A wrapper that differs in any token stays as it is,
 * and its reserved _sc_ names then reject the whole unit. So a changed or missing check
 * is never read as a check.
 *
 * In the result `s [ i ]` is a checked subscript of the slice s, and `s . ptr [ i ]` one
 * that the emitter left unchecked. bu_admit() accepts the two units only as a whole,
 * and derives that no check can fail and no unchecked subscript is out of range. The
 * decoders of the callers then read the operators of single functions from the text. */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { BU_RAW = 512 * 1024, BU_TEXT = 16 * 1024, BU_HOLES = 4, BU_OPERATOR = 3 };

typedef struct BuToken { const char *at; size_t size; } BuToken;
typedef struct BuText { char text[BU_TEXT]; size_t size; bool bad; } BuText;
typedef struct BuUnits { char core_raw[BU_RAW], host_raw[BU_RAW]; BuText core, host; } BuUnits;

static BuToken bu_token(const char **in) {
    const char *at = *in;
    for (;;) {
        while (isspace((unsigned char)*at)) ++at;
        /* Location records only. */
        if (at[0] != '#' || at[1] != ' ' || !isdigit((unsigned char)at[2])) break;
        while (*at != '\0' && *at != '\n') ++at;
    }
    const char *end = at;
    if (isalnum((unsigned char)*end) || *end == '_') {
        do ++end; while (isalnum((unsigned char)*end) || *end == '_');
    } else if (*end != '\0') {
        static const char *const PAIRS[] = { "++", "--", "->", "||", "&&", "==", "!=", "<=", ">=", "<<", ">>" };
        ++end;
        for (size_t i = 0; i < sizeof PAIRS / sizeof *PAIRS; ++i) end += end == at + 1 && memcmp(at, PAIRS[i], 2) == 0;
    }
    *in = end;
    return (BuToken){ at, (size_t)(end - at) };
}

static bool bu_is(BuToken t, const char *word) {
    return t.size == strlen(word) && memcmp(t.at, word, t.size) == 0;
}

static bool bu_one_of(BuToken t, const char *const *words) {
    while (*words != nullptr && !bu_is(t, *words)) ++words;
    return *words != nullptr;
}

/* Each wrapper and what it means. $N and @N are balanced and end before the closing
 * parenthesis that follows; $N keeps its value inside any operator. # is an operator. */
static const struct { const char *wrapper, *plain; } BU_FORMS[] = {
#define BU_COMPARE "( { auto _sc_cmp_a = + ( $0 ) ; auto _sc_cmp_b = + ( $1 ) ; typeof ( _sc_cmp_a + _sc_cmp_b ) " \
                   "_sc_cmp_x = _sc_cmp_a , _sc_cmp_y = _sc_cmp_b ; _sc_cmp_x # _sc_cmp_y ; } )"
    { "( " BU_COMPARE " ) != 0", "( $0 # $1 )" },
    { BU_COMPARE, "( $0 # $1 )" },
#undef BU_COMPARE
    { "( * ( { auto _sc_s = ( $0 ) ; size_t _sc_i = ( size_t ) ( $1 ) ; if ( _sc_i >= _sc_s . len ) __builtin_trap ( ) ; "
      "& _sc_s . ptr [ _sc_i ] ; } ) )", "$0 [ @1 ]" },
    { "( { auto _sc_a = ( $0 ) ; auto _sc_b = ( $1 ) ; do { if ( ( unsigned long long ) ( _sc_b ) >= "
      "( sizeof ( + ( _sc_a ) ) * 8 ) ) __builtin_trap ( ) ; } while ( 0 ) ; _sc_a # _sc_b ; } )", "( $0 # $1 )" },
    { "( { auto _sc_b = + ( $1 ) ; ( { auto _sc_p = & ( $0 ) ; ( * _sc_p ) = ( $2 ) ( ( * _sc_p ) # _sc_b ) ; } ) ; } )",
      "@0 # = ( @2 ) ( @1 )" },
    { "( { auto _sc_p = & ( $0 ) ; auto _sc_b = + ( $1 ) ; ( * _sc_p ) = ( $2 ) ( ( * _sc_p ) # _sc_b ) ; } )",
      "@0 # = ( @2 ) ( @1 )" },
    { "static_assert ( $0 ) ;", "" },
    { "( void ) ( ( $0 ) ) ;", "@0 ;" },
    { "( void ) ( $0 ) ;", "@0 ;" },
    { "( void ) ( ( ++ $0 ) )", "++ @0" },
    { "[ [ maybe_unused ] ]", "" },
};

/* The words of a form are separated by spaces. */
static BuToken bu_word(const char **form) {
    while (**form == ' ') ++*form;
    const char *at = *form;
    while (**form != '\0' && **form != ' ') ++*form;
    return (BuToken){ at, (size_t)(*form - at) };
}

static bool bu_match(const char *form, const char **in, BuToken holes[BU_HOLES]) {
    static const char *const OPERATORS[] = { "<", "<=", ">", ">=", "==", "!=", "<<", ">>", "|", "&", "^", "+", "-", nullptr };
    static const char *const OPEN[] = { "(", "[", "{", nullptr }, *const CLOSE[] = { ")", "]", "}", nullptr };
    const char *next = *in;
    for (BuToken want = bu_word(&form); want.size != 0; want = bu_word(&form)) {
        if (want.at[0] == '$' && want.size == 2) {
            const char *look = next, *end = next;
            size_t depth = 0;
            for (;;) {
                BuToken t = bu_token(&look);
                if (t.size == 0) return false;
                if (bu_one_of(t, OPEN)) ++depth;
                else if (bu_one_of(t, CLOSE) && depth-- == 0) break;
                end = look;
            }
            /* A block would lose the parentheses that make it an expression. */
            const char *first = next;
            if (end == next || bu_is(bu_token(&first), "{")) return false;
            holes[want.at[1] - '0'] = (BuToken){ next, (size_t)(end - next) };
            next = end;
            continue;
        }
        BuToken got = bu_token(&next);
        if (bu_is(want, "#") && bu_one_of(got, OPERATORS)) holes[BU_OPERATOR] = got;
        else if (got.size != want.size || memcmp(got.at, want.at, got.size) != 0) return false;
    }
    *in = next;
    return true;
}

static void bu_put(BuText *out, BuToken t) {
    if (out->size + t.size + 2 > BU_TEXT) {
        out->bad = true;
        return;
    }
    if (out->size != 0) out->text[out->size++] = ' ';
    memcpy(out->text + out->size, t.at, t.size);
    out->size += t.size;
    out->text[out->size] = '\0';
}

/* A name, a number or one pair of parentheses, then any calls, subscripts and members. */
static bool bu_postfix(const char *text) {
    BuToken t = bu_token(&text);
    if (!bu_is(t, "(") && !isalnum((unsigned char)*t.at) && *t.at != '_') return false;
    size_t depth = bu_is(t, "(");
    for (t = bu_token(&text); t.size != 0; t = bu_token(&text)) {
        if (bu_is(t, "(") || bu_is(t, "[")) ++depth;
        else if (bu_is(t, ")") || bu_is(t, "]")) --depth;
        else if (depth == 0 && bu_is(t, ".")) (void)bu_token(&text);
        else if (depth == 0) return false; /* This includes the operand of a cast. */
    }
    return true;
}

static void bu_plain(BuText *out, const char *in, const char *end) {
    static const char *const REFUSED[] = { "typeof", "auto", "restrict", "volatile", "goto", "asm", "__asm__", "__builtin_trap", nullptr };
    BuToken before = {};
    while (!out->bad) {
        const char *next = in;
        BuToken t = bu_token(&next);
        if (t.size == 0 || t.at >= end) return;
        BuToken holes[BU_HOLES] = {};
        const char *plain = nullptr;
        for (size_t i = 0; plain == nullptr && i < sizeof BU_FORMS / sizeof *BU_FORMS; ++i) {
            const char *after = in;
            if (!bu_match(BU_FORMS[i].wrapper, &after, holes) || after > end) continue;
            plain = BU_FORMS[i].plain;
            next = after;
        }
        if (plain == nullptr) {
            /* An array subscript would look like a checked one. */
            if ((t.size >= 4 && memcmp(t.at, "_sc_", 4) == 0) || bu_one_of(t, REFUSED) || (bu_is(t, "[") && !bu_is(before, "ptr"))) out->bad = true;
            bu_put(out, t);
        } else for (BuToken w = bu_word(&plain); w.size != 0; w = bu_word(&plain)) {
            if (w.at[0] != '$' && w.at[0] != '@') {
                bu_put(out, bu_is(w, "#") ? holes[BU_OPERATOR] : w);
                continue;
            }
            const BuToken hole = holes[w.at[1] - '0'];
            const size_t at = out->size;
            bu_plain(out, hole.at, hole.at + hole.size);
            if (out->bad || w.at[0] == '@' || bu_postfix(out->text + at)) continue;
            if (out->size + 5 > BU_TEXT) out->bad = true;
            else {
                memmove(out->text + at + 2, out->text + at, out->size - at + 1);
                memcpy(out->text + at, " (", 2);
                out->size += 2;
                bu_put(out, (BuToken){ ")", 1 });
            }
        }
        before = t;
        in = next;
    }
}

/* Both units start at the slice types, which are the first thing of their own. */
static bool bu_refresh(BuUnits *u) {
    const char *const raws[] = { u->core_raw, u->host_raw };
    BuText *const texts[] = { &u->core, &u->host };
    for (size_t i = 0; i < 2; ++i) {
        static const char FIRST[] = "typedef struct sc_slice_uint64_t {";
        const char *start = strstr(raws[i], FIRST);
        texts[i]->size = 0;
        texts[i]->text[0] = '\0';
        texts[i]->bad = start == nullptr || strstr(start + 1, FIRST) != nullptr;
        if (!texts[i]->bad) bu_plain(texts[i], start, start + strlen(start));
    }
    return !u->core.bad && !u->host.bad;
}

static bool bu_need(const char **at, const char *text) {
    for (BuToken want = bu_token(&text); want.size != 0; want = bu_token(&text)) {
        BuToken got = bu_token(at);
        if (got.size != want.size || memcmp(got.at, want.at, got.size) != 0) return false;
    }
    return true;
}

/* An operand or operator that decides whether a subscript is in range. */
static bool bu_pick(const char **at, const char *right, const char *wrong, bool *is_wrong) {
    const char *look = *at;
    if (bu_need(&look, right)) {
        *at = look;
        return true;
    }
    *is_wrong = true;
    return bu_need(at, wrong);
}

typedef struct BuProgram {
    bool longer;      /* shorter() returns the longer length. */
    bool past_bits;   /* The bit after the last passes a guard. */
    bool past_end;    /* A loop takes one step too many. */
    bool other_index; /* A bit is not looked for in word bit / 64. */
    bool other_bit;   /* Its mask is not that of bit % 64. */
    bool unequal;     /* equals() scans slices of different lengths. */
    bool wrong_len;   /* A slice does not have the length of its allocation. */
} BuProgram;

#define BU_SLICES "typedef struct sc_slice_uint64_t { uint64_t * ptr ; size_t len ; } sc_slice_uint64_t ;" \
                  "typedef struct sc_slice_c_uint64_t { const uint64_t * ptr ; size_t len ; } sc_slice_c_uint64_t ;"
#define BU_CLEAR_ALL "void sc_bitset_core_clear_all ( sc_slice_uint64_t words )"
#define BU_SET "void sc_bitset_core_set ( sc_slice_uint64_t words , uint32_t num_bits , uint32_t bit )"
#define BU_CLEAR "void sc_bitset_core_clear ( sc_slice_uint64_t words , uint32_t num_bits , uint32_t bit )"
#define BU_TEST "bool sc_bitset_core_test ( sc_slice_c_uint64_t words , uint32_t num_bits , uint32_t bit )"
#define BU_COPY "void sc_bitset_core_copy ( sc_slice_uint64_t dst , sc_slice_c_uint64_t src )"
#define BU_UNION "bool sc_bitset_core_union_with ( sc_slice_uint64_t dst , sc_slice_c_uint64_t src )"
#define BU_INTERSECT "bool sc_bitset_core_intersect_with ( sc_slice_uint64_t dst , sc_slice_c_uint64_t src )"
#define BU_DIFF "bool sc_bitset_core_diff_with ( sc_slice_uint64_t dst , sc_slice_c_uint64_t src )"
#define BU_EQUALS "bool sc_bitset_core_equals ( sc_slice_c_uint64_t a , sc_slice_c_uint64_t b )"
#define BU_INTERSECTS "bool sc_bitset_core_intersects ( sc_slice_c_uint64_t a , sc_slice_c_uint64_t b )"
#define BU_COUNT "uint32_t sc_bitset_core_count ( sc_slice_c_uint64_t words )"

static bool bu_loop(const char **at, const char *start, const char *bound, BuProgram *p) {
    return bu_need(at, "for ( size_t i =") && bu_need(at, start) && bu_need(at, "; ( i") &&
           bu_pick(at, "<", "<=", &p->past_end) && bu_need(at, bound) && bu_need(at, ") ; ++ i )");
}

/* From the guard on the bit to its word. */
static bool bu_word_at(const char **at, const char *signature, const char *otherwise, const char *before, BuProgram *p) {
    return bu_need(at, signature) && bu_need(at, "{ if ( ( bit") && bu_pick(at, ">=", ">", &p->past_bits) &&
           bu_need(at, "num_bits ) ) return") && bu_need(at, otherwise) && bu_need(at, ";") && bu_need(at, before) &&
           bu_need(at, "words [ ( bit >>") && bu_pick(at, "6", "5", &p->other_index) && bu_need(at, ") ]");
}

static bool bu_update(const char **at, const char *signature, const char *updated, BuProgram *p) {
    return bu_need(at, signature) && bu_need(at, "{ size_t n = shorter ( dst . len , src . len ) ; bool changed = false ;") &&
           bu_loop(at, "0", "n", p) && bu_need(at, "{ uint64_t old = dst [ i ] ; uint64_t updated =") && bu_need(at, updated) &&
           bu_need(at, "; if ( ( updated != old ) ) { dst . ptr [ i ] = updated ; changed = true ; } }");
}

/* All of both units, to the last token. */
static bool bu_decode(const BuUnits *u, BuProgram *p) {
    *p = (BuProgram){};
    if (u->core.bad || u->host.bad) return false;
    const char *c = u->core.text;
    if (!bu_need(&c, BU_SLICES "static uint64_t mask_of ( uint32_t bit ) { return ( ( ( uint64_t ) ( 1 ) ) << ( bit &") ||
        !bu_pick(&c, "63", "31", &p->other_bit) ||
        !bu_need(&c, ") ) ; } static size_t shorter ( size_t a , size_t b ) { return ( ( ( a") ||
        !bu_pick(&c, "<", ">", &p->longer) || !bu_need(&c, "b ) ) ? ( a ) : ( b ) ) ; }") ||
        !bu_need(&c, BU_CLEAR_ALL "{") || !bu_loop(&c, "0", "words . len", p) || !bu_need(&c, "words . ptr [ i ] = 0 ; }") ||
        !bu_word_at(&c, BU_SET, "", "", p) || !bu_need(&c, "| = ( uint64_t ) ( mask_of ( bit ) ) ; }") ||
        !bu_word_at(&c, BU_CLEAR, "", "", p) || !bu_need(&c, "& = ( uint64_t ) ( ( ~ mask_of ( bit ) ) ) ; }") ||
        !bu_word_at(&c, BU_TEST, "false", "return ( (", p) || !bu_need(&c, "& mask_of ( bit ) ) != 0 ) ; }") ||
        !bu_need(&c, BU_COPY "{ size_t n = shorter ( dst . len , src . len ) ;") || !bu_loop(&c, "0", "n", p) ||
        !bu_need(&c, "dst [ i ] = src [ i ] ; }") ||
        !bu_update(&c, BU_UNION, "( old | src [ i ] )", p) || !bu_need(&c, "return changed ; }") ||
        !bu_update(&c, BU_INTERSECT, "( old & src [ i ] )", p) || !bu_loop(&c, "n", "dst . len", p) ||
        !bu_need(&c, "{ if ( ( dst . ptr [ i ] != 0 ) ) { dst . ptr [ i ] = 0 ; changed = true ; } } return changed ; }") ||
        !bu_update(&c, BU_DIFF, "( old & ( ~ src [ i ] ) )", p) || !bu_need(&c, "return changed ; }") ||
        !bu_need(&c, BU_EQUALS "{ if ( ( a . len") || !bu_pick(&c, "!=", "==", &p->unequal) ||
        !bu_need(&c, "b . len ) ) return false ;") || !bu_loop(&c, "0", "a . len", p) ||
        !bu_need(&c, "{ if ( ( a . ptr [ i ] != b . ptr [ i ] ) ) return false ; } return true ; }") ||
        !bu_need(&c, BU_INTERSECTS "{ size_t n = shorter ( a . len , b . len ) ;") || !bu_loop(&c, "0", "n", p) ||
        !bu_need(&c, "{ if ( ( ( a [ i ] & b [ i ] ) != 0 ) ) return true ; } return false ; }") ||
        !bu_need(&c, BU_COUNT "{ uint32_t total = 0 ;") || !bu_loop(&c, "0", "words . len", p) ||
        !bu_need(&c, "total + = ( uint32_t ) ( ( ( uint32_t ) ( sc_popcount64 ( words . ptr [ i ] ) ) ) ) ; return total ; }") ||
        bu_token(&c).size != 0) return false;

    const char *set = strstr(u->host_raw, "typedef struct ScBitSet {"), *h = u->host.text;
    return set != nullptr && bu_need(&set, "typedef struct ScBitSet { uint64_t * words ; uint32_t num_bits ; uint32_t num_words ; } ScBitSet ;") &&
        bu_need(&h, BU_SLICES BU_CLEAR_ALL ";" BU_SET ";" BU_CLEAR ";" BU_TEST ";" BU_COPY ";" BU_UNION ";" BU_INTERSECT ";" BU_DIFF ";"
                    BU_EQUALS ";" BU_INTERSECTS ";" BU_COUNT ";"
                    "static uint32_t sc_words_for_bits ( uint32_t num_bits ) { return ( uint32_t ) ( ( ( uint64_t ) num_bits + 63U ) / 64U ) ; }"
                    "static sc_slice_uint64_t words_of ( ScBitSet * bs ) { return ( sc_slice_uint64_t ) { . ptr = bs -> words , . len = bs ->") &&
        bu_pick(&h, "num_words", "num_bits", &p->wrong_len) &&
        bu_need(&h, "} ; } static sc_slice_c_uint64_t const_words_of ( const ScBitSet * bs ) { return ( sc_slice_c_uint64_t ) { . ptr = bs -> words , . len = bs ->") &&
        bu_pick(&h, "num_words", "num_bits", &p->wrong_len) &&
        bu_need(&h, "} ; } ScBitSet sc_bitset_new ( ScArena * arena , uint32_t num_bits ) { uint32_t nw = sc_words_for_bits ( num_bits ) ;"
                    "uint64_t * words = nw > 0 ? ( ( uint64_t * ) sc_arena_calloc_aligned ( ( arena ) , ( nw ) , sizeof ( uint64_t ) , alignof ( uint64_t ) ) ) : nullptr ;"
                    "return ( ScBitSet ) { . words = words , . num_bits = num_bits , . num_words = nw , } ; }"
                    "ScBitSet sc_bitset_clone ( ScArena * arena , const ScBitSet * src ) { ScBitSet dst = sc_bitset_new ( arena , src -> num_bits ) ;"
                    "sc_bitset_core_copy ( words_of ( & dst ) , const_words_of ( src ) ) ; return dst ; }"
                    "void sc_bitset_clear_all ( ScBitSet * bs ) { sc_bitset_core_clear_all ( words_of ( bs ) ) ; }"
                    "void sc_bitset_set ( ScBitSet * bs , uint32_t bit ) { sc_bitset_core_set ( words_of ( bs ) , bs -> num_bits , bit ) ; }"
                    "void sc_bitset_clear ( ScBitSet * bs , uint32_t bit ) { sc_bitset_core_clear ( words_of ( bs ) , bs -> num_bits , bit ) ; }"
                    "bool sc_bitset_test ( const ScBitSet * bs , uint32_t bit ) { return sc_bitset_core_test ( const_words_of ( bs ) , bs -> num_bits , bit ) ; }"
                    "bool sc_bitset_union_with ( ScBitSet * dst , const ScBitSet * src ) { return sc_bitset_core_union_with ( words_of ( dst ) , const_words_of ( src ) ) ; }"
                    "bool sc_bitset_intersect_with ( ScBitSet * dst , const ScBitSet * src ) { return sc_bitset_core_intersect_with ( words_of ( dst ) , const_words_of ( src ) ) ; }"
                    "bool sc_bitset_diff_with ( ScBitSet * dst , const ScBitSet * src ) { return sc_bitset_core_diff_with ( words_of ( dst ) , const_words_of ( src ) ) ; }"
                    "bool sc_bitset_equals ( const ScBitSet * a , const ScBitSet * b ) { if ( a -> num_bits != b -> num_bits ) return false ;"
                    "return sc_bitset_core_equals ( const_words_of ( a ) , const_words_of ( b ) ) ; }"
                    "bool sc_bitset_intersects ( const ScBitSet * a , const ScBitSet * b ) { return sc_bitset_core_intersects ( const_words_of ( a ) , const_words_of ( b ) ) ; }"
                    "uint32_t sc_bitset_count ( const ScBitSet * bs ) { return sc_bitset_core_count ( const_words_of ( bs ) ) ; }") &&
        bu_token(&h).size == 0;
}

/* Every subscript is in range, so no check in bitset.sc can fail for a set whose words
 * are the ones that sc_bitset_new() allocated for its num_bits. */
static bool bu_in_range(BuProgram p) {
    /* A bit in the set has a word. Taking 64 from both bit and num_bits takes 1 from
     * both the word and the length and does not change the guard. So the first word,
     * with a width of up to two words more, stands for all. The shifts are by less
     * than the width of their operands. */
    const uint32_t shift = p.other_index ? 5 : 6, mask = p.other_bit ? 31 : 63;
    if (shift >= 32 || mask >= 64) return false;
    for (uint32_t num_bits = 0; num_bits <= 192; ++num_bits) {
        const uint32_t allocated = (num_bits + 63) / 64, len = p.wrong_len ? num_bits : allocated;
        if (len != allocated || (num_bits + 64 + 63) / 64 != allocated + 1) return false;
        for (uint32_t bit = 0; bit < 64; ++bit) {
            if (bit >> shift != bit / 64 || (bit & mask) != bit % 64 || (bit + 64) >> shift != bit / 64 + 1) return false;
            const bool guarded = p.past_bits ? bit > num_bits : bit >= num_bits;
            if (!guarded && bit >> shift >= len) return false;
        }
    }
    /* The loops compare i with the lengths a and b only, so lengths up to 3 have every
     * order of the three. */
    for (size_t a = 0; a <= 3; ++a) for (size_t b = 0; b <= 3; ++b) {
        const size_t n = (p.longer ? a > b : a < b) ? a : b;
        for (size_t i = 0; p.past_end ? i <= n : i < n; ++i) if (i >= a || i >= b) return false; /* Two sets. */
        for (size_t i = n; p.past_end ? i <= a : i < a; ++i) if (i >= a) return false; /* The rest of dst. */
        for (size_t i = 0; p.past_end ? i <= a : i < a; ++i) if (i >= a) return false; /* One set. */
        if (p.unequal ? a == b : a != b) continue;
        for (size_t i = 0; p.past_end ? i <= a : i < a; ++i) if (i >= a || i >= b) return false; /* equals(). */
    }
    return true;
}

static bool bu_admit(BuUnits *u) {
    BuProgram p;
    return bu_refresh(u) && bu_decode(u, &p) && bu_in_range(p);
}

static bool bu_read(const char *path, char raw[BU_RAW]) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) return false;
    const size_t size = fread(raw, 1, BU_RAW - 1, file);
    const bool whole = feof(file) && !ferror(file);
    raw[size] = '\0';
    return fclose(file) == 0 && whole && strlen(raw) == size;
}

static bool bu_load(BuUnits *u, const char *core, const char *host) {
    return bu_read(core, u->core_raw) && bu_read(host, u->host_raw) && bu_admit(u);
}

/* Writes `with` over `at`, which has the same length, and returns whether the units are
 * then refused. A legible change must be decoded, and refused for what it does. */
static bool bu_refused(BuUnits *u, char *at, const char *with, bool legible) {
    char old[16];
    const size_t size = strlen(with);
    if (size > sizeof old || memcmp(at, with, size) == 0) return false;
    memcpy(old, at, size);
    memcpy(at, with, size);
    BuProgram p;
    const bool decoded = bu_refresh(u) && bu_decode(u, &p);
    const bool refused = legible ? decoded && !bu_in_range(p) : !decoded;
    memcpy(at, old, size);
    return refused;
}

/* The same for every occurrence of `text` from `from` on. Returns how many there were,
 * or 0 if one was accepted. */
static unsigned bu_each(BuUnits *u, char *from, const char *text, size_t offset, const char *with, bool legible) {
    unsigned count = 0;
    for (char *at = strstr(from, text); at != nullptr; at = strstr(at + 1, text), ++count)
        if (!bu_refused(u, at + offset, with, legible)) return 0;
    return count;
}

/* Every check, guard, loop bound and slice length is needed, and Stage 0's bitset.i is
 * not a substitute for either unit. The number of changes refused, or 0. */
static unsigned bu_controls(BuUnits *u, const char *fallback) {
    char *mask = strstr(u->core_raw, "static uint64_t mask_of("), *shorter = strstr(u->core_raw, "static size_t shorter(");
    char *equals = strstr(u->core_raw, "bool sc_bitset_core_equals(");
    if (mask == nullptr || shorter == nullptr || equals == nullptr) return 0;
    unsigned total = 0;
    const struct { char *from; const char *text; size_t offset; const char *with; bool legible; unsigned count; } CHANGES[] = {
        { mask, "if (_sc_i >= _sc_s.len) __builtin_trap()", 10, "> ", false, 13 },          /* Bounds checks. */
        { mask, "if (_sc_i >= _sc_s.len) __builtin_trap()", 10, "==", false, 13 },
        { mask, "if (_sc_i >= _sc_s.len) __builtin_trap()", 24, "__builtin_trax", false, 13 },
        { mask, "(_sc_b) >= (sizeof(+(_sc_a)) * 8)", 8, "> ", false, 4 },                   /* Shift checks. */
        { mask, "_sc_cmp_x >= _sc_cmp_y", 10, "> ", true, 3 },                              /* Guards on the bit. */
        { mask, "_sc_cmp_x < _sc_cmp_y; })) != 0; ", 10, "<=", true, 9 },                   /* Loops. */
        { mask, "(bit & 63)", 7, "31", true, 1 },
        { mask, "auto _sc_b = (6)", 14, "5", true, 3 },
        { u->host_raw, ".len = bs->num_words }", 11, "num_bits ", true, 2 },                /* Slice lengths. */
        { u->host_raw, ".len = bs->num_words }", 11, "num_word1", false, 2 },
    };
    for (size_t i = 0; i < sizeof CHANGES / sizeof *CHANGES; ++i) {
        const unsigned count = bu_each(u, CHANGES[i].from, CHANGES[i].text, CHANGES[i].offset, CHANGES[i].with, CHANGES[i].legible);
        if (count != CHANGES[i].count) {
            fprintf(stderr, "REJECT bitset control %s with \"%s\": %u of %u refused\n", CHANGES[i].text, CHANGES[i].with, count, CHANGES[i].count);
            return 0;
        }
        total += count;
    }
    char *less = strstr(shorter, "_sc_cmp_x < "), *differ = strstr(equals, "_sc_cmp_x != ");
    if (less == nullptr || differ == nullptr || !bu_refused(u, less + 10, ">", true) || !bu_refused(u, differ + 10, "==", true)) return 0;
    if (!bu_admit(u)) return 0;

    static BuUnits other;
    memcpy(other.core_raw, u->core_raw, BU_RAW);
    if (!bu_read(fallback, other.host_raw) || strstr(other.host_raw, "bool sc_bitset_union_with(") == nullptr || bu_admit(&other)) return 0;
    memcpy(other.core_raw, other.host_raw, BU_RAW);
    if (bu_admit(&other)) return 0;
    memcpy(other.host_raw, u->host_raw, BU_RAW);
    if (bu_admit(&other)) return 0;
    return total + 5;
}

#endif

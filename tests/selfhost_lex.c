/* See selfhost_lex.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_lex.h"
#include "front/lex.h"
#include "front/splice.h"
#include "lex_sc.h"
#include "test_process.h"

#include <dirent.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* The errors of the last text. The engine gets them too. */
typedef struct Error {
    enum LxStatus status;
    ScSpan span;
} Error;
static Error errors[1024];
static size_t error_count;

static const struct { const char *code, *message; } ERRORS[] = {
    [LX_OPEN_COMMENT] = { "SC0101", "unterminated block comment" },
    [LX_OPEN_CHAR] = { "SC0102", "unterminated character literal" },
    [LX_OPEN_STRING] = { "SC0103", "unterminated string literal" },
    [LX_BAD_BYTE] = { "SC0104", "unexpected character in source" },
    [LX_BAD_OCTAL] = { "SC0105", "invalid digit in octal literal" },
    [LX_BIG_INT] = { "SC0105", "integer literal exceeds 64 bits" },
};

static void record_error(ScDiagEngine *diag, const char *code, ScSpan span, const char *message) {
    enum LxStatus status = LX_OPEN_COMMENT;
    while (strcmp(ERRORS[status].code, code) != 0 || strcmp(ERRORS[status].message, message) != 0) {
        ++status;
        REQUIRE(status <= LX_BIG_INT);
    }
    REQUIRE(error_count < sizeof errors / sizeof *errors);
    errors[error_count++] = (Error){ status, span };
    sc_diag_error(diag, code, span, message);
}

#define sc_tokvec_init stage0_tokvec_init
#define sc_tokvec_destroy stage0_tokvec_destroy
#define sc_tokvec_push stage0_tokvec_push
#define sc_tok_kind_name stage0_tok_kind_name
#define sc_lex_is_pp_number stage0_lex_is_pp_number
#define sc_lex_file stage0_lex_file
#define sc_diag_error record_error
#include "front/lex.c"
#undef sc_tokvec_init
#undef sc_tokvec_destroy
#undef sc_tokvec_push
#undef sc_tok_kind_name
#undef sc_lex_is_pp_number
#undef sc_lex_file
#undef sc_diag_error

/* ==== One text ==== */

/* One of the two lexers, with the names and messages it has made so far. */
typedef struct Side {
    bool (*lex)(ScSourceManager *srcmgr, ScInterner *intern, ScDiagEngine *diag, ScFileId file, ScTokenVec *out);
    ScArena arena;
    ScInterner names;
    Blob messages;
    FILE *out;
    ScTokenVec tokens;
    uint32_t error_count, warning_count;
    bool ok;
} Side;

static Side stage0 = { .lex = stage0_lex_file }, shipped = { .lex = sc_lex_file };

static void open_side(Side *s) {
    sc_arena_init(&s->arena, 1 << 20);
    sc_intern_init(&s->names, &s->arena, 1024);
    s->out = open_memstream(&s->messages.data, &s->messages.size);
    REQUIRE(s->out != nullptr);
}

static void run_side(Side *s, const char *text, size_t len) {
    ScSourceManager sources;
    ScDiagEngine diag;
    sc_srcmgr_init(&sources);
    rewind(s->out);
    sc_diag_init(&diag, &sources, s->out);
    ScFileId file = sc_srcmgr_add_buffer(&sources, "text", text, len);
    s->tokens = (ScTokenVec){};
    s->ok = s->lex(&sources, &s->names, &diag, file, &s->tokens);
    s->error_count = diag.error_count;
    s->warning_count = diag.warning_count;
    REQUIRE(fflush(s->out) == 0);
    sc_srcmgr_destroy(&sources);
}

/* Every field of a token. The bits of int_val are also those of float_val. */
static constexpr size_t FIELDS = 16;
typedef struct Fields {
    uint64_t values[FIELDS];
} Fields;

static Fields fields(const ScToken *t) {
    return (Fields){ { t->kind, t->span.file_id, t->span.offset, t->span.len, t->span.macro_origin, t->sym, t->int_val,
                       t->spelling_offset_hi, t->spelling_len_hi, t->float_is_f32, t->int_is_unsigned, t->int_long_count,
                       t->int_is_decimal, t->str_inexact, t->at_bol, t->has_leading_space } };
}

/* The first field that differs, or FIELDS. */
static size_t different_field(const ScToken *a, const ScToken *b) {
    const Fields x = fields(a), y = fields(b);
    size_t i = 0;
    while (i < FIELDS && x.values[i] == y.values[i]) ++i;
    return i;
}

static bool compare_sides(void) {
    if (stage0.ok != shipped.ok || stage0.tokens.len != shipped.tokens.len) {
        fprintf(stderr, "stage 0: %d, %zu tokens; shipped: %d, %zu tokens\n", stage0.ok, stage0.tokens.len, shipped.ok, shipped.tokens.len);
        return false;
    }
    for (size_t i = 0; i < stage0.tokens.len; ++i) {
        const ScToken *a = &stage0.tokens.data[i], *b = &shipped.tokens.data[i];
        const size_t field = different_field(a, b);
        if (field != FIELDS) {
            fprintf(stderr, "token %zu at byte %" PRIu32 ": field %zu is %" PRIu64 " in stage 0 and %" PRIu64 " as shipped\n", i,
                    a->span.offset, field, fields(a).values[field], fields(b).values[field]);
            return false;
        }
        /* The same number is the same name. */
        if (a->sym != SC_SYM_NONE &&
            (sc_intern_len(&stage0.names, a->sym) != sc_intern_len(&shipped.names, b->sym) ||
             memcmp(sc_intern_str(&stage0.names, a->sym), sc_intern_str(&shipped.names, b->sym), sc_intern_len(&stage0.names, a->sym)) != 0)) {
            fprintf(stderr, "token %zu at byte %" PRIu32 " has another name\n", i, a->span.offset);
            return false;
        }
    }
    const size_t length = (size_t)ftell(stage0.out);
    if (stage0.error_count != shipped.error_count || stage0.warning_count != shipped.warning_count || length != (size_t)ftell(shipped.out) ||
        memcmp(stage0.messages.data, shipped.messages.data, length) != 0) {
        fprintf(stderr, "other messages: stage 0 has %" PRIu32 " and shipped %" PRIu32 "\n", stage0.error_count, shipped.error_count);
        return false;
    }
    return stage0.names.count == shipped.names.count;
}

/* A message shows only one line of its span, so the module's own spans are compared too. */
static bool same_errors(const char *text, size_t len) {
    ScJoined joined = sc_joined_open(text, len);
    bool same = true;
    struct LxCursor cursor = { .at_bol = true };
    struct LxToken t;
    size_t n = 0;
    do {
        const enum LxStatus status = sc_lex_core_next((sc_slice_c_uint8_t){ (const uint8_t *)joined.text, joined.len }, &cursor, &t);
        if (status == LX_LINE_COMMENT) {
            t.kind = LX_COMMA; /* Not the end. */
            continue;
        }
        if (status == LX_OK) continue;
        const ScPlace fault = sc_joined_place(&joined, t.fault.at, t.fault.len);
        same = n < error_count && errors[n].status == status && errors[n].span.offset == fault.at && errors[n].span.len == fault.len;
        if (!same) fprintf(stderr, "error %zu is another one\n", n);
        ++n;
    } while (same && t.kind != LX_EOF && t.kind != LX_ERROR);
    sc_joined_close(&joined);
    return same && n == error_count;
}

/* Leaves the tokens for the caller to free. */
static bool lex_both(const char *text, size_t len, LexCounts *counts) {
    if (stage0.out == nullptr) {
        open_side(&stage0);
        open_side(&shipped);
    }
    error_count = 0;
    run_side(&stage0, text, len);
    run_side(&shipped, text, len);
    counts->tokens += stage0.tokens.len;
    counts->errors += error_count;
    const bool same = compare_sides() && same_errors(text, len) && stage0_lex_is_pp_number(text, len) == sc_lex_is_pp_number(text, len);
    if (!same) {
        fprintf(stderr, "the lexers differ on %zu bytes:\n", len);
        fwrite(text, 1, len < 400 ? len : 400, stderr);
        fputc('\n', stderr);
    }
    return same;
}

static void free_tokens(void) {
    stage0_tokvec_destroy(&stage0.tokens);
    sc_tokvec_destroy(&shipped.tokens);
}

bool selfhost_lex_same(const char *text, size_t len, LexCounts *counts) {
    const bool same = lex_both(text, len, counts);
    free_tokens();
    return same;
}

/* ==== Texts ==== */

#define TEXT(literal) { literal, sizeof literal - 1 }
#define DIGITS_64 "1234567890123456789012345678901234567890123456789012345678901234"
#define ZEROS_64 "0000000000000000000000000000000000000000000000000000000000000000"

typedef struct Text {
    const char *data;
    size_t len;
} Text;

static const Text CASES[] = {
    TEXT(""), TEXT(" "), TEXT("\n"), TEXT(" \t\r\n\f\v x"), TEXT("\n\nx y\n z\n"), TEXT("x"),
    /* Separators and prefixes. */
    TEXT("0"), TEXT("1"), TEXT("1'0"), TEXT("1''0"), TEXT("1'"), TEXT("1'u"), TEXT("1'x"), TEXT("1''"), TEXT("0'1"), TEXT("0''"),
    TEXT("0x"), TEXT("0X"), TEXT("0b"), TEXT("0B"), TEXT("0x'1"), TEXT("0b'1"), TEXT("0x1'"), TEXT("0xg"), TEXT("0xu"), TEXT("0bl"),
    TEXT("0b102"), TEXT("0b1012"), TEXT("0b2"), TEXT("0xaBcDeF"), TEXT("0XffULL"), TEXT("0xffg"), TEXT("0x1.8p3"), TEXT("0x1p-3"),
    TEXT("0x1e+3"), TEXT("0xe+1"), TEXT("0b1.1"), TEXT("0b1e5"), TEXT("0b1f"), TEXT("0o17"), TEXT("0x1'f'2"), TEXT("0x."), TEXT("0x..1"),
    /* Octal or float. */
    TEXT("07"), TEXT("08"), TEXT("09"), TEXT("0129"), TEXT("0'9"), TEXT("09.5"), TEXT("09e1"), TEXT("09."), TEXT("09.5.5"), TEXT("09u"),
    TEXT("09uu"), TEXT("09'"), TEXT("08'8.0"), TEXT("0.0"), TEXT("00.0f"), TEXT("0e0"), TEXT("0a"), TEXT("09a"),
    /* Suffixes. */
    TEXT("1u"), TEXT("1U"), TEXT("1l"), TEXT("1L"), TEXT("1ll"), TEXT("1LL"), TEXT("1lL"), TEXT("1Ll"), TEXT("1ul"), TEXT("1lu"),
    TEXT("1uLL"), TEXT("1ulL"), TEXT("1LLu"), TEXT("1lul"), TEXT("1ulu"), TEXT("1uu"), TEXT("1lll"), TEXT("1llul"), TEXT("1f"), TEXT("1z"),
    TEXT("1wb"), TEXT("1ux"), TEXT("1u.5"), TEXT("1l'1"), TEXT("1u+1"), TEXT("1.5f"), TEXT("1.5F"), TEXT("1.5l"), TEXT("1.5L"), TEXT("1.5f3"),
    TEXT("1.5fu"), TEXT("1.5ff"), TEXT("1.5u"), TEXT("1.5lf"), TEXT("1.5f'1"), TEXT("1.5df"), TEXT("1e5f"), TEXT("1.f"), TEXT("1.l"),
    /* Floats. */
    TEXT("1."), TEXT("1.5"), TEXT("1.e5"), TEXT("1.5e3"), TEXT("1.5E+3"), TEXT("1.5e-3"), TEXT("1'0.0'1e1'0"), TEXT("1e400"), TEXT("1e-400"),
    TEXT("1e400f"), TEXT("1e39f"), TEXT("16777217.0f"), TEXT("0.1"), TEXT("0.1f"), TEXT("2.2250738585072011e-308"), TEXT("4.9e-324"),
    TEXT("1e"), TEXT("1E"), TEXT("1e+"), TEXT("1e-"), TEXT("1.0e-"), TEXT("1ef"), TEXT("1e+f"), TEXT("1e++1"), TEXT("1e'5"), TEXT("1e5'"),
    TEXT("1e1''0"), TEXT("1.5'"), TEXT("1.'5"), TEXT("1.5''5"), TEXT("1'.5"), TEXT("1''0.5"), TEXT("1'e5"), TEXT("1.5.5"), TEXT("1.5e3e4"),
    TEXT("1.5e3+4"), TEXT("1.e"), TEXT("1.x"), TEXT("1._"), TEXT(".5"), TEXT(".5e3"), TEXT(".e"), TEXT("1.5p3"), TEXT("1p+3"), TEXT("1P-3"), TEXT("0xAP+1"), TEXT("1.5\\\n5"),
    /* Long floats, around the 128 bytes that a short one is converted in. */
    TEXT(DIGITS_64 DIGITS_64 ".5"), TEXT(DIGITS_64 DIGITS_64 DIGITS_64 "e-150"), TEXT("0." ZEROS_64 ZEROS_64 "1e129"),
    TEXT("1." ZEROS_64 ZEROS_64 "1e5f"), TEXT(ZEROS_64 "'" ZEROS_64 "'1.5e2L"), TEXT("9007199254740993." ZEROS_64 ZEROS_64 "1"),
    TEXT("1." DIGITS_64 DIGITS_64 "e"), TEXT("1'" DIGITS_64 "'" DIGITS_64 "'.5"),
    /* Integers past 64 bits. */
    TEXT("18446744073709551615"), TEXT("18446744073709551616"), TEXT("18446744073709551616u"), TEXT("18446744073709551620"),
    TEXT("184467440737095516150"), TEXT("0xffffffffffffffff"), TEXT("0x10000000000000000"), TEXT("0x1ffffffffffffffffz"),
    TEXT("01777777777777777777777"), TEXT("02000000000000000000000"), TEXT("099999999999999999999999"), TEXT("0888888888888888888888888888"),
    TEXT("0b1111111111111111111111111111111111111111111111111111111111111111"),
    TEXT("0b10000000000000000000000000000000000000000000000000000000000000000"), TEXT(DIGITS_64), TEXT(DIGITS_64 ".0"), TEXT(DIGITS_64 "'"),
    /* Ranges. */
    TEXT("1..2"), TEXT("1...2"), TEXT("1...."), TEXT("1.."), TEXT("1.5..2"), TEXT("1.5...2"), TEXT("1u..2"), TEXT("1e5..2"), TEXT("1e..2"),
    TEXT("1a..2"), TEXT("1'..2"), TEXT("0x1..0x2"), TEXT("09..1"), TEXT("a[1..n]"), TEXT("a[..2]"), TEXT("1. .2"), TEXT("....."), TEXT(". .."),
    /* Whether all of a text is one number, too. */
    TEXT(".1..2"), TEXT("1..2e+3"), TEXT("1e+3"), TEXT("1p-3"), TEXT("1f+3"), TEXT("1'a"), TEXT("1'+"), TEXT(".'1"), TEXT("."), TEXT("1 "),
    /* What ends a source, after some tokens. */
    TEXT("/*"), TEXT("/**"), TEXT("/*/"), TEXT("x y /* z\n* /"), TEXT("a\n  /*\n*"), TEXT("'"), TEXT("''"), TEXT("'''"), TEXT("'ab'"), TEXT("'1"),
    TEXT("'12'"), TEXT("'\\"), TEXT("'\\n"), TEXT("x '\n"), TEXT("'\n'"), TEXT("\""), TEXT("x \"abc"), TEXT("\"abc\n\""), TEXT("\"abc\\"),
    TEXT("\"abc\\\""), TEXT("\"abc\\\ndef"), TEXT("@"), TEXT("x + 1.5 @ y"), TEXT("`"), TEXT("$"), TEXT("a\\b"), TEXT("\\"), TEXT("x\\"),
    TEXT("\\\r\n"), TEXT("\x01"), TEXT("\x7f"), TEXT("\x80"), TEXT("\xc3\xa9"), TEXT("\xff"), TEXT("09 08 18446744073709551616 @"),
    /* Lifetimes and characters. */
    TEXT("'a"), TEXT("'a'"), TEXT("'a 'b"), TEXT("'static"), TEXT("'_"), TEXT("'_'"), TEXT("'a1_b"), TEXT("'ab"), TEXT("'a\n'"), TEXT("'a,'b'"),
    TEXT("'0'"), TEXT("' '"), TEXT("'\"'"), TEXT("'\xff'"), TEXT("'\\''"), TEXT("'\\\\'"), TEXT("'\\0'"), TEXT("'\\n'"), TEXT("'\\q'"),
    TEXT("'\\x'"), TEXT("'\\x41'"), TEXT("'\\xff'"), TEXT("'\\x123'"), TEXT("'\\xffffffffffffffff'"), TEXT("'\\x123456789abcdef01'"),
    TEXT("'\\xg'"), TEXT("'\\101'"), TEXT("'\\\n'"), TEXT("'\\\xff'"), TEXT("u8'a'"), TEXT("L'a'"),
    /* Strings, and whether C reads their escapes in the same way. */
    TEXT("\"\""), TEXT("\"a\" \"b\""), TEXT("\"a'b\""), TEXT("\"\\n\\r\\t\\0\\\\\\'\\\"\\a\\b\\f\\v\""), TEXT("\"\\?\""), TEXT("\"\\e\""),
    TEXT("\"\\q\""), TEXT("\"\\1\""), TEXT("\"\\01\""), TEXT("\"\\08\""), TEXT("\"\\0\\0\""), TEXT("\"\\x\""), TEXT("\"\\xg\""), TEXT("\"\\x4\""),
    TEXT("\"\\x41\""), TEXT("\"\\x041\""), TEXT("\"\\x0000000041\""), TEXT("\"\\x100\""), TEXT("\"\\x0100\""), TEXT("\"\\x00000\""),
    TEXT("\"\\xffffffffffffffffffff41\""), TEXT("\"\\u00e9\""), TEXT("\"a\\\nb\""), TEXT("\"\xc3\xa9\xff\""), TEXT("\"/* \" \" // \""),
    TEXT("\"" DIGITS_64 DIGITS_64 "\""), TEXT("\"" DIGITS_64 DIGITS_64 "\\n\""), TEXT("\"\\n" DIGITS_64 DIGITS_64 DIGITS_64 "\""),
    TEXT("\"\\xg" DIGITS_64 DIGITS_64 "\\0" DIGITS_64 "\\0\""),
    /* NUL bytes. */
    TEXT("\0"), TEXT("x\0y"), TEXT("1\0"), TEXT("1e\0"), TEXT("1.\0"), TEXT("1'\0"), TEXT("0x\0"), TEXT("'\0'"), TEXT("'\\\0'"), TEXT("'a\0"),
    TEXT("\"a\0b\""), TEXT("\"\\\0\""), TEXT("\"a\0b\\n\""), TEXT("/*\0*/ x"), TEXT("//\0\nx"), TEXT("+\0"), TEXT("1e\0+1"), TEXT("x\\\0"),
    /* Blanks. */
    TEXT("a\\\nb"), TEXT("a \\\nb"), TEXT("\\\n\\\nx"), TEXT("x\\\n\ny"), TEXT("+\\\n+"), TEXT("1\\\n2"), TEXT("/\\\n/"), TEXT("//x\\\ny"),
    TEXT("x//y"), TEXT("x//y\nz"), TEXT("//"), TEXT("//\n"), TEXT("/**/"), TEXT("x/**/y"), TEXT("/***/x"), TEXT("/* /* */ */"), TEXT("a/*\n\n*/b"),
    TEXT("\n/**/#x"), TEXT("#a\n  # b"), TEXT("/ /"), TEXT("/ *"), TEXT("//*\n*/"),
    /* Operators that share a start. */
    TEXT("()[]{};,?~"), TEXT("[[]]"), TEXT("[[[ ]]]"), TEXT("a[b[0]]"), TEXT("####"), TEXT("::::: :"), TEXT("+++ ++ += +"), TEXT("--->-- -= ->"),
    TEXT("*= ** * /= / %= % %%"), TEXT("&&& &= & ||| |= |"), TEXT("^= ^^ !== ! ===="), TEXT("<<<= << <= < <<=<"), TEXT(">>>= >> >= > >>=>"),
    TEXT("<> =< =! <: %:"),
    /* Digraphs, and what looks like the start of one. */
    TEXT("<: :> <% %> %: %:%:"), TEXT("<:<: :>:>"), TEXT("<:[ [<: ]:> :>]"), TEXT("<:<:<: :>:>:>"), TEXT("<::>"), TEXT("<::"), TEXT("::>"), TEXT(":>>"),
    TEXT("%:%"), TEXT("%:%:%:"), TEXT("%:%="), TEXT("%:#"), TEXT("#%:"), TEXT("%%:"), TEXT("%%>"), TEXT("<<:"), TEXT("<<%"), TEXT("%=>"), TEXT("<\\\n:"), TEXT("\"<:\""),
    TEXT("%:define A\n %: x"), TEXT("a<:b<:0:>:>"), TEXT("a[..:>"), TEXT("<:..1:>"),
    /* Operators around line splices. */
    TEXT("#\\\n#"), TEXT("%\\\n:%\\\n:"), TEXT("<\\\n<\\\n="), TEXT(".\\\n\\\n.\\\n."), TEXT(":\\\n>\\\n:\\\n>"), TEXT("[\\\n["), TEXT("]\\\n:>"), TEXT("+\\\n"),
    TEXT("+\\\n +"), TEXT("+\\\n\n+"), TEXT("+\\\r\n+"), TEXT("+\\+"), TEXT("+\\\n\\"), TEXT("/\\\n="), TEXT("1.\\\n.2"),
    /* Names. */
    TEXT("_ __ a1 A_b autos aut _Boo _Bools If IF whil"), TEXT("_Alignof _Alignas _Thread_local _Bool _Static_assert _Generics"),
};
static constexpr size_t CASE_COUNT = sizeof CASES / sizeof *CASES;

const char *const SELFHOST_LEX_ERRORS[6] = {
    "int32_t x; /* open", "int32_t x = 'ab';", "const char *s = \"open\n;", "int32_t x = 1 @ 2;", "int32_t x = 09;",
    "uint64_t x = 18446744073709551616;",
};

/* Each case alone, twice, and with text on both sides. */
static void compare_cases(LexCounts *counts) {
    static const Text AROUND[][2] = {
        { TEXT(""), TEXT("") }, { TEXT("x "), TEXT(" y") }, { TEXT("\n"), TEXT("\n;") }, { TEXT("("), TEXT(")") }, { TEXT("a"), TEXT("b") },
        { TEXT("/**/"), TEXT("//") }, { TEXT("\\\n"), TEXT("\\\n") }, { TEXT("1"), TEXT("1") }, { TEXT("'"), TEXT("'") }, { TEXT("\""), TEXT("\"") },
    };
    for (size_t i = 0; i < CASE_COUNT; ++i) for (size_t k = 0; k < sizeof AROUND / sizeof *AROUND; ++k, ++counts->cases) {
        char text[1024];
        size_t len = 0;
        const Text parts[] = { AROUND[k][0], CASES[i], AROUND[k][1] };
        for (size_t p = 0; p < 3; ++p) {
            REQUIRE(len + parts[p].len <= sizeof text);
            memcpy(text + len, parts[p].data, parts[p].len);
            len += parts[p].len;
        }
        REQUIRE(selfhost_lex_same(text, len, counts));
    }
}

static bool has_splice(Text text) {
    for (size_t i = 0; i + 1 < text.len; ++i) {
        if (text.data[i] == '\\' && (text.data[i + 1] == '\n' || (i + 2 < text.len && text.data[i + 1] == '\r' && text.data[i + 2] == '\n'))) return true;
    }
    return false;
}

/* Where `at` and `len` are after `added` bytes went in at `where`. A part of the text has them inside it, or not at all. */
static void move_span(size_t where, size_t added, uint32_t *at, uint32_t *len) {
    if (where > *at && where < (size_t)*at + *len) *len += (uint32_t)added;
    if (where <= *at) *at += (uint32_t)added;
}

/* A line splice changes where things are and nothing else, at every place of every case. Both lexers join
 * lines with the same code, so that they agree does not show this. */
static void compare_splices(LexCounts *counts) {
    static const Text SPLICES[] = { TEXT("\\\n"), TEXT("\\\r\n"), TEXT("\\\n\\\r\n\\\n") };
    for (size_t i = 0; i < CASE_COUNT; ++i) {
        const Text whole = CASES[i];
        if (has_splice(whole)) continue;
        REQUIRE(selfhost_lex_same(whole.data, whole.len, counts));
        error_count = 0;
        run_side(&stage0, whole.data, whole.len);
        ScTokenVec plain = stage0.tokens;
        const bool plain_ok = stage0.ok;
        const size_t plain_errors = error_count;
        Error expected_errors[64];
        REQUIRE(plain_errors <= sizeof expected_errors / sizeof *expected_errors);
        memcpy(expected_errors, errors, plain_errors * sizeof *errors);

        for (size_t s = 0; s < sizeof SPLICES / sizeof *SPLICES; ++s) for (size_t at = 0; at <= whole.len; ++at, ++counts->splices) {
            char text[1024];
            const size_t added = SPLICES[s].len, len = whole.len + added;
            REQUIRE(len <= sizeof text);
            memcpy(text, whole.data, at);
            memcpy(text + at, SPLICES[s].data, added);
            memcpy(text + at + added, whole.data + at, whole.len - at);
            bool same = lex_both(text, len, counts);
            same &= stage0.ok == plain_ok && stage0.tokens.len == plain.len && error_count == plain_errors;
            for (size_t t = 0; same && t < plain.len; ++t) {
                ScToken expected = plain.data[t];
                if (expected.kind == SC_TOK_RBRACKET2) { /* It has the length of its first bracket. */
                    uint32_t first = expected.span.offset, first_len = (uint32_t)expected.int_val;
                    move_span(at, added, &first, &first_len);
                    expected.int_val = first_len;
                }
                move_span(at, added, &expected.span.offset, &expected.span.len);
                same = different_field(&expected, &stage0.tokens.data[t]) == FIELDS;
            }
            for (size_t e = 0; same && e < plain_errors; ++e) {
                Error expected = expected_errors[e];
                move_span(at, added, &expected.span.offset, &expected.span.len);
                same = errors[e].status == expected.status && errors[e].span.offset == expected.span.offset &&
                       errors[e].span.len == expected.span.len;
            }
            if (!same) fprintf(stderr, "case %zu is another one with splice %zu at byte %zu: %.*s\n", i, s, at, (int)whole.len, whole.data);
            REQUIRE(same);
            free_tokens();
        }
        stage0_tokvec_destroy(&plain);
    }
}

/* A `//` comment that takes in code of the next line has a warning at its `\`. One that takes in nothing, or
 * only another comment, has none. */
static void compare_long_comments(LexCounts *counts) {
    static const struct { Text text; const char *place; } COMMENTS[] = {
        { TEXT("// a \\\nx = 0;\ny"), "text:1:6" }, { TEXT("z; //\\\nx"), "text:1:6" }, { TEXT("\n// a\\\r\nx"), "text:2:5" },
        { TEXT("// a \\\n// b \\\nx"), "text:2:6" }, { TEXT("// a \\\n \\\nx"), "text:1:6" }, { TEXT("// a \\\n/* b */"), "text:1:6" },
        { TEXT("/\\\n/ a \\\nx"), "text:2:5" }, { TEXT("// a \\\nx \\\ny"), "text:1:6" }, { TEXT("// a \\\n/"), "text:1:6" },
        { TEXT("// a \\\nx\n@"), "text:1:6" }, { TEXT("// a \\\nx\n/* b"), "text:1:6" },
        { TEXT("// a \\\n// x"), nullptr }, { TEXT("// a \\\n \t// x"), nullptr }, { TEXT("// a \\\n\nx"), nullptr }, { TEXT("// a \\\n \t\r\nx"), nullptr },
        { TEXT("// a \\\n"), nullptr }, { TEXT("// a \\ \nx"), nullptr }, { TEXT("// a \\"), nullptr }, { TEXT("/\\\n/ a\nx"), nullptr },
        { TEXT("/* a \\\nx */"), nullptr }, { TEXT("\"// a \\\nx\""), nullptr }, { TEXT("x \\\n// a"), nullptr }, { TEXT("// a\nx \\\ny"), nullptr },
    };
    for (size_t i = 0; i < sizeof COMMENTS / sizeof *COMMENTS; ++i, ++counts->comments) {
        const Text text = COMMENTS[i].text;
        REQUIRE(selfhost_lex_same(text.data, text.len, counts));
        char said[1024]; /* The stream may have older text after its end. */
        const int said_len = snprintf(said, sizeof said, "%.*s", (int)ftell(shipped.out), shipped.messages.data);
        REQUIRE(said_len >= 0 && (size_t)said_len < sizeof said);
        const char *const warning = strstr(said, "warning[SC0106]");
        const char *const place = COMMENTS[i].place;
        const bool right = shipped.warning_count == (place != nullptr) && (warning != nullptr) == (place != nullptr) &&
                           (place == nullptr || strstr(warning, place) != nullptr);
        if (!right) fprintf(stderr, "comment %zu, wanted a warning at %s:\n%.*s\n%s", i, place != nullptr ? place : "no place", (int)text.len, text.data, said);
        REQUIRE(right);
    }
}

/* Every string over an alphabet up to a length. */
static void compare_strings(LexCounts *counts) {
    static const struct { Text alphabet; size_t longest; } SETS[] = {
        { TEXT("019.'e+fuxb"), 5 },               /* Numbers. */
        { TEXT("01xXbBeEpPuUlLfF+."), 4 },        /* Their marks and suffixes in both cases. */
        { TEXT("\"'\\x07nq\n"), 5 },              /* Literals. */
        { TEXT("+-<>=&|!.#:[]/*^%\n\\a"), 3 },    /* Operators and comments. */
        { TEXT("<:%>[]#\\\n"), 5 },               /* Digraphs, and line splices in them. */
        { TEXT("\0\x01 \t\r\v\f@$`\x7f\x80\xff_zZ9;~"), 3 }, /* The other classes of bytes. */
    };
    for (size_t s = 0; s < sizeof SETS / sizeof *SETS; ++s) {
        const size_t base = SETS[s].alphabet.len;
        size_t total = 1;
        for (size_t len = 1; len <= SETS[s].longest; ++len) {
            total *= base;
            for (size_t n = 0; n < total; ++n, ++counts->strings) {
                char text[8];
                size_t rest = n;
                for (size_t i = 0; i < len; ++i, rest /= base) text[i] = SETS[s].alphabet.data[rest % base];
                REQUIRE(selfhost_lex_same(text, len, counts));
            }
        }
    }
}

/* ==== Files ==== */

static uint64_t next_random(uint64_t *state) { /* SplitMix64 */
    uint64_t z = *state += 0x9e3779b97f4a7c15;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9;
    z = (z ^ (z >> 27)) * 0x94d049bb133111eb;
    return z ^ (z >> 31);
}

size_t selfhost_lex_mutate(const char *text, size_t len, unsigned long long seed, char *out, size_t size) {
    static const Text PIECES[] = {
        TEXT("'"), TEXT("\""), TEXT("\\"), TEXT("\\\n"), TEXT("\n"), TEXT("."), TEXT(".."), TEXT("e"), TEXT("e+"), TEXT("0x"), TEXT("0b"),
        TEXT("09"), TEXT("1"), TEXT("9999999999999999999"), TEXT("f"), TEXT("uLL"), TEXT("/*"), TEXT("*/"), TEXT("//"), TEXT("\\x"), TEXT("\\0"),
        TEXT("\0"), TEXT("\xff"), TEXT("="), TEXT("<<"), TEXT("_"), TEXT(" "), TEXT("@"),
    };
    static constexpr size_t LONGEST = 24;
    static_assert(LONGEST > sizeof "9999999999999999999");
    uint64_t state = seed;
    REQUIRE(size > 4 * LONGEST);
    size_t used = len < size - 4 * LONGEST ? len : size - 4 * LONGEST;
    memcpy(out, text + (len > used ? next_random(&state) % (len - used) : 0), used);
    for (size_t edits = 1 + next_random(&state) % 4; edits > 0 && used > 0; --edits) {
        const size_t at = next_random(&state) % used;
        const Text piece = PIECES[next_random(&state) % (sizeof PIECES / sizeof *PIECES)];
        switch (next_random(&state) % 4) {
        case 0: /* Insert. */
            memmove(out + at + piece.len, out + at, used - at);
            memcpy(out + at, piece.data, piece.len);
            used += piece.len;
            break;
        case 1: /* Overwrite. */
            for (size_t i = 0; i < piece.len && at + i < used; ++i) out[at + i] = piece.data[i];
            break;
        case 2: /* Drop. */
            memmove(out + at, out + at + 1, used - at - 1);
            --used;
            break;
        default: /* Flip a bit. */
            out[at] = (char)((unsigned char)out[at] ^ (1u << next_random(&state) % 8));
        }
    }
    return used;
}

static void compare_file(const char *path, LexCounts *counts) {
    static constexpr size_t MUTATIONS = 48;
    Blob file = read_file(path);
    bool same = selfhost_lex_same(file.data, file.size, counts);
    ++counts->files;
    for (size_t i = 0; i < MUTATIONS && same; ++i, ++counts->mutations) {
        char text[512];
        /* The seed is from the size, as the files come in any order. */
        const size_t len = selfhost_lex_mutate(file.data, file.size, file.size * MUTATIONS + i, text, sizeof text);
        same = selfhost_lex_same(text, len, counts);
    }
    if (!same) fprintf(stderr, "in %s\n", path);
    REQUIRE(same);
    free(file.data);
}

/* The .sc, .c and .h files under a directory. */
static void compare_directory(const char *path, LexCounts *counts) {
    DIR *directory = opendir(path);
    REQUIRE(directory != nullptr);
    for (const struct dirent *entry; (entry = readdir(directory)) != nullptr;) {
        if (entry->d_name[0] == '.') continue;
        char name[1024];
        const int n = snprintf(name, sizeof name, "%s/%s", path, entry->d_name);
        REQUIRE(n > 0 && (size_t)n < sizeof name);
        struct stat info;
        REQUIRE(lstat(name, &info) == 0);
        const char *dot = strrchr(entry->d_name, '.');
        if (S_ISDIR(info.st_mode)) compare_directory(name, counts);
        else if (S_ISREG(info.st_mode) && dot != nullptr && (strcmp(dot, ".sc") == 0 || strcmp(dot, ".c") == 0 || strcmp(dot, ".h") == 0))
            compare_file(name, counts);
    }
    REQUIRE(closedir(directory) == 0);
}

static void compare_files(LexCounts *counts) {
    static const char *const ROOTS[] = { "src", "include", "stdlib", "tests", "tools", "verification" };
    for (size_t i = 0; i < sizeof ROOTS / sizeof *ROOTS; ++i) compare_directory(ROOTS[i], counts);
    REQUIRE(counts->files > 0);
}

/* ==== What the comparison does not see ==== */

static void compare_names(LexCounts *counts) {
    for (uint32_t k = 0; k <= UINT16_MAX; ++k) {
        const char *expected = stage0_tok_kind_name((ScTokKind)k), *got = sc_tok_kind_name((ScTokKind)k);
        if (strcmp(expected, got) != 0) fprintf(stderr, "kind %" PRIu32 " is \"%s\" in stage 0 and \"%s\" as shipped\n", k, expected, got);
        REQUIRE(strcmp(expected, got) == 0);
        const sc_slice_c_uint8_t name = sc_lex_core_kind_name((enum LxKind)k);
        REQUIRE(name.len == strlen(expected) + 1);
        const bool named = strcmp(expected, "<unknown>") != 0;
        REQUIRE(named == (k <= SC_TOK_RSHIFT_EQ));
        counts->kinds += named;
    }
}

/* A change to any field of a token is a difference. */
static size_t check_fields(void) {
    const ScToken token = { .kind = SC_TOK_IDENT, .span = { 1, 2, 3, 4 }, .sym = 5, .int_val = 6 };
    ScToken changed[FIELDS];
    for (size_t i = 0; i < FIELDS; ++i) changed[i] = token;
    changed[0].kind = SC_TOK_LIFETIME;
    changed[1].span.file_id ^= 1;
    changed[2].span.offset ^= 1;
    changed[3].span.len ^= 1;
    changed[4].span.macro_origin ^= 1;
    changed[5].sym ^= 1;
    changed[6].int_val ^= (uint64_t)1 << 63; /* The sign of a zero, for example. */
    changed[7].spelling_offset_hi = 1;
    changed[8].spelling_len_hi = 1;
    changed[9].float_is_f32 = true;
    changed[10].int_is_unsigned = true;
    changed[11].int_long_count = 1;
    changed[12].int_is_decimal = true;
    changed[13].str_inexact = true;
    changed[14].at_bol = true;
    changed[15].has_leading_space = true;
    REQUIRE(different_field(&token, &token) == FIELDS);
    for (size_t i = 0; i < FIELDS; ++i) REQUIRE(different_field(&token, &changed[i]) == i);
    return FIELDS;
}

static void check_vector(void) {
    ScTokenVec v = { .len = 7, .cap = 9 };
    sc_tokvec_init(&v);
    REQUIRE(v.data == nullptr && v.len == 0 && v.cap == 0);
    for (uint32_t i = 0; i < 1000; ++i) {
        sc_tokvec_push(&v, i == 0 ? (ScToken){ .sym = 1 } : v.data[i - 1]); /* Also as the vector moves. */
        ++v.data[i].sym;
    }
    REQUIRE(v.len == 1000 && v.cap == 1024);
    for (uint32_t i = 0; i < 1000; ++i) REQUIRE(v.data[i].sym == i + 2);
    sc_tokvec_destroy(&v);
    REQUIRE(v.data == nullptr && v.len == 0 && v.cap == 0);
}

/* ==== Queries ==== */

/* The digits of a float without separators and suffix, or an empty text for an integer. The
 * tokens do not show them, but converting them must give the token's value. */
static size_t float_text(const char *text, const ScToken *t, char *out) {
    const char *p = text + t->span.offset;
    if (p[0] == '0' && p[1] != '\0' && strchr("xXbB", p[1]) != nullptr) return 0;
    size_t n = strspn(p, "0123456789'"), used = 0;
    const size_t whole = n;
    if (p[n] == '.' && p[n + 1] != '.') n += 1 + strspn(p + n + 1, "0123456789'");
    if (p[n] == 'e' || p[n] == 'E') {
        ++n;
        if (p[n] == '+' || p[n] == '-') ++n;
        n += strspn(p + n, "0123456789'");
    }
    if (n == whole) return 0;
    for (size_t i = 0; i < n; ++i) if (p[i] != '\'') out[used++] = p[i];
    out[used] = '\0';
    const double value = t->float_is_f32 ? (double)strtof(out, nullptr) : strtod(out, nullptr);
    REQUIRE(memcmp(&value, &t->float_val, sizeof value) == 0);
    return used;
}

static void print_quoted(FILE *out, const char *text, size_t len) {
    fputs(" \"", out);
    for (size_t i = 0; i < len; ++i) {
        const unsigned char c = (unsigned char)text[i];
        if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') fputc(c, out);
        else fprintf(out, "\\%02x", c);
    }
    fputc('"', out);
}

/* A text for the harness, and what lex.c makes of it. The harness runs the module alone, so the text goes to
 * both without line splices, and without those that joining lines makes. */
static void ask(FILE *queries, FILE *answers, const char *source, size_t len, LexCounts *counts) {
    char *text = malloc(len + 1);
    REQUIRE(text != nullptr);
    memcpy(text, source, len);
    for (size_t before = len + 1; before != len;) {
        before = len;
        len = sc_join_lines(text, text, len);
    }
    text[len] = '\0';
    fprintf(queries, "%zu\n", len);
    fwrite(text, 1, len, queries);
    ++counts->queries;

    REQUIRE(lex_both(text, len, counts));
    char *digits = malloc(len + 1);
    REQUIRE(digits != nullptr);
    fprintf(answers, "= %d\n", stage0_lex_is_pp_number(text, len));
    size_t e = 0;
    for (size_t i = 0; i < stage0.tokens.len; ++i) {
        const ScToken *t = &stage0.tokens.data[i];
        for (; e < error_count && errors[e].span.offset == t->span.offset; ++e) {
            fprintf(answers, "! %d %" PRIu32 " %" PRIu32 "\n", errors[e].status, errors[e].span.offset, errors[e].span.len);
        }
        const bool number = t->kind == SC_TOK_FLOAT_LIT || t->kind == SC_TOK_PP_NUMBER;
        const size_t float_len = number ? float_text(text, t, digits) : 0;
        fprintf(answers, "%d %" PRIu32 " %" PRIu32 " %d%d%d%d%d%d%d %" PRIu64, t->kind, t->span.offset, t->span.len, t->at_bol,
                t->has_leading_space, t->float_is_f32, t->int_is_unsigned, t->int_long_count, t->int_is_decimal, t->str_inexact,
                float_len > 0 ? 0 : t->int_val);
        if (float_len > 0) print_quoted(answers, digits, float_len);
        if (t->sym != SC_SYM_NONE) print_quoted(answers, sc_intern_str(&stage0.names, t->sym), sc_intern_len(&stage0.names, t->sym));
        fputc('\n', answers);
    }
    for (; e < error_count; ++e) fprintf(answers, "! %d %" PRIu32 " %" PRIu32 "\n", errors[e].status, errors[e].span.offset, errors[e].span.len);
    free(digits);
    free(text);
    free_tokens();
}

LexCounts selfhost_lex_cases(FILE *queries, FILE *answers) {
    LexCounts counts = { .fields = check_fields() };
    compare_names(&counts);
    check_vector();
    compare_cases(&counts);
    compare_splices(&counts);
    compare_long_comments(&counts);
    compare_strings(&counts);
    compare_files(&counts);

    for (uint32_t k = 0; k <= SC_TOK_RSHIFT_EQ + 1; ++k) fprintf(answers, "%s\n", stage0_tok_kind_name((ScTokKind)k));
    for (size_t i = 0; i < CASE_COUNT; ++i) ask(queries, answers, CASES[i].data, CASES[i].len, &counts);
    static const char *const FILES[] = { "src/front/lex.sc", "tests/selfhost_lex.c", "include/safec23.h" };
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; ++i) {
        Blob file = read_file(FILES[i]);
        ask(queries, answers, file.data, file.size, &counts);
        for (size_t n = 0; n < 200; ++n) {
            char text[256];
            const size_t len = selfhost_lex_mutate(file.data, file.size, n, text, sizeof text - 1);
            text[len] = '\0';
            ask(queries, answers, text, len, &counts);
        }
        free(file.data);
    }
    return counts;
}

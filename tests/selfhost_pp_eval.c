/* See selfhost_pp_eval.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_pp_eval.h"
#include "front/pp_eval.h"
#include "selfhost_target.h"
#include "test_process.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#define sc_pp_eval stage0_pp_eval
#include "front/pp_eval.c"
#undef sc_pp_eval

/* ==== Both evaluators ==== */

static PpEvalCounts counts;
static bool seen[SC_PP_EVAL_REM_OVERFLOW + 1];
static FILE *query_file, *answer_file; /* Null while the harness is not asked. */
static ScPpEvalResult last;

static bool same_result(ScPpEvalResult a, ScPpEvalResult b) {
    return a.value.bits == b.value.bits && a.value.is_unsigned == b.value.is_unsigned && a.status == b.status && a.fault == b.fault;
}

static void print_result(FILE *out, ScPpEvalResult r) {
    fprintf(out, "%d %zu %d %" PRIu64 "\n", r.status, r.fault, r.value.is_unsigned, r.value.bits);
}

static ScPpEvalResult both(const ScPpEvalToken *tokens, size_t count, uint32_t max_depth) {
    const ScPpEvalResult stage0 = stage0_pp_eval(tokens, count, max_depth), shipped = sc_pp_eval(tokens, count, max_depth);
    if (!same_result(stage0, shipped)) {
        fputs("the evaluators differ on kind:value", stderr);
        for (size_t i = 0; i < count && i < 100; ++i) {
            fprintf(stderr, " %d:%" PRIu64 "%s", tokens[i].kind, tokens[i].value, tokens[i].is_unsigned ? "u" : "");
        }
        fputs("\nstage 0: ", stderr);
        print_result(stderr, stage0);
        fputs("shipped: ", stderr);
        print_result(stderr, shipped);
    }
    REQUIRE(same_result(stage0, shipped));
    REQUIRE(stage0.status == SC_PP_EVAL_OK || (stage0.value.bits == 0 && !stage0.value.is_unsigned));
    REQUIRE(stage0.fault < count || (count == 0 && stage0.fault == 0));
    ++counts.compared;
    counts.errors += stage0.status != SC_PP_EVAL_OK;
    seen[stage0.status] = true;
    if (query_file != nullptr) {
        fprintf(query_file, "%" PRIu32 " %zu", max_depth, count);
        for (size_t i = 0; i < count; ++i) {
            fprintf(query_file, " %d %d %" PRIu64, tokens[i].kind, tokens[i].is_unsigned, tokens[i].value);
        }
        fputc('\n', query_file);
        print_result(answer_file, stage0);
        ++counts.queries;
    }
    last = shipped;
    return shipped;
}

/* pp.c itself, which asks both() here. */
#define sc_pp_eval both
#define sc_preprocess_file tested_preprocess_file
#include "front/pp.c"
#undef sc_pp_eval
#undef sc_preprocess_file

/* Preprocesses a source and leaves what both evaluators said about its last #if. */
static bool preprocess(const char *text, const ScTargetInfo *target, uint32_t limit) {
    static ScPpEvalResult none = { .status = SC_PP_EVAL_REM_OVERFLOW, .fault = SIZE_MAX };
    last = none;
    ScArena arena;
    ScSourceManager sources;
    ScInterner names;
    ScDiagEngine diag;
    sc_arena_init(&arena, 1 << 12);
    sc_srcmgr_init(&sources);
    sc_intern_init(&names, &arena, 64);
    Blob messages = {};
    FILE *out = open_memstream(&messages.data, &messages.size);
    REQUIRE(out != nullptr);
    sc_diag_init(&diag, &sources, out);
    diag.recursion_limit = limit;
    ScTokenVec tokens = {};
    const ScPpOptions options = { .target = target };
    const ScFileId file = sc_srcmgr_add_buffer(&sources, "text", text, strlen(text));
    const bool ok = tested_preprocess_file(&arena, &sources, &names, &diag, file, &options, &tokens);
    REQUIRE(fclose(out) == 0);
    REQUIRE(ok == (messages.size == 0) && diag.recursion_depth == 0);
    REQUIRE(diag.recursion_limit_exceeded == (last.status == SC_PP_EVAL_TOO_DEEP));
    free(messages.data);
    sc_tokvec_destroy(&tokens);
    sc_intern_destroy(&names);
    sc_srcmgr_destroy(&sources);
    sc_arena_destroy(&arena);
    return ok;
}

/* ==== Written cases ==== */

typedef struct Case {
    const char *text;
    uint64_t bits;
    size_t fault;
    ScPpEvalStatus status;
    bool is_unsigned;
} Case;

#define S(text, value) { text, (uint64_t)(int64_t)(value), 0, SC_PP_EVAL_OK, false }
#define U(text, value) { text, (value), 0, SC_PP_EVAL_OK, true }
#define E(text, status, fault) { text, 0, fault, SC_PP_EVAL_##status, false }
#define MIN "(-9223372036854775807 - 1)" /* Seven tokens with the parentheses. */
#define MAX "9223372036854775807"

static const Case CASES[] = {
    /* Operands. */
    S("0", 0), S("42", 42), U("42u", 42), S("42L", 42), U("42ULL", 42), S("true", 1), S("false", 0), S("nullptr", 0), S("int", 0),
    S("unknown", 0), S("ONE", 1), S("LATER", 0), S("(7)", 7), S("((7))", 7), S("defined ONE", 1), S("defined(NONE)", 0),
    S("defined ONE + defined(ONE)", 2),
    S(MAX, INT64_MAX), E("9223372036854775808", BIG_DECIMAL, 0), U("9223372036854775808u", 1ull << 63), E("-9223372036854775808", BIG_DECIMAL, 1),
    E("18446744073709551615", BIG_DECIMAL, 0), U("18446744073709551615U", UINT64_MAX), S("0x7fffffffffffffff", INT64_MAX),
    U("0x8000000000000000", 1ull << 63), U("0xffffffffffffffff", UINT64_MAX), S("0777777777777777777777", INT64_MAX),
    U("01000000000000000000000", 1ull << 63), S("0b111", 7),
    U("0b1000000000000000000000000000000000000000000000000000000000000000", 1ull << 63),
    E("1.0", HAS_FLOAT, 0), E("1 + 1e3f", HAS_FLOAT, 2), E("0 && 1.5", HAS_FLOAT, 2), E("MADE", HAS_DEFINED, 0), E("1 || MADE", HAS_DEFINED, 2),
    E("\"s\"", BAD_OPERAND, 0), E("1 + #", BAD_OPERAND, 2),
    /* Precedence, each level against the next, and what groups to the left. */
    S("1 ? 2 : 0 || 1", 2), S("0 ? 2 : 0 || 1", 1), S("1 || 1 && 0", 1), S("(1 || 1) && 0", 0), S("0 && 0 | 1", 0), S("1 && 1 | 0", 1),
    S("1 | 1 ^ 1", 1), S("(1 | 1) ^ 1", 0), S("1 ^ 1 & 0", 1), S("(1 ^ 1) & 0", 0), S("4 & 4 == 4", 0), S("(4 & 4) == 4", 1),
    S("0 == 0 < 0", 1), S("(0 == 0) < 0", 0), S("1 < 1 << 1", 1), S("(1 < 1) << 1", 0), S("1 << 1 + 1", 4), S("(1 << 1) + 1", 3),
    S("1 + 2 * 3", 7), S("(1 + 2) * 3", 9), S("-2 * 3", -6), S("- 1 + 2", 1), S("!0 + 1", 2), S("~0 & 5", 5), S("!1 == 0", 1),
    S("9 - 4 - 3", 2), S("100 / 10 / 5", 2), S("100 / 10 * 5", 50), S("17 % 10 % 4", 3), S("256 >> 4 >> 2", 4), S("1 << 2 << 3", 32),
    S("3 > 2 > 1", 0), S("1 == 1 == 1", 1), S("2 == 2 != 2", 1), S("5 >= 5 <= 1", 1),
    S("1 ? 2 : 3 ? 4 : 5", 2), S("0 ? 2 : 0 ? 4 : 5", 5), S("0 ? 1 ? 2 : 3 : 4", 4), S("1 ? 0 ? 2 : 3 : 4", 3), E("1 ? (0, 2) : 3", NO_RPAREN, 4),
    S("- - 5", 5), S("-~5", 6), S("!!7", 1), S("~~7", 7), S("+-+7", -7), S("!-0", 1),
    /* Signs. The usual conversions make a mixed operation unsigned. */
    S("-1 < 0", 1), S("-1 < 0u", 0), S("-1 > 0u", 1), S("-1 <= 0u", 0), S("-1 >= 0u", 1), S("-1 == 0xffffffffffffffff", 1),
    U("-1 + 0u", UINT64_MAX), U("0u - 1", UINT64_MAX), U("-1u", UINT64_MAX), U("~0u", UINT64_MAX), U("1 | 0u", 1), U("1 ^ 0u", 1),
    U("1 & 1u", 1), S("1u == 1", 1), S("1u && 1u", 1), S("0u || 0u", 0), S("!0u", 1), U("+3u", 3), U("0xffffffffffffffff * 2", UINT64_MAX - 1),
    U("-1 / 2u", INT64_MAX), U("-1 % 10u", 5), S("-7 / 2", -3), S("-7 % 2", -1), S("7 % -2", 1), S("-1 >> 1", -1), U("-1 + 0u >> 63", 1),
    S("-8 >> 1u", -4), S("1 << 3u", 8), U("1u << 63", 1ull << 63), U("3u << 63", 1ull << 63),
    /* An operand that is not evaluated has no errors but still has a sign. */
    S("0 && 1 / 0", 0), S("1 || 1 / 0", 1), S("1 ? 2 : 1 / 0", 2), S("0 ? 1 / 0 : 2", 2), S("0 && 1 % 0", 0), S("0 && 1 << 64", 0),
    S("0 && 1 >> -1", 0), S("0 && -1 << 1", 0), S("0 && " MAX " + 1", 0), S("1 || " MIN " / -1", 1), S("1 || " MIN " % -1", 1),
    S("1 || -" MIN, 1), S("0 && (1 || 1 / 0)", 0), S("0 && (0 || 1 / 0)", 0), S("1 || (1 && 1 / 0)", 1), S("0 ? (1 ? 1 / 0 : 1) : 3", 3),
    S("0 && 1 / 0 || 1", 1), E("0 && 1 / 0 || 1 / 0", DIV_ZERO, 7), E("1 && 1 / 0", DIV_ZERO, 3), E("0 || 1 / 0", DIV_ZERO, 3),
    E("1 ? 1 / 0 : 2", DIV_ZERO, 3), E("0 ? 2 : 1 / 0", DIV_ZERO, 5),
    U("1 ? -1 : 0u", UINT64_MAX), U("0 ? 0u : -1", UINT64_MAX), S("(1 ? -1 : 0u) > 0", 1), S("(1 ? -1 : 0) > 0", 0),
    U("1 ? -1 : 0u / 0", UINT64_MAX), U("1 ? -1 : 0 % 0u", UINT64_MAX), U("1 ? -1 : 1u << 64", UINT64_MAX), S("1 ? -1 : 1 << 64u", -1),
    U("1 ? -1 : 1u >> 64", UINT64_MAX), U("1 ? -1 : -0u", UINT64_MAX), U("1 ? -1 : ~0u", UINT64_MAX), S("1 ? -1 : !0u", -1),
    S("1 ? -1 : 0u == 0u", -1), S("1 ? -1 : (0u && 0u)", -1), U("1 ? -1 : (0 ? 0 : 0u)", UINT64_MAX), U("1 ? -1 : 0x8000000000000000", UINT64_MAX),
    /* Errors of evaluated arithmetic, at the operator. */
    E(MAX " + 1", SIGNED_OVERFLOW, 1), E(MIN " - 1", SIGNED_OVERFLOW, 6), E(MAX " * 2", SIGNED_OVERFLOW, 1), E("-" MIN, SIGNED_OVERFLOW, 0),
    E(MIN " * -1", SIGNED_OVERFLOW, 6), E("1 << 63", SIGNED_OVERFLOW, 1), E("3 << 62", SIGNED_OVERFLOW, 1), S("1 << 62", 1ll << 62),
    S("0 << 63", 0), S(MAX " + 0", INT64_MAX), S(MIN, INT64_MIN), S(MIN " + 0", INT64_MIN), U(MAX "u + 1", 1ull << 63),
    U("18446744073709551615u + 1", 0), U("0u - 0u", 0), U("18446744073709551615u * 18446744073709551615u", 1),
    E("1 / 0", DIV_ZERO, 1), E("1 % 0", REM_ZERO, 1), E("1u / 0u", DIV_ZERO, 1), E("1u % 0", REM_ZERO, 1), E("0 / 0", DIV_ZERO, 1),
    E(MIN " / -1", DIV_OVERFLOW, 6), E(MIN " % -1", REM_OVERFLOW, 6), S(MIN " / 1", INT64_MIN), S(MIN " % 1", 0), U(MIN " / -1u", 0),
    U(MIN " % -1u", 1ull << 63), S("(" MIN " + 1) / -1", INT64_MAX),
    E("1 << 64", SHIFT_COUNT, 1), E("1 >> 64", SHIFT_COUNT, 1), E("1u << 64", SHIFT_COUNT, 1), E("1 << -1", SHIFT_COUNT, 1),
    E("1 >> -1", SHIFT_COUNT, 1), E("0 >> 0xffffffffffffffff", SHIFT_COUNT, 1), S("1 >> 63", 0), S(MIN " >> 63", -1),
    E("-1 << 0", SHIFT_NEGATIVE, 2), E("-1 << 1", SHIFT_NEGATIVE, 2), E("-1 << 64", SHIFT_COUNT, 2),
    /* Syntax. A missing token is blamed on the last one. */
    E("", NO_OPERAND, 0), E("NOTHING", NO_OPERAND, 0), E("+", NO_OPERAND, 0), E("1 +", NO_OPERAND, 1), E("1 &&", NO_OPERAND, 1),
    E("(", NO_OPERAND, 0), E("!", NO_OPERAND, 0), E("1 ?", NO_OPERAND, 1), E("1 ? 2 :", NO_OPERAND, 3), E("- - -", NO_OPERAND, 2),
    E(")", BAD_OPERAND, 0), E("()", BAD_OPERAND, 1), E("* 1", BAD_OPERAND, 0), E("1 + * 2", BAD_OPERAND, 2), E("1 + + * 2", BAD_OPERAND, 3),
    E("? 1 : 2", BAD_OPERAND, 0), E("1 ? : 2", BAD_OPERAND, 2), E("1 < > 2", BAD_OPERAND, 2), E("1 ++ 2", EXTRA_TOKEN, 1),
    E("(1", NO_RPAREN, 1), E("(1 2)", NO_RPAREN, 2), E("((1)", NO_RPAREN, 3), E("(1 ? 2)", NO_COLON, 4), E("1 ? 2", NO_COLON, 2),
    E("1 ? 2 ; 3", NO_COLON, 3), E("1 ? 2 3 : 4", NO_COLON, 3), E("1 2", EXTRA_TOKEN, 1), E("1 )", EXTRA_TOKEN, 1), E("1 : 2", EXTRA_TOKEN, 1),
    E("1 = 1", EXTRA_TOKEN, 1), E("1 , 2", EXTRA_TOKEN, 1), E("unknown(1)", EXTRA_TOKEN, 1), E("1 ? 2 : 3 : 4", EXTRA_TOKEN, 5),
    E("1 ! 2", EXTRA_TOKEN, 1), E("1 ~ 2", EXTRA_TOKEN, 1), E("true false", EXTRA_TOKEN, 1), E("0 && 1 2", EXTRA_TOKEN, 3),
    /* The first error is the one reported. */
    E("1 / 0 + 1.5", DIV_ZERO, 1), E("1.5 / 0", HAS_FLOAT, 0), E("(1 / 0", DIV_ZERO, 2), E("1 / 0 )", DIV_ZERO, 1), E("1 / 0 ? 1", DIV_ZERO, 1),
    E("1 / 0 / 0", DIV_ZERO, 1), E("1 / (1 % 0)", REM_ZERO, 4), E("9223372036854775808 + 1.0", BIG_DECIMAL, 0),
};
static constexpr size_t CASE_COUNT = sizeof CASES / sizeof *CASES;

static void run_cases(void) {
    const ScTargetInfo target = sc_target_default();
    for (size_t i = 0; i < CASE_COUNT; ++i, ++counts.cases) {
        const Case *c = &CASES[i];
        char text[512];
        snprintf(text, sizeof text, "#define ONE 1\n#define NOTHING\n#define MADE defined\n#if %s\n#endif\n", c->text);
        const bool ok = preprocess(text, &target, SC_DEFAULT_RECURSION_LIMIT);
        const bool right = last.value.bits == c->bits && last.value.is_unsigned == c->is_unsigned && last.status == c->status &&
                           last.fault == c->fault && ok == (c->status == SC_PP_EVAL_OK);
        if (!right) {
            fprintf(stderr, "#if %s: ", c->text);
            print_result(stderr, last);
        }
        REQUIRE(right);
    }
}

/* Every byte in a character literal, by its own sign and beside others, on every target. */
static void run_chars(void) {
    for (size_t t = 0; t < SELFHOST_TARGET_COUNT; ++t) {
        ScTargetInfo target;
        REQUIRE(sc_target_parse(SELFHOST_TRIPLES[t], &target));
        const bool is_signed = strcmp(SELFHOST_TRIPLES[t], "aarch64-linux-gnu") != 0;
        for (int byte = 0; byte < 256; ++byte) {
            const int64_t value = is_signed && byte > 127 ? byte - 256 : byte;
            char text[96];
            for (int raw = 0; raw < 2; ++raw) {
                if (raw && (byte < 32 || byte == '\'' || byte == '\\')) continue;
                char literal[16];
                snprintf(literal, sizeof literal, raw ? "'%c'" : "'\\x%02x'", byte);
                snprintf(text, sizeof text, "#if %s\n#endif\n", literal);
                REQUIRE(preprocess(text, &target, SC_DEFAULT_RECURSION_LIMIT));
                REQUIRE(last.value.bits == (uint64_t)value && !last.value.is_unsigned);
                snprintf(text, sizeof text, "#if %s < 0\n#endif\n", literal);
                REQUIRE(preprocess(text, &target, SC_DEFAULT_RECURSION_LIMIT) && last.value.bits == (value < 0));
                snprintf(text, sizeof text, "#if %s << 1\n#endif\n", literal);
                REQUIRE(preprocess(text, &target, SC_DEFAULT_RECURSION_LIMIT) == (value >= 0));
                REQUIRE(last.status == (value < 0 ? SC_PP_EVAL_SHIFT_NEGATIVE : SC_PP_EVAL_OK));
                counts.chars += 3;
            }
        }
    }
}

/* ==== Arithmetic, against integers wide enough to be exact ==== */

typedef _BitInt(130) Wide;

static Wide wide(ScPpValue v, bool is_unsigned) {
    return is_unsigned ? (Wide)v.bits : (Wide)(int64_t)v.bits;
}

/* The answer to `l OP r`, with the operator as the token at fault. */
static ScPpEvalResult exact(ScPpEvalKind op, ScPpValue l, ScPpValue r) {
    const bool u = l.is_unsigned || r.is_unsigned;
    const Wide a = wide(l, u), b = wide(r, u);
    Wide out = 0;
    bool result_unsigned = u;
    switch (op) {
        case SC_PP_EVAL_PIPEPIPE: return (ScPpEvalResult){ .value.bits = a != 0 || b != 0 };
        case SC_PP_EVAL_AMPAMP: return (ScPpEvalResult){ .value.bits = a != 0 && b != 0 };
        case SC_PP_EVAL_EQEQ: return (ScPpEvalResult){ .value.bits = a == b };
        case SC_PP_EVAL_BANG_EQ: return (ScPpEvalResult){ .value.bits = a != b };
        case SC_PP_EVAL_LT: return (ScPpEvalResult){ .value.bits = a < b };
        case SC_PP_EVAL_LT_EQ: return (ScPpEvalResult){ .value.bits = a <= b };
        case SC_PP_EVAL_GT: return (ScPpEvalResult){ .value.bits = a > b };
        case SC_PP_EVAL_GT_EQ: return (ScPpEvalResult){ .value.bits = a >= b };
        case SC_PP_EVAL_PIPE: out = a | b; break;
        case SC_PP_EVAL_CARET: out = a ^ b; break;
        case SC_PP_EVAL_AMP: out = a & b; break;
        case SC_PP_EVAL_PLUS: out = a + b; break;
        case SC_PP_EVAL_MINUS: out = a - b; break;
        case SC_PP_EVAL_STAR: out = a * b; break;
        case SC_PP_EVAL_LSHIFT: case SC_PP_EVAL_RSHIFT: {
            const Wide value = wide(l, l.is_unsigned), count = wide(r, r.is_unsigned);
            if (count < 0 || count > 63) return (ScPpEvalResult){ .status = SC_PP_EVAL_SHIFT_COUNT, .fault = 1 };
            if (op == SC_PP_EVAL_LSHIFT && value < 0) return (ScPpEvalResult){ .status = SC_PP_EVAL_SHIFT_NEGATIVE, .fault = 1 };
            const Wide power = (Wide)1 << (int)count;
            /* A right shift rounds down. */
            out = op == SC_PP_EVAL_LSHIFT ? value * power : (value - ((value % power + power) % power)) / power;
            result_unsigned = l.is_unsigned;
            break;
        }
        default: {
            const bool quotient = op == SC_PP_EVAL_SLASH;
            if (b == 0) return (ScPpEvalResult){ .status = quotient ? SC_PP_EVAL_DIV_ZERO : SC_PP_EVAL_REM_ZERO, .fault = 1 };
            if (a / b > INT64_MAX && !u) {
                return (ScPpEvalResult){ .status = quotient ? SC_PP_EVAL_DIV_OVERFLOW : SC_PP_EVAL_REM_OVERFLOW, .fault = 1 };
            }
            out = quotient ? a / b : a % b;
        }
    }
    if (!result_unsigned && (out > INT64_MAX || out < INT64_MIN)) return (ScPpEvalResult){ .status = SC_PP_EVAL_SIGNED_OVERFLOW, .fault = 1 };
    return (ScPpEvalResult){ .value = { (uint64_t)out, result_unsigned } };
}

static constexpr uint32_t DEPTH = SC_DEFAULT_RECURSION_LIMIT;

/* A character is the one operand that can hold any signed value. */
static ScPpEvalToken literal(ScPpValue v) {
    return (ScPpEvalToken){ v.bits, v.is_unsigned ? SC_PP_EVAL_INT : SC_PP_EVAL_CHAR, v.is_unsigned };
}

static const ScPpEvalToken ZERO = { .kind = SC_PP_EVAL_INT }, ONE = { .value = 1, .kind = SC_PP_EVAL_INT },
                           UZERO = { .kind = SC_PP_EVAL_INT, .is_unsigned = true };
#define OP(name) ((ScPpEvalToken){ .kind = SC_PP_EVAL_##name })

static void run_arithmetic(FILE *queries, FILE *answers) {
    static const uint64_t VALUES[] = { 0, 1, 2, 3, 7, 31, 62, 63, 64, 65, 0xffffffff, 0x100000000, INT64_MAX - 1ull, INT64_MAX, 1ull << 63,
                                       (1ull << 63) + 1, (uint64_t)-64, (uint64_t)-2, UINT64_MAX, 0x5555555555555555, 3037000499, 3037000500 };
    static constexpr size_t VALUE_COUNT = sizeof VALUES / sizeof *VALUES;
    for (size_t i = 0; i < 2 * VALUE_COUNT; ++i) for (size_t k = 0; k < 2 * VALUE_COUNT; ++k) {
        const ScPpValue l = { VALUES[i / 2], i % 2 }, r = { VALUES[k / 2], k % 2 };
        const ScPpEvalToken a = literal(l), b = literal(r);
        for (ScPpEvalKind op = SC_PP_EVAL_PIPEPIPE; op <= SC_PP_EVAL_PERCENT; ++op) {
            const ScPpEvalToken o = { .kind = op };
            const ScPpEvalResult want = exact(op, l, r);
            /* The backends get a part of these. */
            const bool ask = (i * 7 + k * 5 + op) % 11 == 0;
            query_file = ask ? queries : nullptr;
            answer_file = ask ? answers : nullptr;
            REQUIRE(same_result(both((const ScPpEvalToken[]){ a, o, b }, 3, DEPTH), want));
            query_file = answer_file = nullptr;

            /* Not evaluated, it is never an error, and its sign is what the result would have.
             * `1 ? -1 : (a OP b)` has that sign, and the logical operators drop it. */
            const bool sign = want.status == SC_PP_EVAL_OK ? want.value.is_unsigned :
                              op == SC_PP_EVAL_LSHIFT || op == SC_PP_EVAL_RSHIFT ? l.is_unsigned : l.is_unsigned || r.is_unsigned;
            ScPpEvalResult got = both((const ScPpEvalToken[]){ ONE, OP(QUESTION), OP(MINUS), ONE, OP(COLON), OP(LPAREN), a, o, b, OP(RPAREN) }, 10, DEPTH);
            REQUIRE(same_result(got, (ScPpEvalResult){ .value = { UINT64_MAX, sign } }));
            got = both((const ScPpEvalToken[]){ ZERO, OP(QUESTION), a, o, b, OP(COLON), OP(MINUS), ONE }, 8, DEPTH);
            REQUIRE(same_result(got, (ScPpEvalResult){ .value = { UINT64_MAX, sign } }));
            got = both((const ScPpEvalToken[]){ ZERO, OP(AMPAMP), OP(LPAREN), a, o, b, OP(RPAREN) }, 7, DEPTH);
            REQUIRE(same_result(got, (ScPpEvalResult){}));
            got = both((const ScPpEvalToken[]){ ONE, OP(PIPEPIPE), OP(LPAREN), a, o, b, OP(RPAREN) }, 7, DEPTH);
            REQUIRE(same_result(got, (ScPpEvalResult){ .value.bits = 1 }));

            /* Evaluated on the right, the same error is three tokens later. */
            got = both((const ScPpEvalToken[]){ ONE, OP(AMPAMP), OP(LPAREN), a, o, b, OP(RPAREN) }, 7, DEPTH);
            REQUIRE(got.status == want.status && (want.status == SC_PP_EVAL_OK ? got.value.bits == (want.value.bits != 0) && !got.value.is_unsigned
                                                                               : got.fault == want.fault + 3));
            got = both((const ScPpEvalToken[]){ ZERO, OP(QUESTION), UZERO, OP(COLON), a, o, b }, 7, DEPTH);
            REQUIRE(got.status == want.status && (want.status == SC_PP_EVAL_OK ? got.value.bits == want.value.bits && got.value.is_unsigned
                                                                               : got.fault == want.fault + 4));
            counts.arithmetic += 7;
        }
        /* Every pair of operators: the two evaluators must group them alike. */
        if (i % 6 == 0 && k % 6 == 1) {
            for (ScPpEvalKind o1 = SC_PP_EVAL_PIPEPIPE; o1 <= SC_PP_EVAL_PERCENT; ++o1) {
                for (ScPpEvalKind o2 = SC_PP_EVAL_PIPEPIPE; o2 <= SC_PP_EVAL_PERCENT; ++o2, ++counts.arithmetic) {
                    both((const ScPpEvalToken[]){ a, { .kind = o1 }, b, { .kind = o2 }, ONE }, 5, DEPTH);
                }
            }
        }
    }
}

/* ==== Sequences ==== */

static uint64_t next_random(uint64_t *state) { /* SplitMix64 */
    uint64_t z = *state += 0x9e3779b97f4a7c15;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9;
    z = (z ^ (z >> 27)) * 0x94d049bb133111eb;
    return z ^ (z >> 31);
}

/* Every sequence of up to three tokens of all kinds, and up to six of those that shape an
 * expression. */
static void run_sequences(void) {
    static const ScPpEvalKind SHAPES[] = { SC_PP_EVAL_INT, SC_PP_EVAL_LPAREN, SC_PP_EVAL_RPAREN, SC_PP_EVAL_QUESTION, SC_PP_EVAL_COLON,
                                           SC_PP_EVAL_MINUS, SC_PP_EVAL_AMPAMP, SC_PP_EVAL_SLASH };
    for (size_t set = 0; set < 2; ++set) {
        const size_t base = set == 0 ? SC_PP_EVAL_OTHER + 1 : sizeof SHAPES / sizeof *SHAPES, longest = set == 0 ? 3 : 6;
        size_t total = 1;
        for (size_t len = 0; len <= longest; ++len, total *= base) {
            for (size_t n = 0; n < total; ++n, ++counts.sequences) {
                ScPpEvalToken tokens[6];
                size_t rest = n;
                for (size_t i = 0; i < len; ++i, rest /= base) {
                    const size_t at = rest % base;
                    tokens[i] = (ScPpEvalToken){ .value = i % 3, .kind = set == 0 ? (ScPpEvalKind)at : SHAPES[at], .is_unsigned = i == 2 };
                }
                both(tokens, len, DEPTH);
            }
        }
    }
}

static constexpr size_t LONGEST = 400;
typedef struct Tokens {
    ScPpEvalToken data[LONGEST];
    size_t len;
} Tokens;

static void add(Tokens *t, ScPpEvalToken token) {
    if (t->len < LONGEST) t->data[t->len++] = token;
}

static ScPpEvalToken random_operand(uint64_t *state) {
    static const uint64_t VALUES[] = { 0, 0, 1, 1, 2, 3, 5, 62, 63, 64, INT64_MAX, 1ull << 63, UINT64_MAX };
    const uint64_t r = next_random(state);
    ScPpEvalToken t = { .value = VALUES[r % (sizeof VALUES / sizeof *VALUES)], .kind = SC_PP_EVAL_INT, .is_unsigned = r >> 32 & 1 };
    if ((r >> 40) % 4 == 0) t = (ScPpEvalToken){ .value = t.value, .kind = SC_PP_EVAL_CHAR };
    if ((r >> 40) % 16 == 1) t = (ScPpEvalToken){ .kind = SC_PP_EVAL_TRUE + (r >> 48) % 2 };
    if ((r >> 40) % 64 == 2) t = (ScPpEvalToken){ .value = t.value, .kind = SC_PP_EVAL_DECIMAL };
    return t;
}

static void random_expression(Tokens *t, uint64_t *state, unsigned depth) {
    const uint64_t r = next_random(state) >> 8;
    const unsigned pick = depth == 0 ? 0 : r % 12;
    if (pick < 3) {
        add(t, random_operand(state));
    } else if (pick == 3) {
        add(t, (ScPpEvalToken){ .kind = (const ScPpEvalKind[]){ SC_PP_EVAL_PLUS, SC_PP_EVAL_MINUS, SC_PP_EVAL_TILDE, SC_PP_EVAL_BANG }[r / 12 % 4] });
        random_expression(t, state, depth - 1);
    } else if (pick == 4) {
        random_expression(t, state, depth - 1);
        add(t, OP(QUESTION));
        random_expression(t, state, depth - 1);
        add(t, OP(COLON));
        random_expression(t, state, depth - 1);
    } else if (pick < 7) {
        add(t, OP(LPAREN));
        random_expression(t, state, depth - 1);
        add(t, OP(RPAREN));
    } else {
        random_expression(t, state, depth - 1);
        add(t, (ScPpEvalToken){ .kind = SC_PP_EVAL_PIPEPIPE + r / 12 % (SC_PP_EVAL_PERCENT - SC_PP_EVAL_PIPEPIPE + 1) });
        random_expression(t, state, depth - 1);
    }
}

static void run_random(FILE *queries, FILE *answers) {
    uint64_t state = 9;
    for (; counts.random < 300000; ++counts.random) {
        Tokens t = {};
        random_expression(&t, &state, 1 + next_random(&state) % 6);
        const uint64_t r = next_random(&state);
        if (r % 4 == 0) { /* One token becomes another, or goes away. */
            const size_t at = (r >> 8) % t.len;
            if (r >> 40 & 1) {
                t.data[at] = (ScPpEvalToken){ .value = r >> 60, .kind = (r >> 48) % (SC_PP_EVAL_OTHER + 1) };
            } else {
                memmove(&t.data[at], &t.data[at + 1], (t.len - at - 1) * sizeof *t.data);
                --t.len;
            }
        }
        const bool ask = counts.random % 200 == 0;
        query_file = ask ? queries : nullptr;
        answer_file = ask ? answers : nullptr;
        /* Now and then the limit is close to how deep the expression is. */
        both(t.data, t.len, r % 3 == 0 ? (uint32_t)(r >> 16) % 10 : DEPTH);
    }
    query_file = answer_file = nullptr;
}

/* ==== Depth ==== */

/* The number 1 this many levels deep. Every level but the last takes `open`, and `close` comes
 * after it. */
static const struct { const char *open, *close; } NESTS[SELFHOST_PP_EVAL_SHAPES] = {
    { "(", ")" }, { "- ", "" }, { "0 ? 2 : ", "" }, { "1 * (", ")" },
};

static char *nested(size_t shape, size_t depth, const char *before, const char *after) {
    Blob text = {};
    FILE *out = open_memstream(&text.data, &text.size);
    REQUIRE(out != nullptr);
    /* The right side of `*` is a level and the parentheses are another. */
    const size_t step = shape == 3 ? 2 : 1, times = (depth - 1) / step;
    fputs(before, out);
    for (size_t i = 0; i < times; ++i) fputs(NESTS[shape].open, out);
    fputs((depth - 1) % step == 0 ? "1" : "+1", out);
    for (size_t i = 0; i < times; ++i) fputs(NESTS[shape].close, out);
    fputs(after, out);
    REQUIRE(fclose(out) == 0);
    return text.data;
}

char *selfhost_pp_eval_nested(size_t shape, size_t depth) {
    return nested(shape, depth, "#if ", "\nint32_t taken(void) { return 1; }\n#endif\n");
}

static void run_depths(void) {
    static const uint32_t LIMITS[] = { 1, 2, 3, 16, 127, SC_DEFAULT_RECURSION_LIMIT, 129, 255, SC_MAX_RECURSION_LIMIT };
    const ScTargetInfo target = sc_target_default();
    for (size_t shape = 0; shape < SELFHOST_PP_EVAL_SHAPES; ++shape) {
        for (size_t i = 0; i < sizeof LIMITS / sizeof *LIMITS; ++i) {
            const uint32_t limit = LIMITS[i];
            for (uint32_t depth = limit > 1 ? limit - 1 : 1; depth <= limit + 2; ++depth, ++counts.depths) {
                char *text = nested(shape, depth, "#if ", "\n#endif\n");
                const bool ok = preprocess(text, &target, limit);
                REQUIRE(ok == (depth <= limit) && last.status == (ok ? SC_PP_EVAL_OK : SC_PP_EVAL_TOO_DEEP));
                if (ok) REQUIRE(last.value.bits == (shape == 1 && depth % 2 == 0 ? UINT64_MAX : 1) && !last.value.is_unsigned);
                free(text);
            }
        }
    }
    /* A caller cannot raise the last limit, and 0 allows nothing. */
    Tokens t = {};
    for (size_t i = 0; i < SC_PP_EVAL_MAX_DEPTH; ++i) add(&t, OP(TILDE));
    add(&t, ONE);
    static const uint32_t OVER[] = { 0, SC_PP_EVAL_MAX_DEPTH, SC_PP_EVAL_MAX_DEPTH + 1, UINT32_MAX };
    for (size_t i = 0; i < sizeof OVER / sizeof *OVER; ++i, counts.depths += 2) {
        REQUIRE(both(t.data, t.len, OVER[i]).status == SC_PP_EVAL_TOO_DEEP);
        REQUIRE(last.fault == (OVER[i] == 0 ? 0 : SC_PP_EVAL_MAX_DEPTH));
        REQUIRE(both(t.data + 1, t.len - 1, OVER[i]).status == (OVER[i] == 0 ? SC_PP_EVAL_TOO_DEEP : SC_PP_EVAL_OK));
    }
}

/* ==== Messages ==== */

const PpEvalError SELFHOST_PP_EVAL_ERRORS[SELFHOST_PP_EVAL_ERROR_COUNT] = {
    { "#if\n#endif\n", "expected an integer operand in preprocessing expression" },
    { "#if 1 +\n#endif\n", "Add the missing integer operand." },
    { "#if 1 + * 2\n#endif\n", "Replace this token with an integer operand." },
    { "#if 9223372036854775808\n#endif\n", "decimal integer literal exceeds the signed 64-bit range" },
    { "#if 1.5\n#endif\n", "floating-point operand in preprocessing integer expression" },
    { "#define HAS defined(X)\n#if HAS\n#endif\n", "'defined' requires a direct #if or #elif expression" },
    { "#if (1\n#endif\n", "expected ')' in preprocessing integer expression" },
    { "#if 1 ? 2\n#endif\n", "expected ':' in preprocessing integer expression" },
    { "#if 1 2\n#endif\n", "unexpected token in preprocessing integer expression" },
    { "#define BIG 9223372036854775807\n#if BIG + BIG\n#endif\n", "signed overflow in preprocessing integer expression" },
    { "#if 1 << 64\n#endif\n", "invalid shift count in preprocessing integer expression" },
    { "#if -1 << 1\n#endif\n", "left shift of a negative signed value" },
    { "#if 0\n#elif 1 / 0\n#endif\n", "division by zero in preprocessing integer expression" },
    { "#if 1 % 0\n#endif\n", "remainder by zero in preprocessing integer expression" },
    { "#if (-9223372036854775807 - 1) / -1\n#endif\n", "signed division overflows in preprocessing integer expression" },
    { "#if (-9223372036854775807 - 1) % -1\n#endif\n", "signed remainder requires a representable quotient" },
    { "const uint8_t x[] = {\n#embed \"none\" limit(1 / 0)\n};\n", "division by zero in preprocessing integer expression" },
    { "const uint8_t x[] = {\n#embed \"none\" limit(-1)\n};\n", "#embed limit must be nonnegative" },
};

PpEvalCounts selfhost_pp_eval_cases(FILE *queries, FILE *answers) {
    counts = (PpEvalCounts){};
    memset(seen, 0, sizeof seen);
    query_file = queries;
    answer_file = answers;
    run_cases();
    run_depths();
    query_file = answer_file = nullptr;
    run_chars();
    run_arithmetic(queries, answers);
    run_sequences();
    run_random(queries, answers);
    for (size_t i = 0; i < sizeof seen; ++i) counts.statuses += seen[i];
    REQUIRE(counts.statuses == sizeof seen);
    return counts;
}

/* Focused white-box + black-box structural invariant test for src/front/parse.c (P10):
 *  - Cursor & EOF-sentinel safety (empty vector, missing EOF, wrap-safe sc_peek_at)
 *  - Recursion depth budget (SC0011) and balanced recursion_depth across all grammar cycles
 *  - Strict token-index progress & transactional out_tu on adversarial/truncated streams
 *  - Enum signed 64-bit boundary & overflow guards (INT64_MIN, INT64_MAX + 1)
 *  - Unterminated attributes, lifetime lists, half-initialized node prevention, tag scopes
 *  - Full parser round-trip covering all major Safe C23 grammar productions
 */
#include "../src/front/parse_host.c"
#include "front/pp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void fail_at(const char *expr, int line) {
    fprintf(stderr, "FAIL [parse_wf_test:%d]: %s\n", line, expr);
    exit(1);
}

#define CHECK(cond) do { if (!(cond)) fail_at(#cond, __LINE__); } while (0)

typedef struct ParseRunResult {
    bool ok;
    bool recursion_exceeded;
    uint32_t error_count;
    uint32_t final_depth;
    size_t decl_count;
    char diag_text[1024];
} ParseRunResult;

static ParseRunResult parse_source_str(const char *src, uint32_t recursion_limit) {
    ParseRunResult res = {};
    ScArena arena = {};
    sc_arena_init(&arena, 16384);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 128);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    FILE *tf = tmpfile();
    CHECK(tf != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, tf);
    if (recursion_limit > 0) {
        diag.recursion_limit = recursion_limit;
    }

    ScFileId fid = sc_srcmgr_add_buffer(&srcmgr, "<parse-wf>", src, strlen(src));
    ScTokenVec toks = {};
    sc_tokvec_init(&toks);
    bool pp_ok = sc_preprocess_file(&arena, &srcmgr, &intern, &diag, fid, nullptr, &toks);
    CHECK(pp_ok);

    ScTranslationUnit tu = { .decls = (ScDecl **)0x1, .decl_count = 999 };
    res.ok = sc_parse(&arena, &intern, &diag, &toks, &tu);
    res.recursion_exceeded = diag.recursion_limit_exceeded;
    res.error_count = diag.error_count;
    res.final_depth = diag.recursion_depth;
    res.decl_count = tu.decl_count;

    if (!res.ok) {
        /* Transactional out_tu invariant: failure must publish an empty TU. */
        CHECK(tu.decls == nullptr);
        CHECK(tu.decl_count == 0);
    }
    /* Balanced recursion depth invariant on every exit path. */
    CHECK(diag.recursion_depth == 0);

    CHECK(fflush(tf) == 0 && fseek(tf, 0, SEEK_SET) == 0);
    size_t n = fread(res.diag_text, 1, sizeof(res.diag_text) - 1, tf);
    res.diag_text[n] = '\0';
    CHECK(fclose(tf) == 0);

    sc_tokvec_destroy(&toks);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    return res;
}

static void test_cursor_and_sentinel_safety(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 4096);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 64);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);

    /* 1. Empty token stream must fail deterministically with SC0110, never OOB. */
    {
        FILE *tf = tmpfile();
        CHECK(tf != nullptr);
        ScDiagEngine diag = {};
        sc_diag_init(&diag, &srcmgr, tf);
        ScTokenVec empty = {};
        ScTranslationUnit tu = { .decls = (ScDecl **)0x1, .decl_count = 7 };
        CHECK(!sc_parse(&arena, &intern, &diag, &empty, &tu));
        CHECK(tu.decls == nullptr && tu.decl_count == 0);
        CHECK(sc_diag_has_errors(&diag));
        CHECK(fflush(tf) == 0 && fseek(tf, 0, SEEK_SET) == 0);
        char buf[256] = {};
        size_t n = fread(buf, 1, sizeof(buf) - 1, tf);
        buf[n] = '\0';
        CHECK(fclose(tf) == 0);
        CHECK(strstr(buf, "SC0110") != nullptr);
    }

    /* 2. Non-empty token stream missing SC_TOK_EOF sentinel must fail cleanly (no stall). */
    {
        FILE *tf = tmpfile();
        CHECK(tf != nullptr);
        ScDiagEngine diag = {};
        sc_diag_init(&diag, &srcmgr, tf);
        ScTokenVec no_eof = {};
        sc_tokvec_init(&no_eof);
        sc_tokvec_push(&no_eof, (ScToken){ .kind = SC_TOK_KW_INT });
        sc_tokvec_push(&no_eof, (ScToken){ .kind = SC_TOK_IDENT, .sym = sc_intern(&intern, "x") });
        ScTranslationUnit tu = {};
        CHECK(!sc_parse(&arena, &intern, &diag, &no_eof, &tu));
        CHECK(tu.decls == nullptr && tu.decl_count == 0);
        CHECK(sc_diag_has_errors(&diag));
        CHECK(fflush(tf) == 0 && fseek(tf, 0, SEEK_SET) == 0);
        char buf[256] = {};
        size_t n = fread(buf, 1, sizeof(buf) - 1, tf);
        buf[n] = '\0';
        CHECK(fclose(tf) == 0);
        CHECK(strstr(buf, "SC0110") != nullptr);
        sc_tokvec_destroy(&no_eof);
    }

    /* 3. Wrap-safe sc_peek / sc_peek_at / sc_advance on empty & saturated cursors. */
    {
        ScParser empty_p = {};
        CHECK(sc_peek(&empty_p).kind == SC_TOK_EOF);
        CHECK(sc_peek_at(&empty_p, 0).kind == SC_TOK_EOF);
        CHECK(sc_peek_at(&empty_p, SIZE_MAX).kind == SC_TOK_EOF);
        CHECK(sc_advance(&empty_p).kind == SC_TOK_EOF);

        ScToken one[2] = {
            { .kind = SC_TOK_INT_LIT, .int_val = 9 },
            { .kind = SC_TOK_EOF },
        };
        ScParser p = { .toks = one, .len = 2, .pos = 0 };
        CHECK(sc_peek(&p).kind == SC_TOK_INT_LIT);
        CHECK(sc_peek_at(&p, 1).kind == SC_TOK_EOF);
        CHECK(sc_peek_at(&p, SIZE_MAX).kind == SC_TOK_EOF);
        CHECK(sc_peek_at(&p, SIZE_MAX - 1).kind == SC_TOK_EOF);
        CHECK(sc_advance(&p).kind == SC_TOK_INT_LIT);
        CHECK(p.pos == 1);
        CHECK(sc_advance(&p).kind == SC_TOK_EOF);
        CHECK(p.pos == 1);
    }

    /* 4. sc_parser_grow doubling helper. */
    {
        void *buf = nullptr;
        size_t cap = 0;
        sc_parser_grow(&buf, &cap, sizeof(uint64_t), 4);
        CHECK(buf != nullptr && cap == 4);
        sc_parser_grow(&buf, &cap, sizeof(uint64_t), 4);
        CHECK(buf != nullptr && cap == 8);
        free(buf);
    }

    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
}

static void build_nested(char *out, size_t cap, const char *prefix, const char *open,
                         const char *mid, const char *close, const char *suffix, size_t depth) {
    size_t pos = 0;
    pos += (size_t)snprintf(out + pos, cap - pos, "%s", prefix);
    for (size_t i = 0; i < depth; ++i) pos += (size_t)snprintf(out + pos, cap - pos, "%s", open);
    pos += (size_t)snprintf(out + pos, cap - pos, "%s", mid);
    for (size_t i = 0; i < depth; ++i) pos += (size_t)snprintf(out + pos, cap - pos, "%s", close);
    (void)snprintf(out + pos, cap - pos, "%s", suffix);
}

static void test_recursion_depth_budgets(void) {
    static const struct {
        const char *name;
        const char *prefix;
        const char *open;
        const char *mid;
        const char *close;
        const char *suffix;
    } cases[] = {
        { "parens",     "int f(void) { return ", "(", "0", ")", "; }\n" },
        { "unary",      "int f(void) { return ", "!", "0", "", "; }\n" },
        { "cast",       "int f(void) { return ", "(int)", "0", "", "; }\n" },
        { "ternary",    "int f(void) { return ", "1 ? 0 : ", "0", "", "; }\n" },
        { "assign",     "int f(int a) { return ", "a = ", "0", "", "; }\n" },
        { "init_list",  "int f(void) { auto x = ", "{", "0", "}", "; return 0; }\n" },
        { "generic",    "int f(void) { return ", "_Generic(0, int: ", "0", ")", "; }\n" },
        { "sizeof_exp", "int f(void) { return ", "sizeof ", "0", "", "; }\n" },
        { "typeof",     "", "typeof(", "int", ")", " f(void) { return 0; }\n" },
        { "func_ptr",   "typedef int (*F)(", "int (*)(", "int", ")", ");\n" },
        { "blocks",     "int f(void) ", "{", "return 0;", "}", "\n" },
        { "if_chain",   "int f(void) { ", "if (1) ", "return 0;", "", " }\n" },
        { "defer",      "int f(void) { ", "defer ", "{ }", "", " return 0; }\n" },
        { "labels",     "int f(void) { ", "L: ", "return 0;", "", " }\n" },
        { "arenas",     "int f(void) { ", "arena A { ", "return 0;", " }", " }\n" },
        { "switches",   "int f(int x) { ", "switch (x) { case 0: ", "return 0;", " }", " }\n" },
        { "calls",      "int f(int x) { return ", "f(", "0", ")", "; }\n" },
        { "subscripts", "int f(int a[4]) { return ", "a[", "0", " ]", "; }\n" },
    };

    char buf[16384];
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        /* Exceeds limit=16 cleanly with SC0011 and balanced depth == 0. */
        build_nested(buf, sizeof(buf), cases[i].prefix, cases[i].open, cases[i].mid,
                     cases[i].close, cases[i].suffix, 40);
        ParseRunResult r = parse_source_str(buf, 16);
        CHECK(!r.ok);
        CHECK(r.recursion_exceeded);
        CHECK(strstr(r.diag_text, "SC0011") != nullptr);
        CHECK(r.final_depth == 0);

        /* Shallow depth (4) succeeds within limit=32. */
        build_nested(buf, sizeof(buf), cases[i].prefix, cases[i].open, cases[i].mid,
                     cases[i].close, cases[i].suffix, 4);
        ParseRunResult ok_r = parse_source_str(buf, 32);
        if (!ok_r.ok) {
            fprintf(stderr, "Case '%s' failed: %s\nSource: %s\n", cases[i].name, ok_r.diag_text, buf);
        }
        CHECK(ok_r.ok);
        CHECK(!ok_r.recursion_exceeded);
        CHECK(ok_r.error_count == 0);
        CHECK(ok_r.final_depth == 0);
    }
}

static void test_adversarial_malformed_and_enum_bounds(void) {
    const struct { const char *src; const char *code; } bad_cases[] = {
        /* Unterminated attributes */
        { "[[sc::cell", "SC0110" },
        { "[[sc::drop(foo", "SC0110" },
        { "int main(void) { [[unknown", "SC0110" },
        { "struct S { [[sc::counted_by(n", "SC0110" },
        { "struct S { union { [[sc::when(A", "SC0110" },
        /* Lifetime parameter list errors & >16 bound */
        { "struct S<'a, > { int x; };", "SC0110" },
        { "struct S<'a { int x; };", "SC0110" },
        { "struct S<'a,'b,'c,'d,'e,'f,'g,'h,'i,'j,'k,'l,'m,'n,'o,'p,'q> { int x; };", "SC0110" },
        /* Half-initialized AST prevention (typeof, _Take, sc_bit_cast, parens) */
        { "typeof() x;", "SC0114" },
        { "typeof(int x;", "SC0110" },
        { "int f(void) { return _Take(); }", "SC0114" },
        { "int f(void) { return sc_bit_cast(int, ); }", "SC0114" },
        { "int f(void) { return (); }", "SC0114" },
        /* A comma must be followed by another argument or parameter */
        { "int f(int a); int g(void) { return f(0,); }", "SC0114" },
        { "int f(int a, int b); int g(void) { return f(0, 1,); }", "SC0114" },
        { "int f(int a,) { return a; }", "SC0112" },
        { "int f(int a, int b,);", "SC0112" },
        { "int f(int (*g)(int,));", "SC0112" },
        { "static_assert(1,);", "SC0110" },
        { "int f(void) { static_assert(1,); return 0; }", "SC0110" },
        { "static_assert(1, u8 \"x\");", "SC0110" },
        { "static_assert(1, \"a\" \"b\",);", "SC0110" },
        /* The standard attributes with a message */
        { "[[deprecated(\"x\",)]] int f(void);", "SC0110" },
        { "[[nodiscard(\"x\" 1)]] int f(void);", "SC0110" },
        { "[[deprecated()]] int f(void);", "SC0110" },
        { "[[maybe_unused, deprecated(1)]] int f(void);", "SC0110" },
        { "[[__nodiscard__(x)]] int f(void);", "SC0110" },
        { "[[deprecated(u8 \"x\")]] int f(void);", "SC0110" },
        { "[[deprecated(R\"(x)\")]] int f(void);", "SC0110" },
        { "[[deprecated(\"x\"", "SC0110" },
        /* The standard attributes without arguments, in each spelling */
        { "[[noreturn()]] void f(void);", "SC0110" },
        { "[[noreturn(1)]] void f(void);", "SC0110" },
        { "[[_Noreturn()]] void f(void);", "SC0110" },
        { "[[__noreturn__(1)]] void f(void);", "SC0110" },
        { "[[maybe_unused()]] int f(void);", "SC0110" },
        { "[[__maybe_unused__()]] int f(void);", "SC0110" },
        { "[[nodiscard, maybe_unused(1)]] int f(void);", "SC0110" },
        { "struct S { [[maybe_unused(\"x\")]] int a; };", "SC0110" },
        { "int f(void) { [[maybe_unused(1)]] int x = 0; return 0; }", "SC0110" },
        { "[[fallthrough()]] int f(void);", "SC0110" },
        { "[[__unsequenced__(1)]] int f(void);", "SC0110" },
        { "[[reproducible()]] int f(void);", "SC0110" },
        /* Enum signed 64-bit overflow / range errors */
        { "enum E { A = 9223372036854775807, B };", "SC0128" },
        { "enum E { A = 9223372036854775808 };", "SC0128" },
        { "enum E { A = -9223372036854775809 };", "SC0128" },
        { "enum E { A = foo };", "SC0128" },
        /* Malformed statements / switch / records / declarators */
        { "int f(int x) { switch (x) { return 0; } }", "SC0125" },
        { "int f(int x) { switch (x) { case 0: [[fallthrough]]; } }", "SC0124" },
        { "struct S { int; };", "SC0119" },
        { "typedef struct { int x; };", "SC0120" },
        { "[[sc::packed]] int g;", "SC0245" },
        { "int f(void) { int x = _Generic(1, ); return x; }", "SC0112" },
        { "int _sc_reserved(void) { return 0; }", "SC0240" },
        { "__unsafe int f(void) { return 0; }", "SC0241" },
    };

    for (size_t i = 0; i < sizeof(bad_cases) / sizeof(bad_cases[0]); ++i) {
        ParseRunResult r = parse_source_str(bad_cases[i].src, 128);
        CHECK(!r.ok);
        CHECK(r.error_count > 0);
        CHECK(r.decl_count == 0);
        CHECK(strstr(r.diag_text, bad_cases[i].code) != nullptr);
    }

    /* Lists that may end in a comma, and calls and parameters without one. */
    CHECK(parse_source_str("enum E { A, B, }; int f(int a, int (*g)(int)); int h(void);\n"
                           "int k(void) { int v[2] = { 0, 1, }; return f(v[0], nullptr) + h(); }\n", 128).ok);
    CHECK(parse_source_str("static_assert(1, \"m\"); static_assert(1); [[deprecated, nodiscard(\"a\" \"b\"), ]] int f(void);\n"
                           "[[vendor::deprecated(1,), other(deprecated(1,), 2,)]] int g(void);\n", 128).ok);
    CHECK(parse_source_str("[[noreturn]] void f(void); [[_Noreturn, __noreturn__]] void g(void); [[__maybe_unused__, ]] int h(void);\n"
                           "[[vendor::noreturn(1), vendor::maybe_unused(), other(noreturn(1), maybe_unused()), noreturns(1), ____()]] void k(void);\n", 128).ok);
    CHECK(parse_source_str("[[deprecated(u8\"x\")]] int f(void); [[nodiscard(L\"x\" \"y\"), deprecated(U\"x\")]] int g(void);\n"
                           "static_assert(1, u8\"a\" \"b\"); int h(void) { static_assert(1, \"a\" \"b\"); return 0; }\n", 128).ok);

    /* Valid INT64_MIN and INT64_MAX (without subsequent implicit enumerator) must succeed cleanly. */
    ParseRunResult enum_ok = parse_source_str(
        "enum Bounds { LO = -9223372036854775808, NEXT, HI = 9223372036854775807 };\n", 128);
    CHECK(enum_ok.ok);
    CHECK(enum_ok.error_count == 0);
    CHECK(enum_ok.decl_count == 1);
}

static void test_prefix_truncation_and_roundtrip(void) {
    const char *full_src =
        "static_assert(1, \"ok\");\n"
        "enum Tag : uint8_t { TAG_A = -1, TAG_B = 2 };\n"
        "typedef struct { int32_t x; int32_t y; } Point;\n"
        "struct Ref<'a> { const int32_t *'a ptr; };\n"
        "[[sc::tagged_by(tag)]] struct Val {\n"
        "    enum Tag tag;\n"
        "    union {\n"
        "        [[sc::when(TAG_A)]] int32_t a;\n"
        "        [[sc::when(TAG_B)]] double b;\n"
        "    };\n"
        "};\n"
        "int32_t helper(int32_t (*cb)(int32_t), const int32_t[_Slice] s) {\n"
        "    struct Opaque;\n"
        "    arena A {\n"
        "        int32_t *p = arena_alloc(A, int32_t);\n"
        "        *p = cb(s[0]);\n"
        "        arena reset A;\n"
        "        arena free A;\n"
        "    }\n"
        "    defer { (void)0; }\n"
        "    int32_t r = _Generic(s[0], int32_t: 1, default: 2);\n"
        "    typeof(r) copy = sc_bit_cast(int32_t, r);\n"
        "    switch (copy) {\n"
        "        case 1:\n"
        "            [[fallthrough]];\n"
        "        default:\n"
        "            break;\n"
        "    }\n"
        "    Point pt = { .x = 1, .y = 2 };\n"
        "    for (int32_t i = 0; i < 2; ++i) { pt.x += i; }\n"
        "    do { pt.y--; } while (pt.y > 0);\n"
        "    return pt.x + copy;\n"
        "}\n";

    /* Full round-trip parse must succeed with exact declaration count
     * (6 top-level decls + 1 hoisted local forward tag `struct Opaque;`). */
    ParseRunResult full = parse_source_str(full_src, 128);
    CHECK(full.ok);
    CHECK(full.error_count == 0);
    CHECK(full.decl_count == 7);

    /* Tokenize once and test EVERY truncated prefix [0..k) + EOF:
     * guarantees zero hangs, zero OOB, balanced recursion_depth, and clean failure TU. */
    ScArena lex_arena = {};
    sc_arena_init(&lex_arena, 16384);
    ScInterner lex_intern = {};
    sc_intern_init(&lex_intern, &lex_arena, 128);
    ScSourceManager lex_srcmgr = {};
    sc_srcmgr_init(&lex_srcmgr);
    ScDiagEngine lex_diag = {};
    sc_diag_init(&lex_diag, &lex_srcmgr, nullptr);
    ScFileId fid = sc_srcmgr_add_buffer(&lex_srcmgr, "<prefix-test>", full_src, strlen(full_src));
    ScTokenVec full_toks = {};
    sc_tokvec_init(&full_toks);
    CHECK(sc_preprocess_file(&lex_arena, &lex_srcmgr, &lex_intern, &lex_diag, fid, nullptr, &full_toks));
    CHECK(full_toks.len > 50);

    FILE *sink = tmpfile();
    CHECK(sink != nullptr);
    for (size_t k = 0; k < full_toks.len; ++k) {
        ScTokenVec prefix = {};
        sc_tokvec_init(&prefix);
        for (size_t j = 0; j < k; ++j) {
            sc_tokvec_push(&prefix, full_toks.data[j]);
        }
        sc_tokvec_push(&prefix, full_toks.data[full_toks.len - 1]); /* EOF sentinel */

        ScArena pa = {};
        sc_arena_init(&pa, 8192);
        ScDiagEngine pd = {};
        sc_diag_init(&pd, &lex_srcmgr, sink);
        ScTranslationUnit tu = {};
        bool ok = sc_parse(&pa, &lex_intern, &pd, &prefix, &tu);
        CHECK(pd.recursion_depth == 0);
        if (!ok) {
            CHECK(sc_diag_has_errors(&pd));
            CHECK(tu.decls == nullptr && tu.decl_count == 0);
        }
        sc_arena_destroy(&pa);
        sc_tokvec_destroy(&prefix);
    }
    CHECK(fclose(sink) == 0);

    sc_tokvec_destroy(&full_toks);
    sc_srcmgr_destroy(&lex_srcmgr);
    sc_intern_destroy(&lex_intern);
    sc_arena_destroy(&lex_arena);
}

/* The lexer joins the brackets that close two subscripts into the `]]` of an
 * attribute list. Each may close one level, and none may be left over. */
static void test_nested_subscripts(void) {
    static const char *const accepted[] = {
        "int f(void) { return a[b[0]]; }\n",
        "int f(void) { return a[b[c[0]]]; }\n",
        "int f(void) { return a[b[c[d[0]]]]; }\n",
        "int f(void) { return a[b[c[d[e[0]]]]][0]; }\n",
        "int f(void) { return a[b[0]][c[d[0]]]; }\n",
        "int f(void) { return a[b[0]..c[1]].len; }\n",
        "int f(void) { return a[f(b[0])] + a[(b[0])]; }\n",
        "int f(void) { return a[ b[ 0 ] ]; }\n",
        "int a[sizeof(int[2])];\nint f(int p[N[0]]) { return 0; }\n",
        "int f(void) { return a[sizeof(int[_Slice])] + a[b[0].c[1]]; }\n",
        "[[nodiscard]] int f(void) { [[maybe_unused]] int x = a[b[0]]; return x; }\n",
        "[[deprecated(\"a[b[0]]\")]] int f(void) { return 0; }\n",
    };
    for (size_t i = 0; i < sizeof accepted / sizeof *accepted; ++i) {
        ParseRunResult r = parse_source_str(accepted[i], 128);
        CHECK(r.ok && r.error_count == 0);
    }
    static const char *const rejected[] = {
        "int f(void) { return a[b[0]; }\n",
        "int f(void) { return a[0]]; }\n",
        "int f(void) { return a[b[0]]]; }\n",
        "int f(void) { return a[(b[0]]); }\n",
        "int f(void) { return a[f(b[0]]); }\n",
        "int f(void) { return a[[0]]; }\n",
        "int f(void) { int x[2]]; return 0; }\n",
        "[[nodiscard] int f(void) { return 0; }\n",
        "[[nodiscard] ] int f(void) { return 0; }\n",
        "[[nodiscard]]] int f(void) { return 0; }\n",
    };
    for (size_t i = 0; i < sizeof rejected / sizeof *rejected; ++i) {
        ParseRunResult r = parse_source_str(rejected[i], 128);
        CHECK(!r.ok && r.error_count > 0);
    }
}

/* A parser at the first token of a text, for calls of its parts. */
typedef struct Part {
    ScArena arena;
    ScInterner names;
    ScSourceManager sources;
    ScDiagEngine diag;
    ScTokenVec tokens;
    ScParser parser;
    FILE *errors;
} Part;

static void begin_part(Part *w, const char *text) {
    *w = (Part){ .errors = tmpfile() };
    CHECK(w->errors != nullptr);
    sc_arena_init(&w->arena, 4096);
    sc_intern_init(&w->names, &w->arena, 64);
    sc_srcmgr_init(&w->sources);
    sc_diag_init(&w->diag, &w->sources, w->errors);
    const ScFileId file = sc_srcmgr_add_buffer(&w->sources, "<part>", text, strlen(text));
    CHECK(sc_lex_file(&w->sources, &w->names, &w->diag, file, &w->tokens));
    w->parser = (ScParser){ .arena = &w->arena, .intern = &w->names, .diag = &w->diag, .toks = w->tokens.data, .len = w->tokens.len };
}

static void end_part(Part *w) {
    CHECK(fclose(w->errors) == 0);
    sc_tokvec_destroy(&w->tokens);
    sc_srcmgr_destroy(&w->sources);
    sc_intern_destroy(&w->names);
    sc_arena_destroy(&w->arena);
}

/* Each half of a joined `]]` has the bytes of its own bracket, in either spelling. */
static void test_joined_bracket_spans(void) {
    static const struct { const char *text; uint32_t first, second; } CASES[] = {
        { "]]", 1, 1 }, { ":>]", 2, 1 }, { "]:>", 1, 2 }, { ":>:>", 2, 2 },
        { "]\\\n]", 1, 3 }, { ":\\\n>]", 4, 1 }, /* A line splice before the second half is in its span. */
    };
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) {
        Part w;
        begin_part(&w, CASES[i].text);
        ScSpan first = {}, second = {};
        CHECK(sc_expect_rbracket(&w.parser, &first, "") && w.parser.pos == 0);
        CHECK(sc_expect_rbracket(&w.parser, &second, "") && sc_peek(&w.parser).kind == SC_TOK_EOF);
        CHECK(first.offset == 0 && first.len == CASES[i].first);
        CHECK(second.offset == first.len && second.len == CASES[i].second);
        end_part(&w);
    }
    /* From a macro of one letter, both halves have the span of the call. */
    Part w;
    begin_part(&w, "M ]]");
    w.tokens.data[1].span = w.tokens.data[0].span;
    w.parser.pos = 1;
    for (size_t half = 0; half < 2; ++half) {
        ScSpan span = {};
        CHECK(sc_expect_rbracket(&w.parser, &span, ""));
        CHECK(span.offset == 0 && span.len == 1);
    }
    end_part(&w);
}

/* Adjacent strings are one message, with or without encoding prefixes. */
static void test_messages(void) {
    static const struct { const char *text, *message; } CASES[] = {
        { "\"a\")", "a" }, { "\"a\" \"\" \"bc\")", "abc" }, { "u8\"a\" \"b\")", "ab" }, { "\"a\" L\"b\")", "ab" }, { "u\"a\" u\"b\")", "ab" }, { "U\"\")", "" },
        { "u8\\\n\"a\")", "a" }, { "\"a\" u8 \"b\")", "a" }, { "u8 \"a\")", nullptr }, { "R\"(a)\")", nullptr }, { "u8)", nullptr }, { ")", nullptr },
    };
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) {
        Part w;
        begin_part(&w, CASES[i].text);
        ScSymId message = SC_SYM_NONE;
        const bool ok = sc_parse_message(&w.parser, &message, "expected a string");
        CHECK(ok == (CASES[i].message != nullptr) && w.diag.error_count == !ok);
        CHECK(!ok || strcmp(sc_intern_str(&w.names, message), CASES[i].message) == 0);
        end_part(&w);
    }
}

int main(void) {
    test_cursor_and_sentinel_safety();
    test_recursion_depth_budgets();
    test_adversarial_malformed_and_enum_bounds();
    test_prefix_truncation_and_roundtrip();
    test_nested_subscripts();
    test_joined_bracket_spans();
    test_messages();
    puts("PASS [parse_wf_test] cursor bounds, recursion budgets, strict progress, transactional TU, enum bounds, roundtrip");
    return 0;
}

/* See selfhost_pp.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_pp.h"
#include "front/pp.h"
#include "front/pp_eval.h"
#include "front/pp_expand.h"
#include "pp_sc.h"
#include "test_process.h"

#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define sc_preprocess_file stage0_preprocess_file
#include "front/pp.c"
#undef sc_preprocess_file

typedef bool (*PpRunFn)(ScArena *arena, ScSourceManager *srcmgr, ScInterner *intern,
                        ScDiagEngine *diag, ScFileId root_file, const ScPpOptions *opts,
                        ScTokenVec *out_tokens);

typedef struct PpOutcome {
    bool ok;
    uint32_t error_count;
    uint32_t warning_count;
    bool recursion_limit_exceeded;
    uint32_t recursion_depth;
    char *diag_bytes;
    size_t diag_len;
    ScTokenVec tokens;
    ScArena arena;
    ScSourceManager srcmgr;
    ScInterner intern;
} PpOutcome;

static void outcome_free(PpOutcome *o) {
    free(o->diag_bytes);
    sc_tokvec_destroy(&o->tokens);
    sc_srcmgr_destroy(&o->srcmgr);
    sc_intern_destroy(&o->intern);
    sc_arena_destroy(&o->arena);
}

typedef struct RunConfig {
    const char *path;
    const char *src;
    size_t src_len;
    bool from_file;
    const ScPpOptions *opts;
    uint32_t recursion_limit;
    bool preset_exceeded;
    bool force_stack_floor;
} RunConfig;

static void run_pp(PpRunFn fn, const RunConfig *cfg, PpOutcome *o) {
    *o = (PpOutcome){};
    sc_arena_init(&o->arena, 16384);
    sc_srcmgr_init(&o->srcmgr);
    sc_intern_init(&o->intern, &o->arena, 128);
    sc_tokvec_init(&o->tokens);

    FILE *fp = open_memstream(&o->diag_bytes, &o->diag_len);
    REQUIRE(fp != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &o->srcmgr, fp);
    if (cfg->recursion_limit != 0) diag.recursion_limit = cfg->recursion_limit;
    if (cfg->preset_exceeded) diag.recursion_limit_exceeded = true;
#ifdef __linux__
    if (cfg->force_stack_floor) diag.recursion_stack_floor = (uintptr_t)__builtin_frame_address(0) + 64;
#endif

    ScFileId root = cfg->from_file
                        ? sc_srcmgr_load_file(&o->srcmgr, cfg->path)
                        : sc_srcmgr_add_buffer(&o->srcmgr, cfg->path, cfg->src, cfg->src_len);
    REQUIRE(root != SC_FILE_NONE);
    o->ok = fn(&o->arena, &o->srcmgr, &o->intern, &diag, root, cfg->opts, &o->tokens);
    REQUIRE(fclose(fp) == 0);
    o->error_count = diag.error_count;
    o->warning_count = diag.warning_count;
    o->recursion_limit_exceeded = diag.recursion_limit_exceeded;
    o->recursion_depth = diag.recursion_depth;
}

static bool same_token(const ScInterner *ia, const ScToken *a, const ScInterner *ib, const ScToken *b) {
    if (a->kind != b->kind) return false;
    if (a->span.file_id != b->span.file_id || a->span.offset != b->span.offset ||
        a->span.len != b->span.len || a->span.macro_origin != b->span.macro_origin) return false;
    if (a->at_bol != b->at_bol || a->has_leading_space != b->has_leading_space) return false;
    if (a->kind == SC_TOK_IDENT || a->kind == SC_TOK_LIFETIME || a->kind == SC_TOK_STR_LIT) {
        const char *sa = sc_intern_str(ia, a->sym);
        const char *sb = sc_intern_str(ib, b->sym);
        if (strcmp(sa, sb) != 0) return false;
        if (a->str_inexact != b->str_inexact) return false;
    } else if (a->kind == SC_TOK_INT_LIT || a->kind == SC_TOK_CHAR_LIT) {
        if (a->int_val != b->int_val || a->int_is_unsigned != b->int_is_unsigned ||
            a->int_is_decimal != b->int_is_decimal || a->int_long_count != b->int_long_count) return false;
    } else if (a->kind == SC_TOK_FLOAT_LIT) {
        if (a->float_is_f32 != b->float_is_f32) return false;
        if (isnan(a->float_val) != isnan(b->float_val)) return false;
        if (!isnan(a->float_val) && a->float_val != b->float_val) return false;
    }
    return true;
}

static bool same_outcome(const PpOutcome *a, const PpOutcome *b) {
    if (a->ok != b->ok) return false;
    if (a->error_count != b->error_count || a->warning_count != b->warning_count) return false;
    if (a->recursion_limit_exceeded != b->recursion_limit_exceeded) return false;
    if (a->recursion_depth != b->recursion_depth) return false;
    if (a->diag_len != b->diag_len || (a->diag_len != 0 && memcmp(a->diag_bytes, b->diag_bytes, a->diag_len) != 0)) {
        return false;
    }
    if (a->tokens.len != b->tokens.len) return false;
    for (size_t i = 0; i < a->tokens.len; ++i) {
        if (!same_token(&a->intern, &a->tokens.data[i], &b->intern, &b->tokens.data[i])) return false;
    }
    return true;
}

static size_t check_one(PpRunFn a, PpRunFn b, const RunConfig *cfg, bool expect_ok,
                        const char *expect_diag, size_t *total) {
    PpOutcome oa, ob;
    run_pp(a, cfg, &oa);
    run_pp(b, cfg, &ob);
    bool match = same_outcome(&oa, &ob);
    if (expect_ok && !oa.ok) match = false;
    if (!expect_ok && oa.ok) match = false;
    if (expect_diag != nullptr && strstr(oa.diag_bytes, expect_diag) == nullptr) match = false;
    if (!match && a == stage0_preprocess_file && b == sc_preprocess_file) {
        fprintf(stderr, "pp mismatch case #%zu (%s): ok=(%d,%d expect %d) toks=(%zu,%zu) diag_a=[%s] diag_b=[%s]\n",
                *total, cfg->path, oa.ok, ob.ok, expect_ok, oa.tokens.len, ob.tokens.len,
                oa.diag_bytes ? oa.diag_bytes : "", ob.diag_bytes ? ob.diag_bytes : "");
    }
    outcome_free(&oa);
    outcome_free(&ob);
    ++*total;
    return match ? 0 : 1;
}

static size_t check_src(PpRunFn a, PpRunFn b, const char *path, const char *src,
                        const ScPpOptions *opts, bool expect_ok, const char *expect_diag, size_t *total) {
    const RunConfig cfg = { .path = path, .src = src, .src_len = strlen(src), .opts = opts };
    return check_one(a, b, &cfg, expect_ok, expect_diag, total);
}

static void write_bytes(const char *path, const void *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    REQUIRE(fp != nullptr);
    if (len > 0) REQUIRE(fwrite(data, 1, len, fp) == len);
    REQUIRE(fclose(fp) == 0);
}

static void write_text(const char *path, const char *text) {
    write_bytes(path, text, strlen(text));
}

static void mk_dir(const char *path) {
    (void)mkdir(path, 0755);
}

/* Sets up temporary fixtures inside work_dir/pp_qual and returns the root path. */
typedef struct PpFixtures {
    char root[512];
    char cur_dir[544];
    char tu_dir[544];
    char inc_dir[544];
    char direct_file[560];
    char depth_ok[560];
    char depth_bad[560];
    char cycle_file[560];
    char embed_bin[560];
    char embed_dir[544];
} PpFixtures;

static void build_fixtures(PpFixtures *f, const char *work_dir) {
    int n = snprintf(f->root, sizeof f->root, "%s/pp_qual", work_dir);
    REQUIRE(n > 0 && (size_t)n < sizeof f->root);
    mk_dir(f->root);
    snprintf(f->cur_dir, sizeof f->cur_dir, "%s/cur", f->root);
    snprintf(f->tu_dir, sizeof f->tu_dir, "%s/tu", f->root);
    snprintf(f->inc_dir, sizeof f->inc_dir, "%s/inc", f->root);
    snprintf(f->embed_dir, sizeof f->embed_dir, "%s/adir", f->root);
    mk_dir(f->cur_dir);
    mk_dir(f->tu_dir);
    mk_dir(f->inc_dir);
    mk_dir(f->embed_dir);

    char sub[580];
    snprintf(sub, sizeof sub, "%s/sub", f->inc_dir);
    mk_dir(sub);

    /* 4-tier search fixtures */
    snprintf(sub, sizeof sub, "%s/tier.h", f->cur_dir);
    write_text(sub, "101\n");
    snprintf(sub, sizeof sub, "%s/tier.h", f->tu_dir);
    write_text(sub, "102\n");
    snprintf(sub, sizeof sub, "%s/tier.h", f->inc_dir);
    write_text(sub, "103\n");

    snprintf(sub, sizeof sub, "%s/only_tu.h", f->tu_dir);
    write_text(sub, "202\n");
    snprintf(sub, sizeof sub, "%s/only_tu.h", f->inc_dir);
    write_text(sub, "203\n");

    snprintf(sub, sizeof sub, "%s/only_inc.h", f->inc_dir);
    write_text(sub, "303\n");
    snprintf(sub, sizeof sub, "%s/sub/nested.h", f->inc_dir);
    write_text(sub, "304\n");
    snprintf(sub, sizeof sub, "%s/a:", f->inc_dir);
    write_text(sub, "305\n");
    snprintf(sub, sizeof sub, "%s/:a", f->inc_dir);
    write_text(sub, "306\n");

    snprintf(f->direct_file, sizeof f->direct_file, "%s/direct.h", f->root);
    write_text(f->direct_file, "404\n");

    /* User-file shadowing of curated headers (except safec23.h) */
    snprintf(sub, sizeof sub, "%s/assert.h", f->cur_dir);
    write_text(sub, "707\n");
    snprintf(sub, sizeof sub, "%s/safec23.h", f->cur_dir);
    write_text(sub, "808\n");

    /* Depth 64 pass & depth 65 fail include chains */
    char chain_dir[560];
    snprintf(chain_dir, sizeof chain_dir, "%s/chain", f->root);
    mk_dir(chain_dir);
    for (uint32_t d = 0; d < 65; ++d) {
        char buf[64];
        snprintf(sub, sizeof sub, "%s/ok_%u.h", chain_dir, d);
        if (d + 1 < 64) snprintf(buf, sizeof buf, "#include \"ok_%u.h\"\n", d + 1);
        else snprintf(buf, sizeof buf, "64\n");
        if (d < 64) write_text(sub, buf);

        snprintf(sub, sizeof sub, "%s/bad_%u.h", chain_dir, d);
        if (d < 64) snprintf(buf, sizeof buf, "#include \"bad_%u.h\"\n", d + 1);
        else snprintf(buf, sizeof buf, "65\n");
        write_text(sub, buf);
    }
    snprintf(f->depth_ok, sizeof f->depth_ok, "%s/ok_0.h", chain_dir);
    snprintf(f->depth_bad, sizeof f->depth_bad, "%s/bad_0.h", chain_dir);

    snprintf(f->cycle_file, sizeof f->cycle_file, "%s/cycle.h", chain_dir);
    write_text(f->cycle_file, "#include \"cycle.h\"\n");

    /* Binary #embed fixture with 0x00, 0x01, 0x7f, 0x80, 0xff */
    static const uint8_t BIN[6] = { 0x00, 0x01, 0x41, 0x7f, 0x80, 0xff };
    snprintf(f->embed_bin, sizeof f->embed_bin, "%s/data.bin", f->inc_dir);
    write_bytes(f->embed_bin, BIN, sizeof BIN);
}

/* Compares two PpRunFn implementations across all 7 preprocessor edge-case families. */
static size_t compare_pp(const PpFixtures *f, PpRunFn a, PpRunFn b, size_t *total) {
    size_t failed = 0;

    /* ==== Family 1: Conditional nesting/skipping ==== */
    {
        char deep64[2048] = {}, deep65[2048] = {};
        size_t o64 = 0, o65 = 0;
        for (uint32_t d = 0; d < 64; ++d) o64 += (size_t)snprintf(deep64 + o64, sizeof deep64 - o64, "#if 1\n");
        o64 += (size_t)snprintf(deep64 + o64, sizeof deep64 - o64, "64\n");
        for (uint32_t d = 0; d < 64; ++d) o64 += (size_t)snprintf(deep64 + o64, sizeof deep64 - o64, "#endif\n");

        for (uint32_t d = 0; d < 65; ++d) o65 += (size_t)snprintf(deep65 + o65, sizeof deep65 - o65, "#ifdef X\n");
        for (uint32_t d = 0; d < 65; ++d) o65 += (size_t)snprintf(deep65 + o65, sizeof deep65 - o65, "#endif\n");

        failed += check_src(a, b, "c1.sc", deep64, nullptr, true, nullptr, total);
        failed += check_src(a, b, "c2.sc", deep65, nullptr, false, "SC0021", total);

        static const struct { const char *src; bool ok; const char *code; } COND_CASES[] = {
            { "#elif 1\n", false, "SC0022" },
            { "#else\n", false, "SC0022" },
            { "#if 1\n#else\n#else\n#endif\n", false, "SC0022" },
            { "#if 0\n#else\n#elif 1\n#endif\n", false, "SC0022" },
            { "#if 1\n#else junk\n#endif\n", false, "SC0029" },
            { "#if 1\n#endif junk\n", false, "SC0029" },
            { "#endif\n", false, "SC0023" },
            { "#if 1\nint x;\n", false, "SC0026" },
            { "#ifndef NOPE\nint x;\n", false, "SC0026" },
            { "#if 0\n#error ignored\n#bogus_inactive\n#ifdef\n#endif\n#if (1/0)\n#endif\n#elif 1\n11\n#elif (1/0)\n22\n#else\n33\n#endif\n", true, nullptr },
        };
        for (size_t i = 0; i < sizeof COND_CASES / sizeof *COND_CASES; ++i) {
            failed += check_src(a, b, "cond.sc", COND_CASES[i].src, nullptr,
                                COND_CASES[i].ok, COND_CASES[i].code, total);
        }
    }

    /* ==== Family 2: C23 #elifdef / #elifndef arity & !available short-circuiting ==== */
    {
        static const struct { const char *src; bool ok; const char *code; } ELIFDEF_CASES[] = {
            { "#define A\n#if 0\n1\n#elifdef A\n2\n#else\n3\n#endif\n", true, nullptr },
            { "#if 0\n1\n#elifndef A\n2\n#else\n3\n#endif\n", true, nullptr },
            { "#define A\n#if 0\n1\n#elifndef A\n2\n#elifdef A\n3\n#endif\n", true, nullptr },
            { "#if 1\n1\n#elifdef\n#elifndef 1 2 3\n#endif\n", true, nullptr },
            { "#if 0\n#if 0\n#elifdef\n#elifndef 99\n#endif\n#endif\n", true, nullptr },
            { "#elifdef A\n", false, "SC0022" },
            { "#elifndef A\n", false, "SC0022" },
            { "#if 0\n#else\n#elifdef A\n#endif\n", false, "SC0022" },
            { "#if 0\n#elifdef\n#endif\n", false, "SC0029" },
            { "#if 0\n#elifdef A B\n#endif\n", false, "SC0029" },
            { "#if 0\n#elifndef 42\n#endif\n", false, "SC0029" },
        };
        for (size_t i = 0; i < sizeof ELIFDEF_CASES / sizeof *ELIFDEF_CASES; ++i) {
            failed += check_src(a, b, "elifdef.sc", ELIFDEF_CASES[i].src, nullptr,
                                ELIFDEF_CASES[i].ok, ELIFDEF_CASES[i].code, total);
        }
    }

    /* ==== Family 3: #define / #undef SC0029 validation & defined operator ==== */
    {
        static const struct { const char *src; bool ok; const char *code; } MACRO_CASES[] = {
            { "#define\n", false, "SC0029" },
            { "#define 123 1\n", false, "SC0029" },
            { "#define defined 1\n", false, "SC0029" },
            { "#define __VA_ARGS__ 1\n", false, "SC0029" },
            { "#define __VA_OPT__(x) x\n", false, "SC0029" },
            { "#undef defined\n", false, "SC0029" },
            { "#undef __VA_ARGS__\n", false, "SC0029" },
            { "#undef __VA_OPT__\n", false, "SC0029" },
            { "#undef\n", false, "SC0029" },
            { "#undef A B\n", false, "SC0029" },
            { "#define OBJ (x) x\nOBJ\n", true, nullptr },
            { "#define FN(x) x\nFN(42)\n", true, nullptr },
            { "#define DUP(a, a) a\n", false, "SC0029" },
            { "#define BADP(__VA_ARGS__) 1\n", false, "SC0029" },
            { "#define BADP2(__VA_OPT__) 1\n", false, "SC0029" },
            { "#define BADP3(1) 1\n", false, "SC0029" },
            { "#define UNCL(a, b 1\n", false, "SC0029" },
            { "#define VARONLY(...) __VA_ARGS__\nVARONLY(1, 2)\n", true, nullptr },
            { "#define BADVAR(..., a) a\n", false, "SC0029" },
            { "#define LEAD_P(a) ## a\n", false, "SC0029" },
            { "#define TRAIL_P(a) a ##\n", false, "SC0029" },
            { "#define OPT_LEAD(...) __VA_OPT__(## 1)\n", false, "SC0029" },
            { "#define OPT_TRAIL(...) __VA_OPT__(1 ##)\n", false, "SC0029" },
            { "#define OPT_EMPTY(...) __VA_OPT__()\nOPT_EMPTY(1)\n", true, nullptr },
            { "#define NONVAR_A __VA_ARGS__\n", false, "SC0029" },
            { "#define NONVAR_O(x) __VA_OPT__(x)\n", false, "SC0029" },
            { "#define HASH_BAD(x) #y\n", false, "SC0029" },
            { "#define HASH_END(x) #\n", false, "SC0029" },
            { "#define HASH_VA(...) #__VA_ARGS__ #__VA_OPT__(ok)\nHASH_VA(1)\n", true, nullptr },
            { "#define NEST_OPT(...) __VA_OPT__(__VA_OPT__(1))\n", false, "SC0029" },
            { "#define NOLP_OPT(...) __VA_OPT__ 1\n", false, "SC0029" },
            { "#define UNTERM_OPT(...) __VA_OPT__(1\n", false, "SC0029" },
            { "#define auto 77\nauto\n#undef auto\nauto\n", true, nullptr },
            { "#define D defined\n#if D(X)\n1\n#endif\n", false, "SC0029" },
            { "#define K 1\n#if defined K && defined(K) && !defined(NOPE)\n9\n#endif\n", true, nullptr },
            { "#if defined\n1\n#endif\n", false, "SC0029" },
            { "#if defined()\n1\n#endif\n", false, "SC0029" },
            { "#if defined(K\n1\n#endif\n", false, "SC0029" },
            { "#if defined(K + 1)\n1\n#endif\n", false, "SC0029" },
            { "#if defined 99\n1\n#endif\n", false, "SC0029" },
        };
        for (size_t i = 0; i < sizeof MACRO_CASES / sizeof *MACRO_CASES; ++i) {
            failed += check_src(a, b, "macro.sc", MACRO_CASES[i].src, nullptr,
                                MACRO_CASES[i].ok, MACRO_CASES[i].code, total);
        }
    }

    /* ==== Family 4: Recursion, work budget, exceeded short-circuit, stack floor, 1 MiB/64 MiB cap ==== */
    {
        static_assert(SC_PP_MAX_GENERATED_SPELLING == 1048576);
        static_assert(SC_PP_MAX_GENERATED_TOTAL == 67108864);

        const char *deep_if = "#if ((((((((((1))))))))))\n1\n#endif\n";
        RunConfig cfg_ok = { .path = "rec.sc", .src = deep_if, .src_len = strlen(deep_if), .recursion_limit = 32 };
        failed += check_one(a, b, &cfg_ok, true, nullptr, total);

        RunConfig cfg_deep = { .path = "rec.sc", .src = deep_if, .src_len = strlen(deep_if), .recursion_limit = 4 };
        failed += check_one(a, b, &cfg_deep, false, "SC0011", total);

        /* Pre-set recursion_limit_exceeded short-circuits #if silently. */
        const char *exc_src = "#if 1\n1\n#endif\n";
        RunConfig cfg_exc = { .path = "rec.sc", .src = exc_src, .src_len = strlen(exc_src), .preset_exceeded = true };
        failed += check_one(a, b, &cfg_exc, false, nullptr, total);

#ifdef __linux__
        /* Synthetic stack floor probe triggers SC0011 identically. */
        const char *stack_src = "#if 1 + 2\n1\n#endif\n";
        RunConfig cfg_stack = { .path = "rec.sc", .src = stack_src, .src_len = strlen(stack_src), .force_stack_floor = true };
        failed += check_one(a, b, &cfg_stack, false, "SC0011", total);
#endif

        /* Work budget exhaustion (SC_PP_MAX_EXPANSION_WORK = 1,000,000). */
        const char *bomb =
            "#define A x x x x x x x x x x\n"
            "#define B A A A A A A A A A A\n"
            "#define C B B B B B B B B B B\n"
            "#define D C C C C C C C C C C\n"
            "#define E D D D D D D D D D D\n"
            "#define F E E E E E E E E E E\n"
            "F F\n";
        failed += check_src(a, b, "bomb.sc", bomb, nullptr, false, "SC0029", total);

        /* 1 MiB generated spelling cap preservation through pp_expand_host. */
        const char *big_paste =
            "#define P(a, b) a##b\n"
            "#define X(a, b) P(a, b)\n"
            "#define S0 aaaaaaaaaaaaaaaa\n"
            "#define S1 X(S0, S0)\n"
            "#define S2 X(S1, S1)\n"
            "#define S3 X(S2, S2)\n"
            "#define S4 X(S3, S3)\n"
            "#define S5 X(S4, S4)\n"
            "#define S6 X(S5, S5)\n"
            "#define S7 X(S6, S6)\n"
            "#define S8 X(S7, S7)\n"
            "#define S9 X(S8, S8)\n"
            "#define S10 X(S9, S9)\n"
            "#define S11 X(S10, S10)\n"
            "#define S12 X(S11, S11)\n"
            "#define S13 X(S12, S12)\n"
            "#define S14 X(S13, S13)\n"
            "#define S15 X(S14, S14)\n"
            "#define S16 X(S15, S15)\n"
            "#define S17 X(S16, S16)\n"
            "S17\n";
        failed += check_src(a, b, "cap.sc", big_paste, nullptr, false, "SC0029", total);
    }

    /* ==== Family 5: #include depth, 4-tier search, path overflow, angle assembly, curated std headers ==== */
    {
        RunConfig cfg_d64 = { .path = f->depth_ok, .from_file = true };
        failed += check_one(a, b, &cfg_d64, true, nullptr, total);
        RunConfig cfg_d65 = { .path = f->depth_bad, .from_file = true };
        failed += check_one(a, b, &cfg_d65, false, "SC0020", total);
        RunConfig cfg_cyc = { .path = f->cycle_file, .from_file = true };
        failed += check_one(a, b, &cfg_cyc, false, "SC0020", total);

        char long_dir[4120];
        memset(long_dir, 'x', sizeof long_dir - 1);
        long_dir[sizeof long_dir - 1] = '\0';
        const char *const tu_dirs[] = { f->tu_dir };
        const char *const inc_dirs[] = { long_dir, f->inc_dir };
        const ScPpOptions opts = {
            .include_dirs = inc_dirs,
            .include_dir_count = 2,
            .tu_include_dirs = tu_dirs,
            .tu_include_dir_count = 1,
        };
        char cur_src_path[580];
        snprintf(cur_src_path, sizeof cur_src_path, "%s/main.sc", f->cur_dir);

        /* Tier 1 (cur), Tier 2 (tu), Tier 3 (inc after skipping >4096 dir), Tier 4 (direct) */
        failed += check_src(a, b, cur_src_path, "#include \"tier.h\"\n", &opts, true, nullptr, total);
        failed += check_src(a, b, cur_src_path, "#include \"only_tu.h\"\n", &opts, true, nullptr, total);
        failed += check_src(a, b, cur_src_path, "#include \"only_inc.h\"\n", &opts, true, nullptr, total);

        char direct_inc[600];
        snprintf(direct_inc, sizeof direct_inc, "#include \"%s\"\n", f->direct_file);
        failed += check_src(a, b, cur_src_path, direct_inc, &opts, true, nullptr, total);

        /* Macro-computed #include & angle-header assembly with splices */
        failed += check_src(a, b, cur_src_path, "#define H \"only_inc.h\"\n#include H\n", &opts, true, nullptr, total);
        failed += check_src(a, b, cur_src_path, "#define A <sub/nested.h>\n#include A\n", &opts, true, nullptr, total);
        failed += check_src(a, b, cur_src_path, "#include <a:>\n#include <\\\n:a>\n", &opts, true, nullptr, total);
        failed += check_src(a, b, cur_src_path, "#include \"\"\n", &opts, false, "SC0024", total);
        failed += check_src(a, b, cur_src_path, "#include <>\n", &opts, false, "SC0024", total);
        failed += check_src(a, b, cur_src_path, "#include <a->b>\n", &opts, false, "SC0024", total);
        failed += check_src(a, b, cur_src_path, "#include <a>>\n", &opts, false, "SC0024", total);
        failed += check_src(a, b, cur_src_path, "#include \"no_such_file.h\"\n", &opts, false, "SC0025", total);

        char dir_inc[600];
        snprintf(dir_inc, sizeof dir_inc, "#include \"%s\"\n", f->embed_dir);
        failed += check_src(a, b, cur_src_path, dir_inc, &opts, false, "SC0025", total);

        /* Curated standard headers + user shadowing (except safec23.h) + <stdint.h> target limits */
        const char *all_curated =
            "#include <stddef.h>\n#include <stdbool.h>\n#include <stdlib.h>\n"
            "#include <stdio.h>\n#include <string.h>\n#include <stdckdint.h>\n"
            "#include <assert.h>\n#include <limits.h>\n#include <stdint.h>\n"
            "#include <safec23.h>\n"
            "INT8_MIN INT64_MAX UINT64_MAX SIZE_MAX PTRDIFF_MIN\n";
        ScTargetInfo lp64 = {}, llp64 = {};
        REQUIRE(sc_target_parse("x86_64-linux-gnu", &lp64));
        REQUIRE(sc_target_parse("x86_64-windows-msvc", &llp64));
        const ScPpOptions opts_lp64 = { .target = &lp64 };
        const ScPpOptions opts_llp64 = { .target = &llp64 };
        failed += check_src(a, b, cur_src_path, all_curated, &opts_lp64, true, nullptr, total);
        failed += check_src(a, b, cur_src_path, all_curated, &opts_llp64, true, nullptr, total);
        failed += check_src(a, b, cur_src_path, "#include \"assert.h\"\n", &opts, true, nullptr, total);
        failed += check_src(a, b, cur_src_path, "#include \"safec23.h\"\nINT8_MAX\n", &opts, true, nullptr, total);
    }

    /* ==== Family 6: #embed binary, limit/__limit__, limit(0), negative, malformed, missing ==== */
    {
        const char *const inc_dirs[] = { f->inc_dir };
        const ScPpOptions opts = { .include_dirs = inc_dirs, .include_dir_count = 1 };
        static const struct { const char *src; bool ok; const char *code; } EMBED_CASES[] = {
            { "#embed \"data.bin\"\n", true, nullptr },
            { "#embed \"data.bin\" limit(3)\n", true, nullptr },
            { "#embed \"data.bin\" __limit__((2 + 2))\n", true, nullptr },
            { "#embed \"data.bin\" limit(0)\n", true, nullptr },
            { "#embed \"data.bin\" limit(100)\n", true, nullptr },
            { "#embed \"data.bin\" limit(-1)\n", false, "SC0030" },
            { "#embed \"missing.bin\" limit(-1)\n", false, "SC0030" },
            { "#embed \"data.bin\" bogus(1)\n", false, "SC0030" },
            { "#embed \"data.bin\" limit 1\n", false, "SC0030" },
            { "#embed \"data.bin\" limit(1\n", false, "SC0030" },
            { "#embed \"data.bin\" limit(1) extra\n", false, "SC0030" },
            { "#embed\n", false, "SC0027" },
            { "#embed 123\n", false, "SC0027" },
            { "#embed \"\"\n", false, "SC0027" },
            { "#embed \"missing.bin\"\n", false, "SC0028" },
        };
        for (size_t i = 0; i < sizeof EMBED_CASES / sizeof *EMBED_CASES; ++i) {
            failed += check_src(a, b, "embed.sc", EMBED_CASES[i].src, &opts,
                                EMBED_CASES[i].ok, EMBED_CASES[i].code, total);
        }
        char embed_dir_src[600];
        snprintf(embed_dir_src, sizeof embed_dir_src, "#embed \"%s\"\n", f->embed_dir);
        failed += check_src(a, b, "embed.sc", embed_dir_src, &opts, false, "SC0028", total);
    }

    /* ==== Family 7: #line, #pragma, #error, #warning/unknown, null #, EOF, non-bol #, PP_NUMBER ==== */
    {
        static const struct { const char *src; bool ok; const char *code; } MISC_CASES[] = {
            { "#define L 42\n#define FN \"v.sc\"\n#line 1\n#line 4294967295\n#line L FN\n", true, nullptr },
            { "#line\n", false, "SC0029" },
            { "#line 0\n", false, "SC0029" },
            { "#line 0x10\n", false, "SC0029" },
            { "#line 10U\n", false, "SC0029" },
            { "#line 10L\n", false, "SC0029" },
            { "#line 4294967296\n", false, "SC0029" },
            { "#line 10 20\n", false, "SC0029" },
            { "#line 10 \"a\" \"b\"\n", false, "SC0029" },
            { "#pragma once\n#pragma unknown arg\n", true, nullptr },
            { "#error boom\n", false, "SC0029" },
            { "#warning warn_unsupported\n", false, "SC0029" },
            { "#totally_unknown 1 2\n", false, "SC0029" },
            { "#if 0\n#warning ignored_inactive\n#totally_unknown\n#endif\n", true, nullptr },
            { "#\n#\n", true, nullptr },
            { "#define Z 1", true, nullptr },
            { "int x = 1", true, nullptr },
            { "int a # b\n", true, nullptr },
            { "#define BAD 1e+\nBAD\n", false, "SC0029" },
            { "#define P(a, b) a ## b\nP(1e, +)\n", false, "SC0029" },
        };
        for (size_t i = 0; i < sizeof MISC_CASES / sizeof *MISC_CASES; ++i) {
            failed += check_src(a, b, "misc.sc", MISC_CASES[i].src, nullptr,
                                MISC_CASES[i].ok, MISC_CASES[i].code, total);
        }
    }

    return failed;
}

/* Direct checks for pp.sc boundaries that are costly to trigger via disk (16 MiB
 * embed cap, 4096-byte path join overflow, stack budget overflow). */
static void check_direct_pp_sc(void) {
    /* 16 MiB embed cap */
    struct PpEmbedLenResult r_exact = pp_embed_clamp_len(0, false, true, 16 * 1024 * 1024);
    REQUIRE(r_exact.status == PP_EMBED_LIMIT_OK && r_exact.emit_len == 16 * 1024 * 1024);
    struct PpEmbedLenResult r_over = pp_embed_clamp_len(0, false, true, 16 * 1024 * 1024 + 1);
    REQUIRE(r_over.status == PP_EMBED_LIMIT_TOO_BIG && r_over.emit_len == 0);
    struct PpEmbedLenResult r_clamped = pp_embed_clamp_len(16 * 1024 * 1024, true, true, 16 * 1024 * 1024 + 99);
    REQUIRE(r_clamped.status == PP_EMBED_LIMIT_OK && r_clamped.emit_len == 16 * 1024 * 1024);
    struct PpEmbedLenResult r_neg = pp_embed_clamp_len((uint64_t)-1, true, false, 10);
    REQUIRE(r_neg.status == PP_EMBED_LIMIT_NEGATIVE && r_neg.emit_len == 0);

    /* 4096-byte path join exact fit vs overflow & empty rel */
    uint8_t buf[4096] = {};
    uint8_t d4093[4093];
    memset(d4093, 'a', sizeof d4093);
    struct PpPathResult p_fit = pp_join_path((sc_slice_uint8_t){ buf, 4096 },
                                             (sc_slice_c_uint8_t){ d4093, 4093 },
                                             (sc_slice_c_uint8_t){ (const uint8_t *)"h", 1 });
    REQUIRE(p_fit.ok && p_fit.len == 4095 && buf[4095] == 0);
    struct PpPathResult p_over = pp_join_path((sc_slice_uint8_t){ buf, 4096 },
                                              (sc_slice_c_uint8_t){ d4093, 4093 },
                                              (sc_slice_c_uint8_t){ (const uint8_t *)"hh", 2 });
    REQUIRE(!p_over.ok && p_over.len == 0);
    struct PpPathResult p_empty = pp_join_path((sc_slice_uint8_t){ buf, 4096 },
                                               (sc_slice_c_uint8_t){ d4093, 3 },
                                               (sc_slice_c_uint8_t){ (const uint8_t *)"", 0 });
    REQUIRE(!p_empty.ok);

    /* Overflow-safe stack budget */
    struct PpStackBudget b_ok = pp_eval_stack_budget(10, 64, 1024);
    REQUIRE(!b_ok.overflow && b_ok.bytes == 11 * 1024);
    struct PpStackBudget b_ovf = pp_eval_stack_budget(10, 64, SIZE_MAX / 2);
    REQUIRE(b_ovf.overflow);
    REQUIRE(!pp_stack_has_room(UINT64_MAX, UINT64_MAX - 10, 10, 64, 1024));
    REQUIRE(pp_stack_has_room(100000, 1000, 10, 64, 1024));
}

/* ==== Planted faults: confirm compare_pp catches every broken contract ==== */

static bool fault_drop_opts(ScArena *a, ScSourceManager *s, ScInterner *i, ScDiagEngine *d,
                            ScFileId r, const ScPpOptions *opts, ScTokenVec *out) {
    (void)opts;
    return sc_preprocess_file(a, s, i, d, r, nullptr, out);
}

static bool fault_drop_tu_dirs(ScArena *a, ScSourceManager *s, ScInterner *i, ScDiagEngine *d,
                               ScFileId r, const ScPpOptions *opts, ScTokenVec *out) {
    if (opts == nullptr) return sc_preprocess_file(a, s, i, d, r, nullptr, out);
    ScPpOptions copy = *opts;
    copy.tu_include_dirs = nullptr;
    copy.tu_include_dir_count = 0;
    return sc_preprocess_file(a, s, i, d, r, &copy, out);
}

static bool fault_drop_target(ScArena *a, ScSourceManager *s, ScInterner *i, ScDiagEngine *d,
                              ScFileId r, const ScPpOptions *opts, ScTokenVec *out) {
    if (opts == nullptr) return sc_preprocess_file(a, s, i, d, r, nullptr, out);
    ScPpOptions copy = *opts;
    copy.target = nullptr;
    return sc_preprocess_file(a, s, i, d, r, &copy, out);
}

static bool fault_clear_stack_floor(ScArena *a, ScSourceManager *s, ScInterner *i, ScDiagEngine *d,
                                    ScFileId r, const ScPpOptions *opts, ScTokenVec *out) {
    d->recursion_stack_floor = 0;
    return sc_preprocess_file(a, s, i, d, r, opts, out);
}

static bool fault_raise_recursion_limit(ScArena *a, ScSourceManager *s, ScInterner *i, ScDiagEngine *d,
                                        ScFileId r, const ScPpOptions *opts, ScTokenVec *out) {
    d->recursion_limit = SC_MAX_RECURSION_LIMIT;
    return sc_preprocess_file(a, s, i, d, r, opts, out);
}

static bool fault_clear_exceeded(ScArena *a, ScSourceManager *s, ScInterner *i, ScDiagEngine *d,
                                 ScFileId r, const ScPpOptions *opts, ScTokenVec *out) {
    d->recursion_limit_exceeded = false;
    return sc_preprocess_file(a, s, i, d, r, opts, out);
}

static bool fault_drop_eof(ScArena *a, ScSourceManager *s, ScInterner *i, ScDiagEngine *d,
                           ScFileId r, const ScPpOptions *opts, ScTokenVec *out) {
    bool ok = sc_preprocess_file(a, s, i, d, r, opts, out);
    if (ok && out->len > 0 && out->data[out->len - 1].kind == SC_TOK_EOF) {
        --out->len;
    }
    return ok;
}

static bool fault_flip_embed_unsigned(ScArena *a, ScSourceManager *s, ScInterner *i, ScDiagEngine *d,
                                      ScFileId r, const ScPpOptions *opts, ScTokenVec *out) {
    bool ok = sc_preprocess_file(a, s, i, d, r, opts, out);
    if (ok && out->len >= 2 && out->data[0].kind == SC_TOK_INT_LIT && out->data[0].int_val == 0 &&
        out->data[0].int_is_unsigned) {
        out->data[0].int_is_unsigned = false;
    }
    return ok;
}

static size_t find_faults(const PpFixtures *f) {
    static const PpRunFn FAULTS[] = {
        fault_drop_opts,
        fault_drop_tu_dirs,
        fault_drop_target,
        fault_clear_stack_floor,
        fault_raise_recursion_limit,
        fault_clear_exceeded,
        fault_drop_eof,
        fault_flip_embed_unsigned,
    };
    for (size_t i = 0; i < sizeof FAULTS / sizeof *FAULTS; ++i) {
        size_t total = 0;
        size_t found = compare_pp(f, stage0_preprocess_file, FAULTS[i], &total);
        if (found == 0) fprintf(stderr, "pp fault %zu was not detected\n", i);
        REQUIRE(found > 0 && found < total);
    }
    return sizeof FAULTS / sizeof *FAULTS;
}

/* ==== Harness query and expected-answer generation ==== */

static void write_hex(FILE *out, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) fprintf(out, "%02x", (unsigned)data[i]);
}

static void write_tok(FILE *q, struct PpTok t) {
    fprintf(q, "%u %" PRIu32 " %" PRIu64 " %u %d %d %d %d\n",
            (unsigned)t.kind, t.sym, t.int_val, (unsigned)t.int_long_count,
            t.int_is_unsigned ? 1 : 0, t.int_is_decimal ? 1 : 0,
            t.at_bol ? 1 : 0, t.has_leading_space ? 1 : 0);
}

static size_t emit_harness_cases(FILE *q, FILE *a) {
    size_t count = 0;

    /* K: directive keyword classification & identifier checks */
    static const struct { enum PpTokKind kind; const char *name; } DIR_CASES[] = {
        { PP_TOK_IDENT, "ifdef" }, { PP_TOK_IDENT, "ifndef" }, { PP_TOK_KW_IF, "if" },
        { PP_TOK_IDENT, "elif" }, { PP_TOK_IDENT, "elifdef" }, { PP_TOK_IDENT, "elifndef" },
        { PP_TOK_KW_ELSE, "else" }, { PP_TOK_IDENT, "endif" }, { PP_TOK_IDENT, "define" },
        { PP_TOK_IDENT, "undef" }, { PP_TOK_IDENT, "embed" }, { PP_TOK_IDENT, "include" },
        { PP_TOK_IDENT, "line" }, { PP_TOK_IDENT, "pragma" }, { PP_TOK_IDENT, "error" },
        { PP_TOK_IDENT, "warning" }, { PP_TOK_INT_LIT, "if" }, { PP_TOK_KW_AUTO, "auto" },
        { PP_TOK_KW_BIT_CAST, "sc_bit_cast" }, { PP_TOK_LPAREN, "(" },
    };
    for (size_t i = 0; i < sizeof DIR_CASES / sizeof *DIR_CASES; ++i) {
        size_t len = strlen(DIR_CASES[i].name);
        sc_slice_c_uint8_t s = { (const uint8_t *)DIR_CASES[i].name, len };
        fprintf(q, "K %u %zu\n", (unsigned)DIR_CASES[i].kind, len);
        REQUIRE(fwrite(DIR_CASES[i].name, 1, len, q) == len);
        fprintf(a, "K %u %d\n", (unsigned)pp_classify_directive(DIR_CASES[i].kind, s),
                pp_is_identifier(DIR_CASES[i].kind) ? 1 : 0);
        ++count;
    }

    /* H: curated standard header & limits & shadow checks */
    static const char *const HDRS[] = {
        "stdint.h", "stddef.h", "stdbool.h", "stdlib.h", "stdio.h",
        "string.h", "stdckdint.h", "assert.h", "limits.h", "safec23.h", "custom.h",
    };
    for (size_t i = 0; i < sizeof HDRS / sizeof *HDRS; ++i) {
        for (int quoted = 0; quoted <= 1; ++quoted) {
            size_t len = strlen(HDRS[i]);
            sc_slice_c_uint8_t s = { (const uint8_t *)HDRS[i], len };
            fprintf(q, "H %zu %d\n", len, quoted);
            REQUIRE(fwrite(HDRS[i], 1, len, q) == len);
            fprintf(a, "H %d %d %d\n",
                    pp_is_curated_std_header(s) ? 1 : 0,
                    pp_header_needs_limits(s) ? 1 : 0,
                    pp_header_allows_user_shadow(s, quoted != 0) ? 1 : 0);
            ++count;
        }
    }

    /* C: conditional-stack state machine sequence (depth 64 -> 65 fail, branch short-circuit, dup else, pop) */
    {
        struct PpCondStack st = {};
        const size_t ops = 72;
        fprintf(q, "C %zu\n", ops);
        fputs("C", a);
        /* 1. Depth-0 errors */
        struct PpCondBranchCheck chk0 = pp_cond_check_branch(&st, false, 0);
        enum PpCondStatus rc0 = pp_cond_branch(&st, false, 0, true);
        fprintf(q, "B 0 0 1\n");
        fprintf(a, " %u:%d:%d:%u:%d", (unsigned)chk0.status, chk0.should_eval, chk0.available, (unsigned)rc0, pp_cond_active(&st, st.depth));
        enum PpCondStatus pop0 = pp_cond_pop(&st, 0);
        fprintf(q, "O 0\n");
        fprintf(a, " %u:%u:%d", (unsigned)pop0, st.depth, pp_cond_active(&st, st.depth));
        /* 2. Push 64 active + 65th fails */
        for (int d = 0; d < 65; ++d) {
            bool can = pp_cond_can_push(&st);
            enum PpCondStatus prc = pp_cond_push(&st, true, d == 0 ? false : true);
            fprintf(q, "P 1 %d\n", d == 0 ? 0 : 1);
            fprintf(a, " %d:%u:%u:%d", can, (unsigned)prc, st.depth, pp_cond_active(&st, st.depth));
        }
        /* 3. EOF unterminated */
        fprintf(q, "E\n");
        fprintf(a, " %u", (unsigned)pp_cond_check_eof(&st));
        /* 4. Trailing #else, valid #else, dup #else, trailing #endif, valid #endif */
        struct PpCondBranchCheck ct = pp_cond_check_branch(&st, true, 1);
        enum PpCondStatus rct = pp_cond_branch(&st, true, 1, false);
        fprintf(q, "B 1 1 0\n");
        fprintf(a, " %u:%d:%d:%u:%d", (unsigned)ct.status, ct.should_eval, ct.available, (unsigned)rct, pp_cond_active(&st, st.depth));
        struct PpCondBranchCheck ce = pp_cond_check_branch(&st, true, 0);
        enum PpCondStatus rce = pp_cond_branch(&st, true, 0, false);
        fprintf(q, "B 1 0 0\n");
        fprintf(a, " %u:%d:%d:%u:%d", (unsigned)ce.status, ce.should_eval, ce.available, (unsigned)rce, pp_cond_active(&st, st.depth));
        struct PpCondBranchCheck cd = pp_cond_check_branch(&st, true, 0);
        enum PpCondStatus rcd = pp_cond_branch(&st, true, 0, false);
        fprintf(q, "B 1 0 0\n");
        fprintf(a, " %u:%d:%d:%u:%d", (unsigned)cd.status, cd.should_eval, cd.available, (unsigned)rcd, pp_cond_active(&st, st.depth));
        enum PpCondStatus pt = pp_cond_pop(&st, 1);
        fprintf(q, "O 1\n");
        fprintf(a, " %u:%u:%d", (unsigned)pt, st.depth, pp_cond_active(&st, st.depth));
        fputc('\n', a);
        ++count;
    }

    /* D & U: #define and #undef validation */
    {
        const struct PpReservedSyms syms = { .defined_sym = 1, .va_args_sym = 2, .va_opt_sym = 3 };
        const struct PpTok t_ok[6] = {
            { .kind = PP_TOK_IDENT, .sym = 10 },
            { .kind = PP_TOK_LPAREN, .has_leading_space = false },
            { .kind = PP_TOK_IDENT, .sym = 11 },
            { .kind = PP_TOK_COMMA },
            { .kind = PP_TOK_ELLIPSIS },
            { .kind = PP_TOK_RPAREN },
        };
        const struct PpTok t_dup[6] = {
            { .kind = PP_TOK_IDENT, .sym = 10 },
            { .kind = PP_TOK_LPAREN, .has_leading_space = false },
            { .kind = PP_TOK_IDENT, .sym = 11 },
            { .kind = PP_TOK_COMMA },
            { .kind = PP_TOK_IDENT, .sym = 11 },
            { .kind = PP_TOK_RPAREN },
        };
        const struct PpTok t_res[1] = { { .kind = PP_TOK_IDENT, .sym = 1 } };
        const struct { const struct PpTok *t; size_t n; } DEF_CASES[] = {
            { t_ok, 6 }, { t_dup, 6 }, { t_res, 1 }, { t_res, 0 },
        };
        for (size_t i = 0; i < sizeof DEF_CASES / sizeof *DEF_CASES; ++i) {
            fprintf(q, "D 1 2 3 %zu\n", DEF_CASES[i].n);
            for (size_t k = 0; k < DEF_CASES[i].n; ++k) write_tok(q, DEF_CASES[i].t[k]);
            struct PpDefineResult r = pp_parse_define((sc_slice_c_struct_PpTok){ DEF_CASES[i].t, DEF_CASES[i].n }, syms);
            fprintf(a, "D %u %zu %d %" PRIu32 " %zu %zu %zu %zu %d %d\n",
                    (unsigned)r.err, r.fault_index, r.use_directive_span ? 1 : 0, r.name,
                    r.params_start, r.param_count, r.body_start, r.body_len,
                    r.function_like ? 1 : 0, r.variadic ? 1 : 0);
            ++count;
        }
        const struct PpTok u_ok[1] = { { .kind = PP_TOK_IDENT, .sym = 10 } };
        fprintf(q, "U 1 2 3 1\n");
        write_tok(q, u_ok[0]);
        fprintf(a, "U %u %u\n", (unsigned)pp_check_undef((sc_slice_c_struct_PpTok){ u_ok, 1 }, syms),
                (unsigned)pp_check_defined_arg((sc_slice_c_struct_PpTok){ u_ok, 1 }));
        ++count;
        fprintf(q, "U 1 2 3 1\n");
        write_tok(q, t_res[0]);
        fprintf(a, "U %u %u\n", (unsigned)pp_check_undef((sc_slice_c_struct_PpTok){ t_res, 1 }, syms),
                (unsigned)pp_check_defined_arg((sc_slice_c_struct_PpTok){ t_res, 1 }));
        ++count;
    }

    /* F: pp_scan_defined */
    {
        const struct PpTok d1[2] = { { .kind = PP_TOK_IDENT, .sym = 1 }, { .kind = PP_TOK_IDENT, .sym = 9 } };
        const struct PpTok d2[4] = { { .kind = PP_TOK_IDENT, .sym = 1 }, { .kind = PP_TOK_LPAREN },
                                     { .kind = PP_TOK_IDENT, .sym = 9 }, { .kind = PP_TOK_RPAREN } };
        const struct PpTok d3[3] = { { .kind = PP_TOK_IDENT, .sym = 1 }, { .kind = PP_TOK_LPAREN },
                                     { .kind = PP_TOK_IDENT, .sym = 9 } };
        const struct { const struct PpTok *t; size_t n; } SCAN_CASES[] = { { d1, 2 }, { d2, 4 }, { d3, 3 } };
        for (size_t i = 0; i < 3; ++i) {
            fprintf(q, "F 0 %zu\n", SCAN_CASES[i].n);
            for (size_t k = 0; k < SCAN_CASES[i].n; ++k) write_tok(q, SCAN_CASES[i].t[k]);
            struct PpDefinedScan s = pp_scan_defined((sc_slice_c_struct_PpTok){ SCAN_CASES[i].t, SCAN_CASES[i].n }, 0);
            fprintf(a, "F %d %zu %zu\n", s.ok ? 1 : 0, s.name_index, s.next_index);
            ++count;
        }
    }

    /* V: pp_eval_kind */
    {
        static const struct { enum PpTokKind k; uint32_t sym; int u, dec; } EV_CASES[] = {
            { PP_TOK_INT_LIT, 0, 0, 1 }, { PP_TOK_INT_LIT, 0, 1, 1 }, { PP_TOK_INT_LIT, 0, 0, 0 },
            { PP_TOK_CHAR_LIT, 0, 0, 0 }, { PP_TOK_FLOAT_LIT, 0, 0, 0 }, { PP_TOK_KW_TRUE, 0, 0, 0 },
            { PP_TOK_IDENT, 1, 0, 0 }, { PP_TOK_IDENT, 2, 0, 0 }, { PP_TOK_KW_IF, 1, 0, 0 },
            { PP_TOK_PLUS, 0, 0, 0 }, { PP_TOK_LSHIFT, 0, 0, 0 }, { PP_TOK_COMMA, 0, 0, 0 },
        };
        for (size_t i = 0; i < sizeof EV_CASES / sizeof *EV_CASES; ++i) {
            struct PpTok t = { .kind = EV_CASES[i].k, .sym = EV_CASES[i].sym,
                               .int_is_unsigned = EV_CASES[i].u != 0, .int_is_decimal = EV_CASES[i].dec != 0 };
            fprintf(q, "V 1 %u %" PRIu32 " %d %d\n", (unsigned)t.kind, t.sym, EV_CASES[i].u, EV_CASES[i].dec);
            fprintf(a, "V %u\n", (unsigned)pp_eval_kind(t, 1));
            ++count;
        }
    }

    /* M & L: #embed param & length validation */
    {
        const struct PpTok em[4] = {
            { .kind = PP_TOK_IDENT, .sym = 1 }, { .kind = PP_TOK_LPAREN },
            { .kind = PP_TOK_INT_LIT, .int_val = 5 }, { .kind = PP_TOK_RPAREN },
        };
        fprintf(q, "M 5 4\nlimit");
        for (size_t k = 0; k < 4; ++k) write_tok(q, em[k]);
        struct PpEmbedParamPlan p = pp_parse_embed_params((sc_slice_c_struct_PpTok){ em, 4 },
                                                          (sc_slice_c_uint8_t){ (const uint8_t *)"limit", 5 });
        fprintf(a, "M %u %zu %zu %zu\n", (unsigned)p.status, p.expr_start, p.expr_len, p.fault_index);
        ++count;

        static const struct { uint64_t lim; int hl, u; size_t rlen; } LIM_CASES[] = {
            { 0, 0, 1, 16777216 }, { 0, 0, 1, 16777217 }, { 10, 1, 0, 100 },
            { UINT64_MAX, 1, 0, 10 }, { UINT64_MAX, 1, 1, 10 },
        };
        for (size_t i = 0; i < sizeof LIM_CASES / sizeof *LIM_CASES; ++i) {
            fprintf(q, "L %" PRIu64 " %d %d %zu\n", LIM_CASES[i].lim, LIM_CASES[i].hl, LIM_CASES[i].u, LIM_CASES[i].rlen);
            struct PpEmbedLenResult res = pp_embed_clamp_len(LIM_CASES[i].lim, LIM_CASES[i].hl != 0,
                                                             LIM_CASES[i].u != 0, LIM_CASES[i].rlen);
            fprintf(a, "L %d %u %zu\n", pp_embed_limit_nonneg(LIM_CASES[i].lim, LIM_CASES[i].u != 0) ? 1 : 0,
                    (unsigned)res.status, res.emit_len);
            ++count;
        }
    }

    /* N: #line operand validation */
    {
        const struct PpTok ln_ok[2] = {
            { .kind = PP_TOK_INT_LIT, .int_val = 42, .int_is_decimal = true },
            { .kind = PP_TOK_STR_LIT, .sym = 1 },
        };
        const struct PpTok ln_zero[1] = { { .kind = PP_TOK_INT_LIT, .int_val = 0, .int_is_decimal = true } };
        const struct PpTok ln_big[1] = { { .kind = PP_TOK_INT_LIT, .int_val = 4294967296ULL, .int_is_decimal = true } };
        const struct { const struct PpTok *t; size_t n; } LN_CASES[] = { { ln_ok, 2 }, { ln_zero, 1 }, { ln_big, 1 } };
        for (size_t i = 0; i < 3; ++i) {
            fprintf(q, "N %zu\n", LN_CASES[i].n);
            for (size_t k = 0; k < LN_CASES[i].n; ++k) write_tok(q, LN_CASES[i].t[k]);
            fprintf(a, "N %u\n", (unsigned)pp_validate_line((sc_slice_c_struct_PpTok){ LN_CASES[i].t, LN_CASES[i].n }));
            ++count;
        }
    }

    /* R: include depth & overflow-safe eval stack budget */
    {
        static const struct { uint32_t d; uint64_t fr, fl; size_t tc; uint32_t md; size_t lb; } R_CASES[] = {
            { 63, 100000, 1000, 10, 64, 1024 },
            { 64, 5000, 4000, 10, 64, 1024 },
            { 0, UINT64_MAX, UINT64_MAX - 10, 10, 64, 1024 },
            { 0, UINT64_MAX, 0, 10, 64, SIZE_MAX / 2 },
        };
        for (size_t i = 0; i < sizeof R_CASES / sizeof *R_CASES; ++i) {
            const auto *c = &R_CASES[i];
            fprintf(q, "R %" PRIu32 " %" PRIu64 " %" PRIu64 " %zu %" PRIu32 " %zu\n",
                    c->d, c->fr, c->fl, c->tc, c->md, c->lb);
            struct PpStackBudget b = pp_eval_stack_budget(c->tc, c->md, c->lb);
            bool room = pp_stack_has_room(c->fr, c->fl, c->tc, c->md, c->lb);
            fprintf(a, "R %d %d %zu %d\n", pp_include_depth_ok(c->d) ? 1 : 0,
                    b.overflow ? 1 : 0, b.bytes, room ? 1 : 0);
            ++count;
        }
    }

    /* S: strict-progress directive/source span scanning */
    {
        const struct PpTok stream[6] = {
            { .kind = PP_TOK_HASH, .at_bol = true },
            { .kind = PP_TOK_IDENT, .at_bol = false },
            { .kind = PP_TOK_IDENT, .at_bol = true },
            { .kind = PP_TOK_HASH, .at_bol = false },
            { .kind = PP_TOK_HASH, .at_bol = true },
            { .kind = PP_TOK_EOF, .at_bol = true },
        };
        fprintf(q, "S 6\n");
        for (size_t k = 0; k < 6; ++k) write_tok(q, stream[k]);
        fputs("S", a);
        for (size_t pos = 0;;) {
            struct PpSpanStep st = pp_next_span((sc_slice_c_struct_PpTok){ stream, 6 }, pos);
            if (st.done) break;
            fprintf(a, " %d:%zu:%zu", st.is_directive ? 1 : 0, st.item_start, st.next);
            pos = st.next;
        }
        fputc('\n', a);
        ++count;
    }

    /* J: pp_join_path */
    {
        static const struct { size_t cap; const char *dir, *rel; } J_CASES[] = {
            { 8, "dir", "x.h" }, { 7, "dir", "x.h" }, { 16, "dir", "" }, { 16, "", "x.h" },
        };
        uint8_t buf[64];
        for (size_t i = 0; i < sizeof J_CASES / sizeof *J_CASES; ++i) {
            size_t dl = strlen(J_CASES[i].dir), rl = strlen(J_CASES[i].rel);
            fprintf(q, "J %zu %zu %zu\n", J_CASES[i].cap, dl, rl);
            if (dl > 0) REQUIRE(fwrite(J_CASES[i].dir, 1, dl, q) == dl);
            if (rl > 0) REQUIRE(fwrite(J_CASES[i].rel, 1, rl, q) == rl);
            struct PpPathResult r = pp_join_path((sc_slice_uint8_t){ buf, J_CASES[i].cap },
                                                 (sc_slice_c_uint8_t){ (const uint8_t *)J_CASES[i].dir, dl },
                                                 (sc_slice_c_uint8_t){ (const uint8_t *)J_CASES[i].rel, rl });
            fprintf(a, "J %d %zu", r.ok ? 1 : 0, r.len);
            if (r.ok) {
                fprintf(a, " %u ", (unsigned)buf[r.len]);
                write_hex(a, buf, r.len);
            }
            fputc('\n', a);
            ++count;
        }
    }

    /* A: pp_join_angle_header */
    {
        static const struct { size_t cap; const char *raw; } A_CASES[] = {
            { 32, "<a/b.h>" }, { 32, "<\\\n:a>" }, { 32, "<a\\\r\n:>" },
            { 32, "<>" }, { 32, "<a->b>" }, { 32, "<a>>" }, { 5, "<abc>" },
        };
        uint8_t buf[64];
        for (size_t i = 0; i < sizeof A_CASES / sizeof *A_CASES; ++i) {
            size_t rl = strlen(A_CASES[i].raw);
            fprintf(q, "A %zu %zu\n", A_CASES[i].cap, rl);
            REQUIRE(fwrite(A_CASES[i].raw, 1, rl, q) == rl);
            struct PpAngleResult r = pp_join_angle_header((sc_slice_c_uint8_t){ (const uint8_t *)A_CASES[i].raw, rl },
                                                          (sc_slice_uint8_t){ buf, A_CASES[i].cap });
            fprintf(a, "A %d %zu %zu", r.ok ? 1 : 0, r.start, r.len);
            if (r.ok) {
                fprintf(a, " %u ", (unsigned)buf[r.start + r.len]);
                write_hex(a, buf + r.start, r.len);
            }
            fputc('\n', a);
            ++count;
        }
    }

    return count;
}

PpCounts selfhost_pp_cases(const char *work_dir, FILE *queries, FILE *answers) {
    PpFixtures f = {};
    build_fixtures(&f, work_dir);
    PpCounts counts = { .families = 7 };
    REQUIRE(compare_pp(&f, stage0_preprocess_file, sc_preprocess_file, &counts.comparisons) == 0);
    check_direct_pp_sc();
    counts.faults = find_faults(&f);
    counts.queries = emit_harness_cases(queries, answers);
    /* Clean up temporary fixture directory inside work_dir so rmdir(s.work) succeeds. */
    Result rm = run_command((const char *const[]){ "rm", "-rf", "--", f.root, nullptr });
    REQUIRE(rm.status == 0);
    free_result(rm);
    return counts;
}

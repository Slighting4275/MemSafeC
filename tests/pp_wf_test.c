/* Focused invariant test of the preprocessor and of bindgen integration. It includes pp.c
 * and links the shipped macro expander, pp_expand_host.c over pp_expand.sc, which it watches
 * in the middle of expansions:
 *  - What `#` and `##` spelled never moves or changes, and sc_pp_text only reads
 *  - Arrays only grow, hide-set nodes never change, and tokens with one set share its union
 *  - Every token has a source or a spelling, and suspended lists are below the current one
 *  - An argument has an expansion only when all of it is done (never after an error in it)
 *  - Nested arguments take a frame each, up to the recursion limit
 *  - End-to-end sc_preprocess_file and sc_run_bindgen success & failure paths
 */
#include "../src/front/pp_host.c"
#include "front/pp_expand_host.h"

#include "tools/bindgen.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void fail_at(const char *expr, int line) {
    fprintf(stderr, "FAIL [pp_wf_test:%d]: %s\n", line, expr);
    exit(1);
}

#define CHECK(cond) do { if (!(cond)) fail_at(#cond, __LINE__); } while (0)

/* ==== The shipped expander, watched ====
 *
 * pp_expand_host.o and pp_expand_sc.o are linked here as in the compiler. The watch sees
 * the module's arrays each time it stops, and the pools begin small, so it stops often. */

typedef struct Watch {
    ScArena arena;
    ScInterner intern;
    ScSourceManager srcmgr;
    ScDiagEngine diag;
    ScPpState pp;
    ScTokenVec raw;

    struct PmHide *hides; /* Every node seen in this expansion, as it was. */
    size_t hide_count, most_hides;
    size_t arrays[6]; /* Their lengths at the last stop. */
    size_t stops, deepest;
    enum PmStatus last;
    size_t published;          /* Arguments seen with their expansion. */
} Watch;

static bool in_file(const Watch *w, const ScPpToken *item) {
    const ScSourceFile *file = sc_srcmgr_get(&w->srcmgr, item->spelling.file_id);
    const size_t off = ((size_t)item->token.spelling_offset_hi << 32) | item->spelling.offset;
    const size_t len = ((size_t)item->token.spelling_len_hi << 32) | item->spelling.len;
    return file != nullptr && off <= file->len && len <= file->len - off;
}

/* A token stands for one of the caller's, whose spelling can be read, and its hide set is a
 * list of as many nodes as it says, each older than the one before. */
static void check_wf_token(const Watch *w, const struct PmRun *run, const struct PmTables *t, struct PmToken token) {
    const ScPpToken *what = sc_pp_expander_item(w->pp.macros, token.what);
    CHECK(what != nullptr && sc_pp_expander_item(w->pp.macros, token.where) != nullptr);
    if (what->generated.data != nullptr) {
        CHECK(what->generated.data[what->generated.len] == '\0');
    } else {
        CHECK(in_file(w, what));
    }
    size_t hops = 0;
    for (size_t at = token.hide; at != 0; at = t->hides.ptr[at].next, ++hops) {
        CHECK(at < run->hide_count && t->hides.ptr[at].next < at);
        CHECK(t->hides.ptr[at].length == t->hides.ptr[token.hide].length - hops);
    }
    CHECK(token.hide == 0 || hops == t->hides.ptr[token.hide].length);
}

static void watch(void *context, const struct PmRun *run, const struct PmTables *t, enum PmStatus status) {
    Watch *w = context;
    ++w->stops;
    w->last = status;
    /* What is in use fits, and only grows its array. */
    const size_t arrays[6] = { t->input.len, t->work.len, t->body.len, t->hides.len, t->args.len, t->frames.len };
    for (size_t i = 0; i < 6; ++i) CHECK(arrays[i] >= w->arrays[i]);
    memcpy(w->arrays, arrays, sizeof arrays);
    CHECK(run->input_len <= t->input.len && run->work_len <= t->work.len && run->body_len <= t->body.len);
    CHECK(run->arg_count <= t->args.len && run->depth <= t->frames.len && run->depth <= run->max_depth);
    if (run->depth > w->deepest) w->deepest = run->depth;
    if (status == PM_GROW) CHECK(run->room > arrays[run->pool]);

    /* Hide nodes are only added. None that was there has changed. */
    if (run->hide_count > 1) {
        CHECK(run->hide_count <= t->hides.len && run->hide_count >= w->hide_count);
        for (size_t i = 1; i < w->hide_count; ++i) {
            CHECK(t->hides.ptr[i].next == w->hides[i].next && t->hides.ptr[i].name == w->hides[i].name && t->hides.ptr[i].length == w->hides[i].length);
        }
        w->hides = realloc(w->hides, run->hide_count * sizeof *w->hides);
        CHECK(w->hides != nullptr);
        memcpy(w->hides + 1, t->hides.ptr + 1, (run->hide_count - 1) * sizeof *w->hides);
        w->hide_count = run->hide_count;
        if (w->hide_count > w->most_hides) w->most_hides = w->hide_count;
    }

    /* The suspended lists are below the current one in every array. */
    size_t input = 0, output = 0, arguments = 0, body = 0;
    for (size_t i = 0; i <= run->depth; ++i) {
        const struct PmFrame *frame = i < run->depth ? &t->frames.ptr[i] : &run->now;
        CHECK(frame->input >= input && frame->input <= run->input_len && frame->output >= output && frame->output <= run->work_len);
        input = frame->input;
        output = frame->output;
        if (i == run->depth) break;
        CHECK(frame->phase == PM_SUBSTITUTE && frame->arguments >= arguments && frame->arguments + frame->argument < run->arg_count);
        CHECK(frame->body >= body && frame->body <= run->body_len && frame->raw >= output && frame->raw <= run->work_len);
        arguments = frame->arguments;
        body = frame->body;
        /* The argument under way has nothing to show until it is done. */
        CHECK(!t->args.ptr[frame->arguments + frame->argument].expanded);
        for (size_t a = frame->arguments; a < run->arg_count; ++a) {
            const struct PmArgument *arg = &t->args.ptr[a];
            CHECK(arg->first + arg->count <= run->work_len);
            if (!arg->expanded) continue;
            ++w->published;
            CHECK(arg->expansion >= arg->first + arg->count && arg->expansion + arg->expansion_count <= run->work_len);
        }
    }
    if (run->work_len + run->body_len + run->input_len > 3000) return; /* Too many to look at each time. */
    for (size_t i = 0; i < run->input_len; ++i) check_wf_token(w, run, t, t->input.ptr[i]);
    for (size_t i = 0; i < run->work_len; ++i) check_wf_token(w, run, t, t->work.ptr[i]);
    for (size_t i = 0; i < run->body_len; ++i) check_wf_token(w, run, t, t->body.ptr[i]);
}

static void watch_begin(Watch *w, const char *src) {
    *w = (Watch){};
    sc_arena_init(&w->arena, 4096);
    sc_intern_init(&w->intern, &w->arena, 64);
    sc_srcmgr_init(&w->srcmgr);
    sc_diag_init(&w->diag, &w->srcmgr, nullptr);
    w->diag.out = nullptr;
    w->pp = (ScPpState){
        .srcmgr = &w->srcmgr,
        .intern = &w->intern,
        .diag = &w->diag,
        .defined = sc_intern(&w->intern, "defined"),
        .va_args = sc_intern(&w->intern, "__VA_ARGS__"),
        .va_opt = sc_intern(&w->intern, "__VA_OPT__"),
        .macros = sc_pp_expander_new(&w->srcmgr, &w->intern, &w->diag),
    };
    sc_pp_expander_watch(w->pp.macros, watch, w);
    const ScFileId file = sc_srcmgr_add_buffer(&w->srcmgr, "<watched>", src, strlen(src));
    CHECK(sc_lex_file(&w->srcmgr, &w->intern, &w->diag, file, &w->raw));
}

static void watch_end(Watch *w) {
    free(w->hides);
    sc_pp_expander_free(w->pp.macros);
    sc_tokvec_destroy(&w->raw);
    sc_srcmgr_destroy(&w->srcmgr);
    sc_intern_destroy(&w->intern);
    sc_arena_destroy(&w->arena);
}

/* Reads the next line, from `*at` on. A #define is done, and another line is expanded. */
static bool watch_line(Watch *w, size_t *at, ScPpTokens *out) {
    const ScToken *line = w->raw.data + *at;
    size_t count = 1;
    while (line[count].kind != SC_TOK_EOF && !line[count].at_bol) ++count;
    *at += count;
    if (line->kind == SC_TOK_HASH) return sc_pp_parse_define(&w->pp, line->span, line + 2, count - 2);
    w->hide_count = 0; /* The nodes start again with each line. */
    return sc_pp_expand_line(w->pp.macros, line, count, out);
}

static bool spells(const Watch *w, const ScPpToken *token, const char *text) {
    const ScPpSlice s = sc_pp_text(&w->srcmgr, token);
    return s.len == strlen(text) && memcmp(s.data, text, s.len) == 0;
}

/* What `#` and `##` spelled stays in place, unchanged, however much is spelled later. */
static void test_arena_monotonicity(void) {
    static constexpr size_t LONG = 10000, LINES = 400;
    char *src = malloc(LONG + LINES * 100 + 200);
    CHECK(src != nullptr);
    size_t n = (size_t)sprintf(src, "#define S(x) #x\n#define C(a, b) a##b\nS(alpha payload) C(al, pha)\nS(");
    memset(src + n, 'Z', LONG); /* More than a chunk of the arena. */
    n += LONG;
    n += (size_t)sprintf(src + n, ")\n");
    for (size_t i = 0; i < LINES; ++i) n += (size_t)sprintf(src + n, "S(some more text on the line numbered %zu) C(line, %zu)\n", i, i);
    Watch w;
    watch_begin(&w, src);
    size_t at = 0;
    ScPpTokens first = {};
    for (size_t i = 0; i < 3; ++i) CHECK(watch_line(&w, &at, &first));
    CHECK(first.len == 2 && first.data[1].from_paste);
    const char *string = first.data[0].generated.data, *pasted = first.data[1].generated.data;
    ScPpTokens later = {};
    while (w.raw.data[at].kind != SC_TOK_EOF) CHECK(watch_line(&w, &at, &later));
    CHECK(later.len == 1 + 2 * LINES && later.data[0].generated.len == LONG + 2);
    CHECK(first.data[0].generated.data == string && strcmp(string, "\"alpha payload\"") == 0);
    CHECK(first.data[1].generated.data == pasted && strcmp(pasted, "alpha") == 0);
    CHECK(spells(&w, &later.data[1], "\"some more text on the line numbered 0\"") && spells(&w, &later.data[2 * LINES], "line399"));
    free(first.data);
    free(later.data);
    watch_end(&w);
    free(src);
}

static void test_pure_decimal_and_text(void) {
    static const struct { const char *name; uint64_t val; const char *expect; } CASES[] = {
        { "ZERO", 0, "0" },
        { "__SAFEC23__", 1, "1" },
        { "__STDC_VERSION__", 202311, "202311" },
        { "SIGNED", INT64_MAX, "9223372036854775807" },
        { "UNSIGNED", UINT64_MAX, "18446744073709551615" },
    };
    static constexpr size_t COUNT = sizeof CASES / sizeof *CASES;
    Watch w;
    watch_begin(&w, "ZERO __SAFEC23__ __STDC_VERSION__ SIGNED UNSIGNED\n");
    for (size_t i = 0; i < COUNT; ++i) sc_pp_define_int(w.pp.macros, CASES[i].name, CASES[i].val);
    ScPpTokens out = {};
    size_t at = 0;
    CHECK(watch_line(&w, &at, &out) && out.len == COUNT);

    /* sc_pp_text only reads: the same bytes each time, and no name is added. */
    const uint32_t names = w.intern.count;
    const size_t work = sc_pp_expansion_work(w.pp.macros);
    for (int again = 0; again < 2; ++again) {
        for (size_t i = 0; i < COUNT; ++i) {
            CHECK(out.data[i].token.kind == SC_TOK_INT_LIT && out.data[i].token.int_val == CASES[i].val);
            CHECK(spells(&w, &out.data[i], CASES[i].expect));
            CHECK(sc_pp_text(&w.srcmgr, &out.data[i]).data == out.data[i].generated.data);
            CHECK(out.data[i].generated.data[out.data[i].generated.len] == '\0');
        }
    }
    CHECK(w.intern.count == names && sc_pp_expansion_work(w.pp.macros) == work);
    free(out.data);
    watch_end(&w);
}

/* An argument has its expansion only once all of it is done. watch() checks that at each
 * stop, and the error is a stop too. */
static void test_transactional_arg_cache(void) {
    static const char SRC[] =
        "#define BAD(a, b) a ## b\n"
        "#define GOOD(x) x ## _ok\n"
        "#define ONE(x) x\n"
        "#define TWICE(x, y) x y x y\n"
        "TWICE(GOOD(v), ok1 ok2 BAD(+, ;) ok3)\n" /* `##` cannot join these. */
        "TWICE(GOOD(v), ok1 ok2 ONE(1, 2) ok3)\n" /* An error of the module itself. */
        "TWICE(GOOD(v), GOOD(w))\n";
    Watch w;
    watch_begin(&w, SRC);
    size_t at = 0;
    ScPpTokens out = {};
    for (int i = 0; i < 4; ++i) CHECK(watch_line(&w, &at, &out));
    for (int i = 0; i < 2; ++i) {
        w.published = 0;
        CHECK(!watch_line(&w, &at, &out));
        CHECK(w.last == (i == 0 ? PM_PASTE : PM_ARGUMENT_COUNT) && w.diag.error_count == (uint32_t)i + 1);
        CHECK(w.published > 0); /* GOOD(v) was done, and is seen while the next one is not. */
        CHECK(out.data == nullptr && out.len == 0 && out.cap == 0);
    }
    CHECK(watch_line(&w, &at, &out));
    CHECK(out.len == 4);
    for (size_t i = 0; i < 4; ++i) CHECK(spells(&w, &out.data[i], i % 2 == 0 ? "v_ok" : "w_ok"));
    free(out.data);
    watch_end(&w);
}

/* A frame for each argument inside another, and no more than the limit. */
static void test_frame_depth(void) {
    static constexpr uint32_t LIMIT = 40;
    for (uint32_t depth = LIMIT - 1; depth <= LIMIT + 1; ++depth) {
        char src[512] = "#define F(x) <x>\n";
        for (uint32_t i = 0; i < depth; ++i) strcat(src, "F(");
        strcat(src, "1");
        for (uint32_t i = 0; i < depth; ++i) strcat(src, ")");
        Watch w;
        watch_begin(&w, src);
        w.diag.recursion_limit = LIMIT;
        size_t at = 0;
        ScPpTokens out = {};
        CHECK(watch_line(&w, &at, &out));
        CHECK(watch_line(&w, &at, &out) == (depth <= LIMIT));
        CHECK(w.deepest <= LIMIT && w.diag.recursion_limit_exceeded == (depth > LIMIT) && w.diag.recursion_depth == 0);
        if (depth <= LIMIT) CHECK(out.len == 2 * depth + 1 && w.last == PM_DONE);
        else CHECK(out.len == 0 && w.last == PM_TOO_DEEP);
        free(out.data);
        watch_end(&w);
    }
}

/* Tokens with the same hide set share the union with another. Without that a chain makes
 * a list for each token at each level. */
static void test_hide_set_reuse(void) {
    static constexpr size_t LEVELS = 40, TOKENS = 500;
    char *src = malloc(LEVELS * 40 + TOKENS * 8 + 100);
    CHECK(src != nullptr);
    size_t n = (size_t)sprintf(src, "#define H0(x) x\n");
    for (size_t i = 1; i <= LEVELS; ++i) n += (size_t)sprintf(src + n, "#define H%zu(x) H%zu(x)\n", i, i - 1);
    n += (size_t)sprintf(src + n, "H%zu(", LEVELS);
    for (size_t i = 0; i < TOKENS; ++i) n += (size_t)sprintf(src + n, "t%zu ", i);
    sprintf(src + n, ")\n");
    Watch w;
    watch_begin(&w, src);
    size_t at = 0;
    ScPpTokens out = {};
    while (w.raw.data[at].kind != SC_TOK_EOF) CHECK(watch_line(&w, &at, &out));
    CHECK(out.len == TOKENS && w.most_hides > LEVELS && w.most_hides < 3 * LEVELS * LEVELS);
    free(out.data);
    watch_end(&w);
    free(src);
}

static bool preprocess_str(const char *src, ScArena *arena, ScSourceManager *srcmgr,
                           ScInterner *intern, ScDiagEngine *diag, ScTokenVec *out) {
    ScFileId fid = sc_srcmgr_add_buffer(srcmgr, "<pp-wf>", src, strlen(src));
    return sc_preprocess_file(arena, srcmgr, intern, diag, fid, nullptr, out);
}

static void test_predefined_macros_and_deep_recursion(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 16384);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 128);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, nullptr);
    ScTokenVec out = {};
    sc_tokvec_init(&out);

    const char *src =
        "#define STR(x) #x\n"
        "#define XSTR(x) STR(x)\n"
        "#define CAT(a, b) a ## b\n"
        "#define XCAT(a, b) CAT(a, b)\n"
        "#define OPT(a, ...) a __VA_OPT__(, __VA_ARGS__)\n"
        "#define SOPT(...) #__VA_OPT__(__VA_ARGS__)\n"
        "#define R0(x) XCAT(v_, x)\n"
        "#define R1(x) R0(x)\n"
        "#define R2(x) R1(x)\n"
        "#define R3(x) R2(x)\n"
        "#define R4(x) R3(x)\n"
        "#define R5(x) R4(x)\n"
        "#define R6(x) R5(x)\n"
        "#define R7(x) R6(x)\n"
        "#define R8(x) R7(x)\n"
        "#define R9(x) R8(x)\n"
        "#define R10(x) R9(x)\n"
        "#define DUP(x) x x\n"
        "#define Q(x) I(#x)\n"
        "#define I(x) x\n"
        "XSTR(__SAFEC23__)\n"
        "XSTR(__STDC_VERSION__)\n"
        "R10(__STDC_VERSION__)\n"
        "Q(__SAFEC23__)\n"
        "OPT(10)\n"
        "OPT(10, 20, 30)\n"
        "SOPT()\n"
        "SOPT(a, b)\n"
        "DUP(XCAT(p_, __SAFEC23__))\n"
        "XCAT(XCAT(1e, +), 2)\n";

    CHECK(preprocess_str(src, &arena, &srcmgr, &intern, &diag, &out));
    CHECK(!sc_diag_has_errors(&diag));
    /* Expected non-EOF tokens:
     * "1", "202311", v_202311, "__SAFEC23__",
     * 10, 10, ,, 20, ,, 30, "", "a, b", p_1, p_1, 1e+2
     */
    CHECK(out.len == 16);
    CHECK(out.data[0].kind == SC_TOK_STR_LIT && strcmp(sc_intern_str(&intern, out.data[0].sym), "1") == 0);
    CHECK(out.data[1].kind == SC_TOK_STR_LIT && strcmp(sc_intern_str(&intern, out.data[1].sym), "202311") == 0);
    CHECK(out.data[2].kind == SC_TOK_IDENT && strcmp(sc_intern_str(&intern, out.data[2].sym), "v_202311") == 0);
    CHECK(out.data[3].kind == SC_TOK_STR_LIT && strcmp(sc_intern_str(&intern, out.data[3].sym), "__SAFEC23__") == 0);
    CHECK(out.data[4].kind == SC_TOK_INT_LIT && out.data[4].int_val == 10);
    CHECK(out.data[5].kind == SC_TOK_INT_LIT && out.data[5].int_val == 10);
    CHECK(out.data[6].kind == SC_TOK_COMMA);
    CHECK(out.data[7].kind == SC_TOK_INT_LIT && out.data[7].int_val == 20);
    CHECK(out.data[8].kind == SC_TOK_COMMA);
    CHECK(out.data[9].kind == SC_TOK_INT_LIT && out.data[9].int_val == 30);
    CHECK(out.data[10].kind == SC_TOK_STR_LIT && strcmp(sc_intern_str(&intern, out.data[10].sym), "") == 0);
    CHECK(out.data[11].kind == SC_TOK_STR_LIT && strcmp(sc_intern_str(&intern, out.data[11].sym), "a, b") == 0);
    CHECK(out.data[12].kind == SC_TOK_IDENT && strcmp(sc_intern_str(&intern, out.data[12].sym), "p_1") == 0);
    CHECK(out.data[13].kind == SC_TOK_IDENT && strcmp(sc_intern_str(&intern, out.data[13].sym), "p_1") == 0);
    CHECK(out.data[14].kind == SC_TOK_FLOAT_LIT && out.data[14].float_val == 100.0);
    CHECK(out.data[15].kind == SC_TOK_EOF);

    /* Failed nested argument reused twice must fail cleanly without UAF/poison. */
    ScTokenVec fail_out = {};
    sc_tokvec_init(&fail_out);
    const char *bad_src =
        "#define BAD(a, b) a ## b\n"
        "#define USE2(x) x + x\n"
        "USE2(BAD(+, ;))\n";
    CHECK(!preprocess_str(bad_src, &arena, &srcmgr, &intern, &diag, &fail_out));
    CHECK(sc_diag_has_errors(&diag));
    sc_tokvec_destroy(&fail_out);

    sc_tokvec_destroy(&out);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
}

static void test_bindgen_roundtrip(void) {
    const char *ok_path = "build/tests/pp_wf_bindgen_ok.h";
    FILE *hdr = fopen(ok_path, "wb");
    CHECK(hdr != nullptr);
    fputs("#define CAT(a, b) a ## b\n"
          "#define XCAT(a, b) CAT(a, b)\n"
          "#define DECL(n, ...) int XCAT(fn_, n)(int x __VA_OPT__(, __VA_ARGS__));\n"
          "DECL(__SAFEC23__, char *p)\n"
          "DECL(__STDC_VERSION__)\n",
          hdr);
    CHECK(fclose(hdr) == 0);

    FILE *out = tmpfile();
    CHECK(out != nullptr);
    CHECK(sc_run_bindgen(ok_path, out));
    CHECK(fflush(out) == 0 && fseek(out, 0, SEEK_SET) == 0);
    char buf[2048] = {};
    size_t n = fread(buf, 1, sizeof(buf) - 1, out);
    buf[n] = '\0';
    CHECK(fclose(out) == 0);
    CHECK(strstr(buf, "__unsafe extern int32_t fn_1(int32_t x, char *_Nullable") != nullptr);
    CHECK(strstr(buf, "__unsafe extern int32_t fn_202311(int32_t x);") != nullptr);

    const char *bad_path = "build/tests/pp_wf_bindgen_bad.h";
    hdr = fopen(bad_path, "wb");
    CHECK(hdr != nullptr);
    fputs("#define BAD(a, b) a ## b\n"
          "#define USE(x) x x\n"
          "int USE(BAD(+, ;))(void);\n",
          hdr);
    CHECK(fclose(hdr) == 0);

    FILE *bad_out = tmpfile();
    CHECK(bad_out != nullptr);
    CHECK(!sc_run_bindgen(bad_path, bad_out));
    CHECK(ftell(bad_out) == 0);
    CHECK(fclose(bad_out) == 0);
}

static void test_p07_include_depth_and_paths(void) {
    /* Verify exact include depth bound (SC_PP_MAX_INCLUDE_DEPTH = 64):
     * depth 0 includes depth 1 ... includes depth 63 (64 files total) succeeds;
     * depth 63 including depth 64 fails deterministically with SC0020. */
    char dir_path[128] = "build/tests/pp_wf_p07";
    (void)mkdir("build", 0755);
    (void)mkdir("build/tests", 0755);
    (void)mkdir(dir_path, 0755);

    char path[256];
    /* Create chain inc_0.h -> inc_1.h -> ... -> inc_63.h (leaf). */
    for (uint32_t d = 0; d < SC_PP_MAX_INCLUDE_DEPTH; ++d) {
        snprintf(path, sizeof(path), "%s/inc_%u.h", dir_path, d);
        FILE *fp = fopen(path, "wb");
        CHECK(fp != nullptr);
        if (d + 1 < SC_PP_MAX_INCLUDE_DEPTH) {
            fprintf(fp, "#include \"inc_%u.h\"\n", d + 1);
        } else {
            fputs("int ok_leaf = 42;\n", fp);
        }
        CHECK(fclose(fp) == 0);
    }

    ScArena arena = {};
    sc_arena_init(&arena, 16384);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 128);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, nullptr);
    ScTokenVec out = {};
    sc_tokvec_init(&out);

    snprintf(path, sizeof(path), "%s/inc_0.h", dir_path);
    ScFileId root = sc_srcmgr_load_file(&srcmgr, path);
    CHECK(root != SC_FILE_NONE);
    CHECK(sc_preprocess_file(&arena, &srcmgr, &intern, &diag, root, nullptr, &out));
    CHECK(!sc_diag_has_errors(&diag));
    /* int ok_leaf = 42 ; EOF -> 6 tokens */
    CHECK(out.len == 6);
    CHECK(out.data[3].kind == SC_TOK_INT_LIT && out.data[3].int_val == 42);
    sc_tokvec_destroy(&out);

    /* Self-include cycle must terminate deterministically at depth 64 with SC0020. */
    snprintf(path, sizeof(path), "%s/self_cycle.h", dir_path);
    FILE *fp = fopen(path, "wb");
    CHECK(fp != nullptr);
    fputs("#include \"self_cycle.h\"\n", fp);
    CHECK(fclose(fp) == 0);

    FILE *diag_buf = tmpfile();
    CHECK(diag_buf != nullptr);
    ScDiagEngine cycle_diag = {};
    sc_diag_init(&cycle_diag, &srcmgr, diag_buf);
    ScTokenVec cycle_out = {};
    sc_tokvec_init(&cycle_out);
    ScFileId cycle_fid = sc_srcmgr_load_file(&srcmgr, path);
    CHECK(cycle_fid != SC_FILE_NONE);
    CHECK(!sc_preprocess_file(&arena, &srcmgr, &intern, &cycle_diag, cycle_fid, nullptr, &cycle_out));
    CHECK(sc_diag_has_errors(&cycle_diag));
    CHECK(fflush(diag_buf) == 0 && fseek(diag_buf, 0, SEEK_SET) == 0);
    char err_text[1024] = {};
    size_t n = fread(err_text, 1, sizeof(err_text) - 1, diag_buf);
    err_text[n] = '\0';
    CHECK(fclose(diag_buf) == 0);
    CHECK(strstr(err_text, "SC0020") != nullptr);
    sc_tokvec_destroy(&cycle_out);

    /* Oversized -I path must never silently truncate in sc_pp_join_path. */
    char long_dir[1100];
    memset(long_dir, 'a', sizeof(long_dir) - 1);
    long_dir[sizeof(long_dir) - 1] = '\0';
    char joined[1024];
    CHECK(!sc_pp_join_path(joined, sizeof(joined), long_dir, strlen(long_dir), "x.h"));
    CHECK(!sc_pp_join_path(joined, sizeof(joined), "dir", 3, ""));
    CHECK(sc_pp_join_path(joined, sizeof(joined), "dir", 3, "x.h"));
    CHECK(strcmp(joined, "dir/x.h") == 0);

    /* Empty #include "" and #include <> must fail with SC0024. */
    const char *bad_incs[] = {
        "#include \"\"\n",
        "#include <>\n",
        "#include\n",
    };
    for (size_t i = 0; i < sizeof(bad_incs) / sizeof(bad_incs[0]); ++i) {
        FILE *tf = tmpfile();
        CHECK(tf != nullptr);
        ScDiagEngine d = {};
        sc_diag_init(&d, &srcmgr, tf);
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        CHECK(!preprocess_str(bad_incs[i], &arena, &srcmgr, &intern, &d, &v));
        CHECK(sc_diag_has_errors(&d));
        CHECK(fflush(tf) == 0 && fseek(tf, 0, SEEK_SET) == 0);
        char buf[512] = {};
        size_t nb = fread(buf, 1, sizeof(buf) - 1, tf);
        buf[nb] = '\0';
        CHECK(fclose(tf) == 0);
        CHECK(strstr(buf, "SC0024") != nullptr);
        sc_tokvec_destroy(&v);
    }

    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
}

static void test_p07_directives_conds_crlf_eof(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 16384);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 128);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);

    /* 1. Exact SC_PP_MAX_IF_DEPTH (64) succeeds; 65 fails with SC0021. */
    char deep_ok[2048] = {};
    size_t off = 0;
    for (uint32_t d = 0; d < SC_PP_MAX_IF_DEPTH; ++d) {
        off += (size_t)snprintf(deep_ok + off, sizeof(deep_ok) - off, "#if 1\n");
    }
    off += (size_t)snprintf(deep_ok + off, sizeof(deep_ok) - off, "77\n");
    for (uint32_t d = 0; d < SC_PP_MAX_IF_DEPTH; ++d) {
        off += (size_t)snprintf(deep_ok + off, sizeof(deep_ok) - off, "#endif\n");
    }
    {
        ScDiagEngine d = {};
        sc_diag_init(&d, &srcmgr, nullptr);
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        CHECK(preprocess_str(deep_ok, &arena, &srcmgr, &intern, &d, &v));
        CHECK(!sc_diag_has_errors(&d));
        CHECK(v.len == 2 && v.data[0].kind == SC_TOK_INT_LIT && v.data[0].int_val == 77);
        sc_tokvec_destroy(&v);
    }

    char deep_bad[2100] = {};
    off = 0;
    for (uint32_t d = 0; d <= SC_PP_MAX_IF_DEPTH; ++d) {
        off += (size_t)snprintf(deep_bad + off, sizeof(deep_bad) - off, "#if 1\n");
    }
    for (uint32_t d = 0; d <= SC_PP_MAX_IF_DEPTH; ++d) {
        off += (size_t)snprintf(deep_bad + off, sizeof(deep_bad) - off, "#endif\n");
    }
    {
        FILE *tf = tmpfile();
        CHECK(tf != nullptr);
        ScDiagEngine d = {};
        sc_diag_init(&d, &srcmgr, tf);
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        CHECK(!preprocess_str(deep_bad, &arena, &srcmgr, &intern, &d, &v));
        CHECK(fflush(tf) == 0 && fseek(tf, 0, SEEK_SET) == 0);
        char buf[512] = {};
        size_t n = fread(buf, 1, sizeof(buf) - 1, tf);
        buf[n] = '\0';
        CHECK(fclose(tf) == 0);
        CHECK(strstr(buf, "SC0021") != nullptr);
        sc_tokvec_destroy(&v);
    }

    /* 2. Conditional-stack, malformed directive, #line, and #error rejection table. */
    const struct { const char *src; const char *code; } reject_cases[] = {
        { "#if 1\nint x;\n", "SC0026" },
        { "#ifdef FOO\n", "SC0026" },
        { "#else\n", "SC0022" },
        { "#elif 1\n", "SC0022" },
        { "#endif\n", "SC0023" },
        { "#if 1\n#else\n#else\n#endif\n", "SC0022" },
        { "#if 1\n#else\n#elif 1\n#endif\n", "SC0022" },
        { "#if 0\n#else\n#elif 1\n#endif\n", "SC0022" },
        { "#if 1\n#else extra\n#endif\n", "SC0029" },
        { "#if 1\n#endif extra\n", "SC0029" },
        { "#ifdef\n#endif\n", "SC0029" },
        { "#ifndef 123\n#endif\n", "SC0029" },
        { "#ifdef A B\n#endif\n", "SC0029" },
        { "#undef\n", "SC0029" },
        { "#undef 42\n", "SC0029" },
        { "#undef A B\n", "SC0029" },
        /* Names that no macro can have. */
        { "#define defined 1\n", "SC0029" },
        { "#undef defined\n", "SC0029" },
        { "#define __VA_ARGS__ 1\n", "SC0029" },
        { "#undef __VA_ARGS__\n", "SC0029" },
        { "#define __VA_OPT__(x) x\n", "SC0029" },
        { "#undef __VA_OPT__\n", "SC0029" },
        { "#error forced failure\n", "SC0029" },
        { "#bogus_directive 1\n", "SC0029" },
        { "#line\n", "SC0029" },
        { "#line 0\n", "SC0029" },
        { "#line \"no_num.sc\"\n", "SC0029" },
        { "#line 10 20\n", "SC0029" },
        { "#line 10U\n", "SC0029" },
        { "#embed \"\"\n", "SC0027" },
    };
    for (size_t i = 0; i < sizeof(reject_cases) / sizeof(reject_cases[0]); ++i) {
        FILE *tf = tmpfile();
        CHECK(tf != nullptr);
        ScDiagEngine d = {};
        sc_diag_init(&d, &srcmgr, tf);
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        CHECK(!preprocess_str(reject_cases[i].src, &arena, &srcmgr, &intern, &d, &v));
        CHECK(sc_diag_has_errors(&d));
        CHECK(fflush(tf) == 0 && fseek(tf, 0, SEEK_SET) == 0);
        char buf[512] = {};
        size_t n = fread(buf, 1, sizeof(buf) - 1, tf);
        buf[n] = '\0';
        CHECK(fclose(tf) == 0);
        CHECK(strstr(buf, reject_cases[i].code) != nullptr);
        sc_tokvec_destroy(&v);
    }

    /* 3. Valid #line, #pragma, skipped inactive directives, CRLF, and EOF boundaries. */
    const char *crlf_and_line =
        "#pragma once\r\n"
        "#define LN 42\r\n"
        "#define FN \"virtual.sc\"\r\n"
        "#line 10\r\n"
        "#line LN FN\r\n"
        "#\r\n"
        "#if 0\r\n"
        "#bogus_in_inactive\r\n"
        "#error skipped\r\n"
        "#ifdef\r\n"
        "#endif\r\n"
        "#elif 1\r\n"
        "int a = LN;\r\n"
        "#elif (1 / 0)\r\n"
        "int unreachable = 0;\r\n"
        "#else\r\n"
        "int also_unreachable = 0;\r\n"
        "#endif"; /* No trailing newline at EOF */
    {
        ScDiagEngine d = {};
        sc_diag_init(&d, &srcmgr, nullptr);
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        CHECK(preprocess_str(crlf_and_line, &arena, &srcmgr, &intern, &d, &v));
        CHECK(!sc_diag_has_errors(&d));
        /* int a = 42 ; EOF */
        CHECK(v.len == 6);
        CHECK(v.data[0].kind == SC_TOK_KW_INT);
        CHECK(v.data[1].kind == SC_TOK_IDENT && strcmp(sc_intern_str(&intern, v.data[1].sym), "a") == 0);
        CHECK(v.data[3].kind == SC_TOK_INT_LIT && v.data[3].int_val == 42);
        CHECK(v.data[5].kind == SC_TOK_EOF);
        sc_tokvec_destroy(&v);
    }

    /* 4. Empty input & EOF-without-newline directive edge cases. */
    const char *eof_edge_cases[] = {
        "",
        "#",
        "#define Z 9",
        "#line 1",
    };
    for (size_t i = 0; i < sizeof(eof_edge_cases) / sizeof(eof_edge_cases[0]); ++i) {
        ScDiagEngine d = {};
        sc_diag_init(&d, &srcmgr, nullptr);
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        CHECK(preprocess_str(eof_edge_cases[i], &arena, &srcmgr, &intern, &d, &v));
        CHECK(!sc_diag_has_errors(&d));
        CHECK(v.len == 1 && v.data[0].kind == SC_TOK_EOF);
        sc_tokvec_destroy(&v);
    }

    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
}

static void write_file(const char *path, const char *text) {
    FILE *fp = fopen(path, "wb");
    CHECK(fp != nullptr);
    CHECK(fputs(text, fp) >= 0 && fclose(fp) == 0);
}

/* What SRC, a file named PATH, expands to: the value of its only token, or the code of its error. */
static bool expands_to(const char *path, const char *src, const ScPpOptions *opts, uint64_t value,
                       const char *code) {
    ScArena arena = {};
    sc_arena_init(&arena, 16384);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 128);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    FILE *errors = tmpfile();
    CHECK(errors != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, errors);
    ScTokenVec out = {};
    sc_tokvec_init(&out);
    ScFileId root = sc_srcmgr_add_buffer(&srcmgr, path, src, strlen(src));
    bool ok = sc_preprocess_file(&arena, &srcmgr, &intern, &diag, root, opts, &out);
    char text[1024] = {};
    CHECK(fflush(errors) == 0 && fseek(errors, 0, SEEK_SET) == 0);
    text[fread(text, 1, sizeof(text) - 1, errors)] = '\0';
    CHECK(fclose(errors) == 0);
    bool as_expected = code != nullptr ? !ok && strstr(text, code) != nullptr :
                                         ok && out.len == 2 && out.data[0].kind == SC_TOK_INT_LIT &&
                                             out.data[0].int_val == value;
    if (!as_expected) fprintf(stderr, "source %s:\n%s\nerrors:\n%s\n", path, src, text);
    sc_tokvec_destroy(&out);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    return as_expected;
}

/* C23 6.10.2: #elifdef and #elifndef choose a group as #elif does. */
static void test_elifdef(void) {
    static const struct { const char *src; uint64_t value; const char *code; } CASES[] = {
        { "#define X\n#if 0\n1\n#elifdef X\n2\n#else\n3\n#endif\n", 2, nullptr },
        { "#if 0\n1\n#elifdef X\n2\n#else\n3\n#endif\n", 3, nullptr },
        { "#if 0\n1\n#elifndef X\n2\n#else\n3\n#endif\n", 2, nullptr },
        { "#define X\n#if 0\n1\n#elifndef X\n2\n#else\n3\n#endif\n", 3, nullptr },
        { "#define X\n#if 1\n1\n#elifdef X\n2\n#endif\n", 1, nullptr },
        { "#define X\n#if 0\n1\n#elifdef X\n2\n#elifdef X\n3\n#elif 1\n4\n#endif\n", 2, nullptr },
        { "#ifdef X\n1\n#elifdef Y\n2\n#elif 1\n4\n#endif\n", 4, nullptr },
        { "#define X\n#if 0\n#if 0\n1\n#elifdef X\n2\n#endif\n#else\n3\n#endif\n", 3, nullptr },
        { "#if 1\n1\n#elifdef\n#elifdef 1 2\n#endif\n", 1, nullptr }, /* Not read once a group is taken, as #elif. */
        { "#elifdef X\n", 0, "SC0022" },
        { "#elifndef X\n", 0, "SC0022" },
        { "#if 0\n#else\n#elifdef X\n#endif\n", 0, "SC0022" },
        { "#if 0\n#elifdef\n#endif\n", 0, "SC0029" },
        { "#if 0\n#elifdef X Y\n#endif\n", 0, "SC0029" },
        { "#if 0\n#elifndef 1\n#endif\n", 0, "SC0029" },
    };
    bool ok = true;
    for (size_t i = 0; i < sizeof CASES / sizeof CASES[0]; ++i) {
        ok &= expands_to("elif.sc", CASES[i].src, nullptr, CASES[i].value, CASES[i].code);
    }
    CHECK(ok);
}

/* A directory is not a header, and a quoted header is looked for beside the file that names it first. */
static void test_include_search(void) {
    static const char *const DIRS[] = { "build", "build/tests", "build/tests/pp_wf_include", "src", "dir", "dir/both.h",
                                        "dir/sub.h", "inc" };
    char home[4096];
    CHECK(getcwd(home, sizeof home) != nullptr);
    for (size_t i = 0; i < sizeof DIRS / sizeof DIRS[0]; ++i) {
        (void)mkdir(DIRS[i], 0755);
        if (i == 2) CHECK(chdir(DIRS[i]) == 0);
    }
    write_file("inc/both.h", "1\n");
    write_file("inc/near.h", "2\n");
    write_file("inc/assert.h", "3\n");
    write_file("src/near.h", "4\n");
    write_file("near.h", "5\n");
    write_file("src/assert.h", "6\n");
    write_file("assert.h", "7\n");
    write_file("src/safec23.h", "8\n");
    write_file("src/string.h", "#include <string.h>\n9\n");
    /* Names whose first or last byte makes another token with the `<` or the `>`. */
    write_file("inc/a:", "11\n");
    write_file("inc/a%", "12\n");
    write_file("inc/:a", "13\n");
    write_file("inc/%a", "14\n");
    write_file("inc/::", "15\n");
    write_file("inc/a-", "16\n");
    write_file("inc/<a", "17\n");
    const char *const dirs[] = { "dir", "inc" };
    const ScPpOptions two = { .include_dirs = dirs, .include_dir_count = 2 };
    const ScPpOptions tu = { .tu_include_dirs = dirs, .tu_include_dir_count = 2 };
    bool ok = true;
    static const struct { const char *path, *src; uint64_t value; const char *code; } CASES[] = {
        { "a.sc", "#include \".\"\n", 0, "SC0025" },
        { "src/a.sc", "#include \".\"\n", 0, "SC0025" },
        { "a.sc", "#include \"sub.h\"\n", 0, "SC0025" },
        { "a.sc", "#embed \"dir\"\n", 0, "SC0028" },
        { "a.sc", "#include \"both.h\"\n", 1, nullptr },
        { "src/a.sc", "#include <both.h>\n", 1, nullptr },
        { "src/a.sc", "#include \"near.h\"\n", 4, nullptr },
        { "a.sc", "#include \"near.h\"\n", 5, nullptr },
        { "./a.sc", "#include \"near.h\"\n", 5, nullptr },
        { "src/a.sc", "#include \"assert.h\"\n", 6, nullptr },
        { "a.sc", "#include \"assert.h\"\n", 7, nullptr },
        { "src/a.sc", "#define H \"assert.h\"\n#include H\n", 6, nullptr },
        { "src/a.sc", "#include <assert.h>\n1\n", 1, nullptr },
        { "dir/a.sc", "#include \"assert.h\"\n1\n", 1, nullptr },   /* None beside it: the built-in one, not inc/. */
        { "src/a.sc", "#include \"safec23.h\"\n1\n", 1, nullptr },   /* Always the built-in one. */
        { "src/a.sc", "#include \"string.h\"\n", 9, nullptr },
        { "src/a.sc", "#include \"stdint.h\"\nINT8_MAX\n", 127, nullptr },
        { "a.sc", "#include <a:>\n", 11, nullptr },
        { "a.sc", "#include <a%>\n", 12, nullptr },
        { "a.sc", "#include <:a>\n", 13, nullptr },
        { "a.sc", "#include <%a>\n", 14, nullptr },
        { "a.sc", "#include <::>\n", 15, nullptr },
        { "a.sc", "#include <a->\n", 16, nullptr },
        { "a.sc", "#include <<a>\n", 17, nullptr },
        { "a.sc", "#include <\\\n:a>\n", 13, nullptr },
        { "a.sc", "#inc\\\nlude <a\\\r\n:>\r\n", 11, nullptr },
        { "src/a.sc", "#include \"str\\\ning.h\"\n", 9, nullptr },
        { "a.sc", "%:define H <a:>\n%:include H\n", 11, nullptr },
        { "a.sc", "#include <a->b>\n", 0, "SC0024" },
        { "a.sc", "#include <a>>\n", 0, "SC0024" },
        { "a.sc", "#include <a:> 1\n", 0, "SC0024" },
        { "a.sc", "#include <:>\n", 0, "SC0025" },
        { "a.sc", "#include <:\n", 0, "SC0024" },
    };
    for (size_t i = 0; i < sizeof CASES / sizeof CASES[0]; ++i) {
        ok &= expands_to(CASES[i].path, CASES[i].src, &two, CASES[i].value, CASES[i].code);
        ok &= expands_to(CASES[i].path, CASES[i].src, &tu, CASES[i].value, CASES[i].code);
    }
    CHECK(ok);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    CHECK(sc_srcmgr_load_file(&srcmgr, "dir") == SC_FILE_NONE && srcmgr.count == 0);
    write_file("empty.h", "");
    CHECK(sc_srcmgr_load_file(&srcmgr, "empty.h") == 1 && sc_srcmgr_get(&srcmgr, 1)->len == 0);
    sc_srcmgr_destroy(&srcmgr);
    CHECK(chdir(home) == 0);
}

/* A character has the same value in #if as in code: that of char on the target. */
static void test_char_values(void) {
    static const struct { const char *triple; bool is_signed; } TARGETS[] = {
        { "x86_64-linux-gnu", true }, { "aarch64-linux-gnu", false }, { "x86_64-windows-msvc", true },
        { "aarch64-macos", true }, { "x86_64-macos", true },
        { nullptr, (char)-1 < 0 }, /* The host, as without --target. */
    };
    static const char *const FORMS[] = { "#if '%s' != %d\n#error\n#endif\n", "#if 0\n#elif '%s' != %d\n#error\n#endif\n",
                                         "#define C '%s'\n#if C != %d\n#error\n#endif\n#undef C\n" };
    const char *const one = "build/tests/pp_wf_one.bin";
    write_file(one, "A");
    bool ok = true;
    for (size_t t = 0; t < sizeof TARGETS / sizeof TARGETS[0]; ++t) {
        ScTargetInfo target = {};
        const ScPpOptions opts = { .target = &target };
        if (TARGETS[t].triple != nullptr) CHECK(sc_target_parse(TARGETS[t].triple, &target));
        const ScPpOptions *const with = TARGETS[t].triple != nullptr ? &opts : nullptr;
        static char src[65536];
        size_t len = 0;
        for (int byte = 0; byte < 256; ++byte) {
            char text[8];
            const int value = TARGETS[t].is_signed && byte > 127 ? byte - 256 : byte;
            for (size_t f = 0; f < sizeof FORMS / sizeof FORMS[0]; ++f) {
                snprintf(text, sizeof text, "\\x%02x", (unsigned)byte);
                len += (size_t)snprintf(src + len, sizeof src - len, FORMS[f], text, value);
                CHECK(len < sizeof src);
            }
            if (byte < 128) continue; /* The byte itself, without an escape. */
            snprintf(text, sizeof text, "%c", byte);
            len += (size_t)snprintf(src + len, sizeof src - len, FORMS[0], text, value);
            CHECK(len < sizeof src);
        }
        snprintf(src + len, sizeof src - len, "1\n");
        ok &= expands_to("char.sc", src, with, 1, nullptr);
        ok &= expands_to("char.sc", "#embed \"build/tests/pp_wf_one.bin\" limit('\\x80')\n", with, 'A',
                         TARGETS[t].is_signed ? "SC0030" : nullptr);
    }
    CHECK(remove(one) == 0);
    CHECK(ok);
}

/* A float literal is HEAD, then PAD COUNT times, then TAIL. Every digit counts,
 * however long it is: the lexer once cut the text at 127 characters. */
static void test_long_float_literals(void) {
    const struct { const char *head, *pad; size_t count; const char *tail; double expect; bool f32; } cases[] = {
        { "1.",   "0",  122,  "e10",     1e10,   false }, /* 127 characters. */
        { "1.",   "0",  123,  "e10",     1e10,   false },
        { "1.",   "0",  124,  "e10",     1e10,   false },
        { "1",    "0",  130,  ".0e-130", 1.0,    false },
        { "1",    "0",  140,  ".0",      1e140,  false },
        { "0.",   "0",  140,  "1",       1e-141, false },
        { "1.",   "0",  130,  "e10f",    1e10,   true },
        { "1.0",  "'0", 130,  "e10",     1e10,   false },
        { "1.",   "0",  5000, "e10",     1e10,   false },
        /* Halfway between two doubles but for the last digit, which rounds it up. */
        { "1.00000000000000011102230246251565404236316680908203125", "0", 90, "1", 0x1.0000000000001p0, false },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        size_t head = strlen(cases[i].head), pad = strlen(cases[i].pad), tail = strlen(cases[i].tail);
        size_t len = head + pad * cases[i].count + tail;
        char *src = malloc(len);
        CHECK(src != nullptr);
        memcpy(src, cases[i].head, head);
        for (size_t k = 0; k < cases[i].count; ++k) memcpy(src + head + k * pad, cases[i].pad, pad);
        memcpy(src + len - tail, cases[i].tail, tail);

        ScArena arena = {};
        sc_arena_init(&arena, 4096);
        ScInterner intern = {};
        sc_intern_init(&intern, &arena, 64);
        ScSourceManager srcmgr = {};
        sc_srcmgr_init(&srcmgr);
        ScDiagEngine diag = {};
        sc_diag_init(&diag, &srcmgr, nullptr);
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        CHECK(sc_lex_file(&srcmgr, &intern, &diag, sc_srcmgr_add_buffer(&srcmgr, "float.sc", src, len), &v));
        CHECK(v.len == 2 && v.data[0].kind == SC_TOK_FLOAT_LIT && v.data[0].span.len == len);
        CHECK(v.data[0].float_is_f32 == cases[i].f32);
        if (v.data[0].float_val != cases[i].expect) {
            fprintf(stderr, "FAIL [pp_wf_test]: float literal %zu (%zu characters) is %.17g, not %.17g\n",
                    i, len, v.data[0].float_val, cases[i].expect);
            exit(1);
        }
        sc_tokvec_destroy(&v);
        sc_srcmgr_destroy(&srcmgr);
        sc_intern_destroy(&intern);
        sc_arena_destroy(&arena);
        free(src);
    }
}

/* Preprocess SRC and return its diagnostics as text, which the caller frees. */
static char *float_diagnostics(const char *src, bool *ok, ScTokenVec *out) {
    ScArena arena = {};
    sc_arena_init(&arena, 4096);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 64);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    FILE *file = tmpfile();
    CHECK(file != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, file);
    *ok = preprocess_str(src, &arena, &srcmgr, &intern, &diag, out);
    CHECK(*ok == !sc_diag_has_errors(&diag));
    CHECK(fflush(file) == 0 && fseek(file, 0, SEEK_SET) == 0);
    char *text = calloc(1, 4096);
    CHECK(text != nullptr);
    CHECK(fread(text, 1, 4095, file) < 4095);
    CHECK(fclose(file) == 0);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
    return text;
}

/* A malformed float stays a preprocessing number, which '##' can complete and '#' can spell.
 * One that is left after preprocessing is an error. */
static void test_malformed_float_literals(void) {
    static const char *const MALFORMED[] = {
        /* No digits in the exponent. */
        "1e", "1E", "1e+", "1e-", "1.0e", "1.0e+", "1.e", "09e", "1ef", "1e+f",
        "0x1p", "0x1P", "0x1p+", "0x1p-", "0x1.8p", "0x1.8p+",
        /* A separator at the end. */
        "1.5'", "1e5'", "1.0'f", "1e5'f", "1.0'L",
        /* A separator next to the point, the exponent letter or the sign. */
        "1.'5", "1'.5", "1.'", "1'.", "1.'e5", "1.5'e5", "1e'5", "1e+'5", "1e-'5", "1'e5",
        "0x1.'8p3", "0x1'.8p3", "0x1.8'p3", "0x1.8p'3", "0x1.8p+'3",
        /* Two separators in a row. */
        "1''0.5", "1.0''5", "1e1''0", "1''0e5",
        /* No digits in the significand, and suffixes that floats do not have. */
        "0x.p0", "0xp0", "1.5fu", "1.5f3", "1.5ll", "1.5ff", "1.5u",
    };
    for (size_t i = 0; i < sizeof(MALFORMED) / sizeof(MALFORMED[0]); ++i) {
        char src[128];
        bool ok = false;
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        snprintf(src, sizeof(src), "before %s ;\n", MALFORMED[i]);
        char *text = float_diagnostics(src, &ok, &v);
        if (ok || strstr(text, "error[SC0029]: invalid numeric literal after preprocessing") == nullptr) {
            fprintf(stderr, "FAIL [pp_wf_test]: '%s' was not rejected with SC0029\n%s", MALFORMED[i], text);
            exit(1);
        }
        free(text);
        sc_tokvec_destroy(&v);

        /* The scanner takes the whole literal as one token and goes on after it. */
        ScArena arena = {};
        sc_arena_init(&arena, 4096);
        ScInterner intern = {};
        sc_intern_init(&intern, &arena, 64);
        ScSourceManager srcmgr = {};
        sc_srcmgr_init(&srcmgr);
        ScDiagEngine diag = {};
        sc_diag_init(&diag, &srcmgr, nullptr);
        ScTokenVec raw = {};
        sc_tokvec_init(&raw);
        CHECK(sc_lex_file(&srcmgr, &intern, &diag, sc_srcmgr_add_buffer(&srcmgr, "float.sc", src, strlen(src)), &raw));
        CHECK(!sc_diag_has_errors(&diag));
        CHECK(raw.len == 4 && raw.data[1].kind == SC_TOK_PP_NUMBER && raw.data[2].kind == SC_TOK_SEMI);
        CHECK(raw.data[1].span.len == strlen(MALFORMED[i]));
        sc_tokvec_destroy(&raw);
        sc_srcmgr_destroy(&srcmgr);
        sc_intern_destroy(&intern);
        sc_arena_destroy(&arena);

        /* A group that is skipped may hold one. */
        snprintf(src, sizeof(src), "#if 0\n%s ;\n#endif\n7\n", MALFORMED[i]);
        sc_tokvec_init(&v);
        free(float_diagnostics(src, &ok, &v));
        CHECK(ok && v.len == 2 && v.data[0].kind == SC_TOK_INT_LIT && v.data[0].int_val == 7);
        sc_tokvec_destroy(&v);
    }

    /* The end of the input can come right after any part of a literal. */
    static const char *const AT_END[] = { "1e", "1e+", "1.5'", "1.'", "1'.", "1e5'", "1e'" };
    for (size_t i = 0; i < sizeof(AT_END) / sizeof(AT_END[0]); ++i) {
        bool ok = true;
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        char *text = float_diagnostics(AT_END[i], &ok, &v);
        CHECK(!ok && strstr(text, "SC0029") != nullptr);
        free(text);
        sc_tokvec_destroy(&v);
    }

    /* A hexadecimal number ends before a quote that no digit follows, so the quote opens a character. */
    static const struct { const char *src, *code; } HEX_QUOTE[] = {
        { "0x1.8p3';\n", "SC0102" },
        { "0x1.0''8p3;\n", "SC0029" },
    };
    for (size_t i = 0; i < sizeof(HEX_QUOTE) / sizeof(HEX_QUOTE[0]); ++i) {
        bool ok = true;
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        char *text = float_diagnostics(HEX_QUOTE[i].src, &ok, &v);
        CHECK(!ok && strstr(text, HEX_QUOTE[i].code) != nullptr);
        free(text);
        sc_tokvec_destroy(&v);
    }

    /* '##' completes a malformed literal, and '#' spells it. */
    {
        bool ok = false;
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        char *text = float_diagnostics("#define CAT(a, b) a ## b\n#define XCAT(a, b) CAT(a, b)\n#define STR(x) #x\n"
                                       "CAT(1e, 5) XCAT(CAT(1.5e, -), 1) STR(1e+) STR(1'.5)\n", &ok, &v);
        CHECK(ok && text[0] == '\0' && v.len == 5);
        CHECK(v.data[0].kind == SC_TOK_FLOAT_LIT && v.data[0].float_val == 1e5);
        CHECK(v.data[1].kind == SC_TOK_FLOAT_LIT && v.data[1].float_val == 0.15);
        CHECK(v.data[2].kind == SC_TOK_STR_LIT && v.data[3].kind == SC_TOK_STR_LIT);
        free(text);
        sc_tokvec_destroy(&v);
    }
}

static void test_valid_float_literals(void) {
    static const struct { const char *text; double expect; bool f32; } VALID[] = {
        { "1.0", 1.0, false }, { "1.", 1.0, false }, { "1.f", 1.0, true }, { "1.e5", 1e5, false },
        { "1e5", 1e5, false }, { "1E+5", 1e5, false }, { "1.5e-3", 1.5e-3, false }, { "0.5", 0.5, false },
        { "0e0", 0.0, false }, { "1.5L", 1.5, false }, { "1.5F", 1.5, true }, { "0.1f", (double)0.1f, true },
        { "09.5", 9.5, false }, { "09e1", 90.0, false }, { "0'9.5", 9.5, false },
        { "1'000.5", 1000.5, false }, { "1.2'5", 1.25, false }, { "1e1'0", 1e10, false },
        { "1'000.000'5e+1'0f", (double)1000.0005e+10f, true },
        { "1e400", (double)INFINITY, false }, /* Overflow is not an error. */
    };
    for (size_t i = 0; i < sizeof(VALID) / sizeof(VALID[0]); ++i) {
        char src[128];
        bool ok = false;
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        snprintf(src, sizeof(src), "%s ;\n", VALID[i].text);
        char *text = float_diagnostics(src, &ok, &v);
        if (!ok || v.len != 3 || v.data[0].kind != SC_TOK_FLOAT_LIT || v.data[1].kind != SC_TOK_SEMI ||
            v.data[0].span.len != strlen(VALID[i].text) || v.data[0].float_is_f32 != VALID[i].f32 ||
            v.data[0].float_val != VALID[i].expect) {
            fprintf(stderr, "FAIL [pp_wf_test]: valid float '%s'\n%s", VALID[i].text, text);
            exit(1);
        }
        free(text);
        sc_tokvec_destroy(&v);
    }

    /* Two points or more after a number are not its decimal point. */
    static const struct { const char *text; size_t count; ScTokKind kinds[4]; } POINTS[] = {
        { "1..2", 3, { SC_TOK_INT_LIT, SC_TOK_DOTDOT, SC_TOK_INT_LIT } },
        { "1e1..2", 3, { SC_TOK_FLOAT_LIT, SC_TOK_DOTDOT, SC_TOK_INT_LIT } },
        { "1....", 3, { SC_TOK_INT_LIT, SC_TOK_ELLIPSIS, SC_TOK_DOT } },
        { ".5", 2, { SC_TOK_DOT, SC_TOK_INT_LIT } },
    };
    for (size_t i = 0; i < sizeof(POINTS) / sizeof(POINTS[0]); ++i) {
        bool ok = false;
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        free(float_diagnostics(POINTS[i].text, &ok, &v));
        CHECK(ok && v.len == POINTS[i].count + 1);
        for (size_t k = 0; k < POINTS[i].count; ++k) CHECK(v.data[k].kind == POINTS[i].kinds[k]);
        sc_tokvec_destroy(&v);
    }

    /* The lexer has no hexadecimal floats. It refuses them, and never reads one as another number. */
    static const char *const HEX[] = { "0x1p3", "0x1p-3f", "0x1.8p3", "0x.8p1", "0x1'0.8'0p+1'0" };
    for (size_t i = 0; i < sizeof(HEX) / sizeof(HEX[0]); ++i) {
        bool ok = true;
        ScTokenVec v = {};
        sc_tokvec_init(&v);
        char *text = float_diagnostics(HEX[i], &ok, &v);
        CHECK(!ok && strstr(text, "SC0029") != nullptr);
        free(text);
        sc_tokvec_destroy(&v);
    }
}

/* A preprocessor run of its own over SRC, which must succeed. */
typedef struct PpRun {
    ScArena arena;
    ScInterner intern;
    ScSourceManager srcmgr;
    ScDiagEngine diag;
    ScTokenVec out;
} PpRun;

static void pp_run(PpRun *r, const char *src) {
    *r = (PpRun){};
    sc_arena_init(&r->arena, 16384);
    sc_intern_init(&r->intern, &r->arena, 64);
    sc_srcmgr_init(&r->srcmgr);
    sc_diag_init(&r->diag, &r->srcmgr, nullptr);
    sc_tokvec_init(&r->out);
    CHECK(preprocess_str(src, &r->arena, &r->srcmgr, &r->intern, &r->diag, &r->out));
    CHECK(!sc_diag_has_errors(&r->diag));
}

static void pp_run_end(PpRun *r) {
    sc_tokvec_destroy(&r->out);
    sc_srcmgr_destroy(&r->srcmgr);
    sc_intern_destroy(&r->intern);
    sc_arena_destroy(&r->arena);
}

/* H300(...) calls H299(...) and so on, and every call gives each token of the argument a
 * larger hide set. The work limit counts tokens and not hide sets, so when each token
 * built its own union this took most of nine seconds. */
static void test_deep_macro_chain(void) {
    static constexpr unsigned LEVELS = 300, WIDTH = 1000;
    static constexpr size_t CAP = 40 * (LEVELS + 1) + 8 * WIDTH + 32;
    char *src = malloc(CAP);
    CHECK(src != nullptr);
    int n = snprintf(src, CAP, "#define H0(x) x\n");
    for (unsigned k = 1; k <= LEVELS; ++k) n += snprintf(src + n, CAP - (size_t)n, "#define H%u(x) H%u(x)\n", k, k - 1);
    n += snprintf(src + n, CAP - (size_t)n, "H%u(", LEVELS);
    /* H7 without a parenthesis after it is no call. */
    for (unsigned i = 0; i < WIDTH; ++i) {
        n += i % 100 == 99 ? snprintf(src + n, CAP - (size_t)n, "H7 ") : snprintf(src + n, CAP - (size_t)n, "%u ", i);
    }
    n += snprintf(src + n, CAP - (size_t)n, ")\n");
    CHECK((size_t)n < CAP);

    PpRun r;
    const clock_t start = clock();
    pp_run(&r, src);
    const double seconds = (double)(clock() - start) / CLOCKS_PER_SEC;

    CHECK(r.out.len == WIDTH + 1 && r.out.data[WIDTH].kind == SC_TOK_EOF);
    for (unsigned i = 0; i < WIDTH; ++i) {
        const ScToken t = r.out.data[i];
        if (i % 100 == 99) CHECK(t.kind == SC_TOK_IDENT && strcmp(sc_intern_str(&r.intern, t.sym), "H7") == 0);
        else CHECK(t.kind == SC_TOK_INT_LIT && t.int_val == i);
    }
    if (seconds >= 1.0) fprintf(stderr, "%u macros took %.2f s of processor time\n", LEVELS, seconds);
    CHECK(seconds < 1.0);
    pp_run_end(&r);
    free(src);
}

/* What `#` makes of the macros in EXPR once they are expanded. */
static void check_expanded_text(const char *expr, const char *expected) {
    static const char MACROS[] =
        "#define S(...) #__VA_ARGS__\n"
        "#define X(...) S(__VA_ARGS__)\n"
        "#define NONE\n"
        "#define ID(x) x\n"
        "#define END(x) a x\n"
        "#define END2(x, y) a x y\n"
        "#define ENDS(x) a x x\n"
        "#define REST(...) a __VA_ARGS__\n"
        "#define OPT(...) a __VA_OPT__(z)\n"
        "#define ONLY2(x, y) x y\n"
        "#define MIDDLE(x) a x b\n"
        "#define FIRST(x) x b\n"
        "#define TIGHT(x) a[x]x\n"
        "#define OBJECT a NONE\n"
        "#define OPT_STR(...) a #__VA_OPT__(z)\n"
        "#define OPT_PASTE(...) a b##__VA_OPT__(z)\n"
        /* Hide sets: SELF and LOOP are hidden in their own expansion and nowhere else. */
        "#define SELF SELF 1\n"
        "#define LOOP LOOP 2\n"
        "#define TWICE(x, y) x y x y\n"
        "#define MIXED(x, y) x SELF y LOOP x\n";
    char src[2048];
    const int length = snprintf(src, sizeof src, "%s%s\n", MACROS, expr);
    CHECK(length > 0 && (size_t)length < sizeof src);
    PpRun r;
    pp_run(&r, src);
    CHECK(r.out.len == 2 && r.out.data[0].kind == SC_TOK_STR_LIT);
    const char *text = sc_intern_str(&r.intern, r.out.data[0].sym);
    if (strcmp(text, expected) != 0) fprintf(stderr, "%s is \"%s\", not \"%s\"\n", expr, text, expected);
    CHECK(strcmp(text, expected) == 0);
    pp_run_end(&r);
}

static void test_space_after_expansion(void) {
    static const struct { const char *expr, *expected; } CASES[] = {
        /* The macro ends in nothing, with space before it. These lost the space. */
        { "X(END()c)", "a c" },
        { "X(END(),c)", "a ,c" },
        { "X(END(NONE)c)", "a c" },
        { "X(END2(,)c)", "a c" },
        { "X(ENDS()c)", "a c" },
        { "X(REST()c)", "a c" },
        { "X(REST(END(),)c)", "a a ,c" },
        { "X(OPT()c)", "a c" },
        { "X(-ONLY2(,)c)", "- c" },
        { "X((END())c)", "(a )c" },
        /* These were right, and are the same. */
        { "X(END(z)c)", "a zc" },
        { "X(END() c)", "a c" },
        { "X(END())", "a" },
        { "X(ID(END())c)", "ac" }, /* An argument does not end in space, also in filcc. */
        { "X(END(END())c)", "a ac" },
        { "X(OPT(1)c)", "a zc" },
        { "X(MIDDLE()c)", "a bc" },
        { "X(-FIRST())", "-b" },
        { "X(- FIRST())", "- b" },
        { "X(TIGHT()c)", "a[]c" },
        { "X(OBJECT,c)", "a ,c" },
        { "X(-ID()c)", "-c" },
        { "X(- ID()c)", "- c" },
        { "X(a NONE,c)", "a ,c" },
        { "X(a+NONE+c)", "a++c" },
        { "S(END()c)", "END()c" },
        { "S( a   b,c )", "a b,c" },
        /* No space comes from #__VA_OPT__ or ##__VA_OPT__ at the end. filcc has one after the first. */
        { "X(OPT_STR()c)", "a \"\"c" },
        { "X(OPT_STR(1)c)", "a \"z\"c" },
        { "X(OPT_PASTE()c)", "a bc" },
    };
    for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) check_expanded_text(CASES[i].expr, CASES[i].expected);
}

/* Neighbors with different hide sets, or none, must not get each other's. */
static void test_mixed_hide_sets(void) {
    check_expanded_text("X(TWICE(SELF, LOOP))", "SELF 1 LOOP 2 SELF 1 LOOP 2");
    check_expanded_text("X(TWICE(SELF 5, LOOP))", "SELF 1 5 LOOP 2 SELF 1 5 LOOP 2");
    check_expanded_text("X(MIXED(SELF, LOOP))", "SELF 1 SELF 1 LOOP 2 LOOP 2 SELF 1");
    check_expanded_text("X(MIXED(LOOP, SELF))", "LOOP 2 SELF 1 SELF 1 LOOP 2 LOOP 2");
}

int main(void) {
    test_long_float_literals();
    test_malformed_float_literals();
    test_valid_float_literals();
    test_arena_monotonicity();
    test_pure_decimal_and_text();
    test_transactional_arg_cache();
    test_frame_depth();
    test_hide_set_reuse();
    test_predefined_macros_and_deep_recursion();
    test_bindgen_roundtrip();
    test_p07_include_depth_and_paths();
    test_p07_directives_conds_crlf_eof();
    test_elifdef();
    test_include_search();
    test_char_values();
    test_deep_macro_chain();
    test_space_after_expansion();
    test_mixed_hide_sets();
    puts("PASS [pp_wf_test] monotonic arena, pure sc_pp_text, transactional arg cache, WF recursion, bindgen, P07 directives");
    return 0;
}

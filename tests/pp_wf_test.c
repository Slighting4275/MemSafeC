/* Focused white-box + black-box invariant test for refactored src/front/pp.c
 * and bindgen integration:
 *  - ScPpArena monotonicity across multi-chunk growth
 *  - Pure uint64_t decimal formatting (sc_pp_format_u64) & strictly pure sc_pp_text
 *  - Transactional sc_pp_expand_arg (failed child never sets expanded=true or leaks tokens)
 *  - WF_tok checks on pasted, stringified, predefined, and deeply nested recursive tokens
 *  - End-to-end sc_preprocess_file and sc_run_bindgen success & failure paths
 */
#include "../src/front/pp.c"

#include "tools/bindgen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void fail_at(const char *expr, int line) {
    fprintf(stderr, "FAIL [pp_wf_test:%d]: %s\n", line, expr);
    exit(1);
}

#define CHECK(cond) do { if (!(cond)) fail_at(#cond, __LINE__); } while (0)

static bool ptr_in_pp_arena(const ScPpArena *arena, const void *ptr, size_t len) {
    if (ptr == nullptr) return false;
    const uint8_t *p = (const uint8_t *)ptr;
    for (const ScPpChunk *c = arena->head; c != nullptr; c = c->next) {
        if (p >= c->data && p <= c->data + c->used) {
            size_t rem = (size_t)((c->data + c->used) - p);
            if (len <= rem) return true;
        }
    }
    return false;
}

static void check_wf_token(const ScPpState *pp, ScPpToken tok) {
    if (tok.token.kind != SC_TOK_EOF) {
        if (tok.generated.data != nullptr) {
            CHECK(ptr_in_pp_arena(&pp->pp_arena, tok.generated.data, tok.generated.len + 1));
            CHECK(tok.generated.data[tok.generated.len] == '\0');
        } else {
            const ScSourceFile *f = sc_srcmgr_get(pp->srcmgr, tok.spelling.file_id);
            CHECK(f != nullptr);
            size_t off = ((size_t)tok.token.spelling_offset_hi << 32) | tok.spelling.offset;
            size_t len = ((size_t)tok.token.spelling_len_hi << 32) | tok.spelling.len;
            CHECK(off <= f->len && len <= f->len - off);
        }
    }
    size_t hops = 0;
    for (const ScPpHide *h = tok.hide; h != nullptr; h = h->next) {
        CHECK(ptr_in_pp_arena(&pp->pp_arena, h, sizeof(ScPpHide)));
        CHECK(++hops < 4096);
    }
}

static void test_arena_monotonicity(void) {
    ScPpArena arena = {};
    char *first = sc_pp_arena_alloc_bytes(&arena, 64);
    memcpy(first, "alpha-payload", 14);
    const ScPpChunk *first_chunk = arena.head;

    /* Force multiple new chunks (> 3 * 4096 bytes). */
    for (int i = 0; i < 64; ++i) {
        char *blk = sc_pp_arena_alloc_bytes(&arena, 300);
        memset(blk, (char)('a' + (i % 26)), 300);
    }
    CHECK(arena.head != first_chunk);
    CHECK(ptr_in_pp_arena(&arena, first, 14));
    CHECK(memcmp(first, "alpha-payload", 14) == 0);

    /* Oversized single allocation (> SC_PP_ARENA_CHUNK_SIZE). */
    char *big = sc_pp_arena_alloc_bytes(&arena, 10000);
    memset(big, 'Z', 9999);
    big[9999] = '\0';
    CHECK(ptr_in_pp_arena(&arena, big, 10000));
    CHECK(memcmp(first, "alpha-payload", 14) == 0);

    sc_pp_arena_destroy(&arena);
    CHECK(arena.head == nullptr);
}

static void test_pure_decimal_and_text(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 4096);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 64);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, nullptr);

    ScPpState pp = {
        .srcmgr = &srcmgr,
        .intern = &intern,
        .diag = &diag,
        .defined = sc_intern(&intern, "defined"),
        .va_args = sc_intern(&intern, "__VA_ARGS__"),
        .va_opt = sc_intern(&intern, "__VA_OPT__"),
    };

    const struct { uint64_t val; const char *expect; } cases[] = {
        { 0ULL, "0" },
        { 1ULL, "1" },
        { 202311ULL, "202311" },
        { (uint64_t)INT64_MAX, "9223372036854775807" },
        { UINT64_MAX, "18446744073709551615" },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        ScPpSlice s = sc_pp_format_u64(&pp.pp_arena, cases[i].val);
        CHECK(s.len == strlen(cases[i].expect));
        CHECK(memcmp(s.data, cases[i].expect, s.len + 1) == 0);
        CHECK(ptr_in_pp_arena(&pp.pp_arena, s.data, s.len + 1));
    }

    sc_pp_define_int(&pp, "__SAFEC23__", 1);
    sc_pp_define_int(&pp, "__STDC_VERSION__", 202311);

    /* Verify sc_pp_text is strictly read-only: zero interner or arena mutations. */
    uint32_t intern_before = intern.count;
    size_t arena_used_before = pp.pp_arena.head->used;
    const ScPpChunk *arena_head_before = pp.pp_arena.head;

    size_t idx = sc_pp_find_macro_index(&pp, sc_intern(&intern, "__STDC_VERSION__"));
    CHECK(idx != SC_PP_NO_MACRO);
    ScPpToken builtin_tok = {
        .token = pp.macros[idx].body[0],
        .spelling = pp.macros[idx].body[0].span,
        .generated = pp.macros[idx].builtin_spelling,
    };
    check_wf_token(&pp, builtin_tok);

    const ScPpState *cpp = &pp;
    ScPpSlice got = sc_pp_text(cpp, builtin_tok);
    CHECK(got.len == 6 && memcmp(got.data, "202311", 6) == 0);
    CHECK(intern.count == intern_before);
    CHECK(pp.pp_arena.head == arena_head_before);
    CHECK(pp.pp_arena.head->used == arena_used_before);

    free(pp.macros);
    sc_pp_arena_destroy(&pp.pp_arena);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
}

static void test_transactional_arg_cache(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 8192);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 64);
    ScSourceManager srcmgr = {};
    sc_srcmgr_init(&srcmgr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &srcmgr, nullptr);

    const char *src =
        "#define BAD(a, b) a ## b\n"
        "#define GOOD(x) x ## _ok\n"
        "ok1 ok2 BAD(+, ;) ok3\n"
        "GOOD(v)\n";
    ScFileId fid = sc_srcmgr_add_buffer(&srcmgr, "<cache-test>", src, strlen(src));

    ScTokenVec raw_file = {};
    sc_tokvec_init(&raw_file);
    CHECK(sc_lex_file(&srcmgr, &intern, &diag, fid, &raw_file));

    ScPpState pp = {
        .srcmgr = &srcmgr,
        .intern = &intern,
        .diag = &diag,
        .defined = sc_intern(&intern, "defined"),
        .va_args = sc_intern(&intern, "__VA_ARGS__"),
        .va_opt = sc_intern(&intern, "__VA_OPT__"),
    };

    /* Parse the two #define lines directly. */
    size_t pos = 0;
    for (int d = 0; d < 2; ++d) {
        CHECK(raw_file.data[pos].kind == SC_TOK_HASH);
        pos++;
        size_t start = pos;
        while (pos < raw_file.len && !raw_file.data[pos].at_bol) pos++;
        CHECK(sc_pp_parse_define(&pp, raw_file.data[start].span, raw_file.data + start + 1, pos - start - 1));
    }

    /* Line 3: "ok1 ok2 BAD(+, ;) ok3" -> emits ok1, ok2, then fails inside BAD. */
    size_t fail_start = pos++;
    while (pos < raw_file.len && raw_file.data[pos].kind != SC_TOK_EOF && !raw_file.data[pos].at_bol) pos++;
    size_t fail_end = pos;

    /* Line 4: "GOOD(v)" -> succeeds. */
    size_t ok_start = pos++;
    while (pos < raw_file.len && raw_file.data[pos].kind != SC_TOK_EOF && !raw_file.data[pos].at_bol) pos++;
    size_t ok_end = pos;

    ScPpTokens raw = {};
    for (size_t i = fail_start; i < fail_end; ++i) {
        sc_pp_push(&raw, (ScPpToken){ .token = raw_file.data[i], .spelling = raw_file.data[i].span });
    }
    size_t arg1_start = raw.len;
    for (size_t i = ok_start; i < ok_end; ++i) {
        sc_pp_push(&raw, (ScPpToken){ .token = raw_file.data[i], .spelling = raw_file.data[i].span });
    }

    ScMacroArg args[2] = {
        { .start = 0, .count = fail_end - fail_start },
        { .start = arg1_start, .count = ok_end - ok_start },
    };

    /* Failed expansion MUST NOT publish partial tokens or set expanded = true. */
    CHECK(!sc_pp_expand_arg(&pp, raw_file.data[fail_start].span, &raw, args, 0));
    CHECK(!args[0].expanded);
    CHECK(args[0].expansion.data == nullptr);
    CHECK(args[0].expansion.len == 0);
    CHECK(args[0].expansion.cap == 0);

    /* Successful expansion commits and every token satisfies WF_tok. */
    diag.error_count = 0;
    CHECK(sc_pp_expand_arg(&pp, raw_file.data[ok_start].span, &raw, args, 1));
    CHECK(args[1].expanded);
    CHECK(args[1].expansion.len == 1);
    check_wf_token(&pp, args[1].expansion.data[0]);
    CHECK(strcmp(sc_intern_str(&intern, args[1].expansion.data[0].token.sym), "v_ok") == 0);

    free(args[0].expansion.data);
    free(args[1].expansion.data);
    free(raw.data);
    free(pp.macros);
    sc_pp_arena_destroy(&pp.pp_arena);
    sc_tokvec_destroy(&raw_file);
    sc_srcmgr_destroy(&srcmgr);
    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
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

int main(void) {
    test_arena_monotonicity();
    test_pure_decimal_and_text();
    test_transactional_arg_cache();
    test_predefined_macros_and_deep_recursion();
    test_bindgen_roundtrip();
    puts("PASS [pp_wf_test] monotonic arena, pure sc_pp_text, transactional arg cache, WF recursion, bindgen");
    return 0;
}

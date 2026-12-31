/*
 * The C API of pp.h over the Safe C23 preprocessor core in pp.sc. This host
 * keeps ScPpState ownership, 4-tier include/#embed file resolution, <stdint.h>
 * shared builtin_file caching, sc_lex_file / ScTokenVec heap ownership,
 * pp_expand_host / pp_eval_host integration, Linux stack-floor probing,
 * diagnostic emission, and `#embed` byte token emission in C.
 *
 * build/safec23 links this file with selfhost/pp_sc.o. Stage 0 links pp.c.
 */

#include "front/pp.h"
#include "front/pp_eval.h"
#include "front/pp_expand.h"
#include "pp_sc.h" /* Generated from pp.sc by the bootstrap. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAME_TOK(name) static_assert((int)PP_TOK_##name == (int)SC_TOK_##name)
SAME_TOK(EOF);
SAME_TOK(IDENT);
SAME_TOK(INT_LIT);
SAME_TOK(FLOAT_LIT);
SAME_TOK(CHAR_LIT);
SAME_TOK(STR_LIT);
SAME_TOK(PP_NUMBER);
SAME_TOK(KW_AUTO);
SAME_TOK(KW_ELSE);
SAME_TOK(KW_IF);
SAME_TOK(KW_TRUE);
SAME_TOK(KW_BIT_CAST);
SAME_TOK(LPAREN);
SAME_TOK(RPAREN);
SAME_TOK(COMMA);
SAME_TOK(ELLIPSIS);
SAME_TOK(COLON);
SAME_TOK(QUESTION);
SAME_TOK(HASH);
SAME_TOK(HASH2);
SAME_TOK(PLUS);
SAME_TOK(MINUS);
SAME_TOK(STAR);
SAME_TOK(SLASH);
SAME_TOK(PERCENT);
SAME_TOK(AMP);
SAME_TOK(AMPAMP);
SAME_TOK(PIPE);
SAME_TOK(PIPEPIPE);
SAME_TOK(CARET);
SAME_TOK(TILDE);
SAME_TOK(BANG);
SAME_TOK(BANG_EQ);
SAME_TOK(EQEQ);
SAME_TOK(LT);
SAME_TOK(LT_EQ);
SAME_TOK(LSHIFT);
SAME_TOK(GT);
SAME_TOK(GT_EQ);
SAME_TOK(RSHIFT);
#undef SAME_TOK

#define SAME_EVAL(name) static_assert((int)PP_EVAL_##name == (int)SC_PP_EVAL_##name)
SAME_EVAL(INT);
SAME_EVAL(DECIMAL);
SAME_EVAL(CHAR);
SAME_EVAL(TRUE);
SAME_EVAL(NAME);
SAME_EVAL(DEFINED);
SAME_EVAL(FLOAT);
SAME_EVAL(LPAREN);
SAME_EVAL(RPAREN);
SAME_EVAL(QUESTION);
SAME_EVAL(COLON);
SAME_EVAL(BANG);
SAME_EVAL(TILDE);
SAME_EVAL(PIPEPIPE);
SAME_EVAL(AMPAMP);
SAME_EVAL(PIPE);
SAME_EVAL(CARET);
SAME_EVAL(AMP);
SAME_EVAL(EQEQ);
SAME_EVAL(BANG_EQ);
SAME_EVAL(LT);
SAME_EVAL(LT_EQ);
SAME_EVAL(GT);
SAME_EVAL(GT_EQ);
SAME_EVAL(LSHIFT);
SAME_EVAL(RSHIFT);
SAME_EVAL(PLUS);
SAME_EVAL(MINUS);
SAME_EVAL(STAR);
SAME_EVAL(SLASH);
SAME_EVAL(PERCENT);
SAME_EVAL(OTHER);
#undef SAME_EVAL

static_assert(sizeof(enum PpTokKind) == sizeof(ScTokKind));
static_assert(sizeof(enum PpEvalKind) == sizeof(ScPpEvalKind));
static_assert(sizeof(((struct PpTok){}).sym) == sizeof(ScSymId));
static_assert(sizeof(((struct PpCondStack){}).frames) / sizeof(((struct PpCondStack){}).frames[0]) == 64U);

typedef struct ScPpState {
    ScPpExpander *macros;
    ScSourceManager *srcmgr;
    ScInterner *intern;
    ScDiagEngine *diag;
    const ScPpOptions *opts;

    uint32_t include_depth;
    bool has_limits; /* <stdint.h> was included. */
    ScSymId defined;
    ScSymId va_args;
    ScSymId va_opt;
} ScPpState;

[[maybe_unused]] static constexpr uint32_t SC_PP_MAX_INCLUDE_DEPTH = 64;
[[maybe_unused]] static constexpr uint32_t SC_PP_MAX_IF_DEPTH = 64;
static_assert(sizeof(((struct PpCondStack){}).frames) / sizeof(((struct PpCondStack){}).frames[0]) == SC_PP_MAX_IF_DEPTH);

static struct PpTok sc_pp_tok_view(ScToken tok) {
    return (struct PpTok){
        .int_val = tok.kind == SC_TOK_INT_LIT || tok.kind == SC_TOK_CHAR_LIT ? tok.int_val : 0U,
        .sym = tok.sym,
        .kind = (enum PpTokKind)tok.kind,
        .int_long_count = tok.int_long_count,
        .int_is_unsigned = tok.int_is_unsigned,
        .int_is_decimal = tok.int_is_decimal,
        .at_bol = tok.at_bol,
        .has_leading_space = tok.has_leading_space,
    };
}

static struct PpReservedSyms sc_pp_reserved_syms(const ScPpState *pp) {
    return (struct PpReservedSyms){
        .defined_sym = pp->defined,
        .va_args_sym = pp->va_args,
        .va_opt_sym = pp->va_opt,
    };
}

static sc_slice_c_uint8_t sc_pp_cstr_slice(const char *s) {
    return (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)s, .len = strlen(s) };
}

static bool sc_pp_macro_error(ScPpState *pp, ScSpan span, const char *message) {
    sc_diag_error(pp->diag, "SC0029", span, message);
    return false;
}

static bool sc_pp_emit_macro_err(ScPpState *pp, enum PpMacroErr err, ScSpan span, const char *reserved_help) {
    switch (err) {
        case PP_MACRO_OK:
            return true;
        case PP_MACRO_NO_NAME:
            return sc_pp_macro_error(pp, span, "expected a macro name after #define");
        case PP_MACRO_NAME_DEFINED:
            sc_diag_emit(pp->diag, SC_DIAG_ERROR, "SC0029", span,
                         "'defined' cannot be used as a macro name", nullptr, 0, nullptr, reserved_help);
            return false;
        case PP_MACRO_NAME_VA_ARGS:
            sc_diag_emit(pp->diag, SC_DIAG_ERROR, "SC0029", span,
                         "'__VA_ARGS__' cannot be used as a macro name", nullptr, 0, nullptr, reserved_help);
            return false;
        case PP_MACRO_NAME_VA_OPT:
            sc_diag_emit(pp->diag, SC_DIAG_ERROR, "SC0029", span,
                         "'__VA_OPT__' cannot be used as a macro name", nullptr, 0, nullptr, reserved_help);
            return false;
        case PP_MACRO_BAD_PARAM:
            return sc_pp_macro_error(pp, span, "expected a macro parameter name or '...'");
        case PP_MACRO_DUP_PARAM:
            return sc_pp_macro_error(pp, span, "duplicate macro parameter");
        case PP_MACRO_NO_RPAREN:
            return sc_pp_macro_error(pp, span, "expected ')' after macro parameters");
        case PP_MACRO_BAD_HASH2:
            return sc_pp_macro_error(pp, span, "'##' requires tokens on both sides");
        case PP_MACRO_NONVARIADIC_VA:
            return sc_pp_macro_error(pp, span, "variadic substitution requires a variadic macro");
        case PP_MACRO_HASH_NEEDS_PARAM:
            return sc_pp_macro_error(pp, span, "'#' requires a macro parameter");
        case PP_MACRO_NESTED_VA_OPT:
            return sc_pp_macro_error(pp, span, "__VA_OPT__ cannot contain another __VA_OPT__");
        case PP_MACRO_VA_OPT_NO_LPAREN:
            return sc_pp_macro_error(pp, span, "expected '(' after __VA_OPT__");
        case PP_MACRO_VA_OPT_UNTERMINATED:
            return sc_pp_macro_error(pp, span, "unterminated __VA_OPT__");
        case PP_MACRO_BAD_UNDEF:
            return sc_pp_macro_error(pp, span, "expected a single macro name after #undef");
        case PP_MACRO_BAD_IFDEF:
            return sc_pp_macro_error(pp, span, "expected a single macro name after #ifdef/#ifndef");
    }
    return false;
}

static bool sc_pp_parse_define_views(ScPpState *pp, ScSpan directive, const ScToken *line,
                                     const struct PpTok *views, size_t count) {
    const sc_slice_c_struct_PpTok slice = { .ptr = views, .len = count };
    const struct PpDefineResult res = pp_parse_define(slice, sc_pp_reserved_syms(pp));
    if (res.err != PP_MACRO_OK) {
        const ScSpan span = res.use_directive_span ? directive : line[res.fault_index].span;
        return sc_pp_emit_macro_err(pp, res.err, span, "Rename the macro and update its uses.");
    }
    const ScPpMacro macro = {
        .name = res.name,
        .params = res.function_like ? line + res.params_start : nullptr,
        .param_count = res.param_count,
        .body = line + res.body_start,
        .body_len = res.body_len,
        .function_like = res.function_like,
        .variadic = res.variadic,
    };
    sc_pp_define(pp->macros, &macro);
    return true;
}

static bool sc_pp_parse_define(ScPpState *pp, ScSpan directive, const ScToken *line, size_t count) {
    struct PpTok stack_buf[64];
    struct PpTok *views = stack_buf;
    if (count > sizeof(stack_buf) / sizeof(stack_buf[0])) {
        views = malloc(count * sizeof(*views));
        if (views == nullptr) abort();
    }
    for (size_t i = 0; i < count; ++i) {
        views[i] = sc_pp_tok_view(line[i]);
    }
    const bool ok = sc_pp_parse_define_views(pp, directive, line, views, count);
    if (views != stack_buf) free(views);
    return ok;
}

static ScTargetInfo sc_pp_target(const ScPpState *pp) {
    return pp->opts != nullptr && pp->opts->target != nullptr ? *pp->opts->target : sc_target_default();
}

/* <stdint.h> defines the limits of its types. As C23 requires, each expression
 * works in #if and has the promoted type of what it describes, which for the
 * 64-bit limits depends on the target. No literal is out of range: the minimum
 * is one less than a negated maximum. A name the program already defined keeps
 * its meaning. */
static bool sc_pp_define_limits(ScPpState *pp) {
    if (pp->has_limits) return true;
    pp->has_limits = true;
    const ScTargetInfo target = sc_pp_target(pp);
    const char *wide = sc_target_int64_is_long(&target) ? "L" : "LL";
    const char *size = sc_target_size_is_long(&target) ? "L" : "LL";
    char text[1024];
    int length = snprintf(text, sizeof text,
                          "INT8_MIN (-128)\nINT8_MAX 127\nUINT8_MAX 255\n"
                          "INT16_MIN (-32768)\nINT16_MAX 32767\nUINT16_MAX 65535\n"
                          "INT32_MIN (-2147483647 - 1)\nINT32_MAX 2147483647\nUINT32_MAX 4294967295U\n"
                          "INT64_MIN (-9223372036854775807%s - 1)\nINT64_MAX 9223372036854775807%s\n"
                          "UINT64_MAX 18446744073709551615U%s\nSIZE_MAX 18446744073709551615U%s\n"
                          "PTRDIFF_MIN (-9223372036854775807%s - 1)\nPTRDIFF_MAX 9223372036854775807%s\n",
                          wide, wide, wide, size, size, size);
    if (length < 0 || (size_t)length >= sizeof text) abort();
    /* The files of a build share one source manager and one target, so they share this buffer too. */
    ScFileId file = pp->srcmgr->builtin_file;
    if (file == SC_FILE_NONE) {
        file = sc_srcmgr_add_buffer(pp->srcmgr, "<stdint.h>", text, (size_t)length);
        pp->srcmgr->builtin_file = file;
    }
    ScTokenVec tokens = {};
    bool ok = sc_lex_file(pp->srcmgr, pp->intern, pp->diag, file, &tokens);
    size_t next = 0;
    while (ok && next < tokens.len && tokens.data[next].kind != SC_TOK_EOF) {
        const ScToken *line = tokens.data + next;
        do ++next;
        while (tokens.data[next].kind != SC_TOK_EOF && !tokens.data[next].at_bol);
        if (!sc_pp_is_defined(pp->macros, line->sym)) {
            ok = sc_pp_parse_define(pp, line->span, line, (size_t)(tokens.data + next - line));
        }
    }
    sc_tokvec_destroy(&tokens);
    return ok;
}

static bool sc_pp_join_path(char *buf, size_t cap, const char *dir, size_t dir_len, const char *rel) {
    const sc_slice_uint8_t out = { .ptr = (uint8_t *)buf, .len = cap };
    const sc_slice_c_uint8_t dir_slice = { .ptr = (const uint8_t *)dir, .len = dir_len };
    const sc_slice_c_uint8_t rel_slice = sc_pp_cstr_slice(rel);
    return pp_join_path(out, dir_slice, rel_slice).ok;
}

/* Loads REL_PATH from the directory of the file that names it. A path without a
 * slash is in the working directory. */
static ScFileId sc_pp_load_beside(ScPpState *pp, ScFileId cur_file, const char *rel_path) {
    const ScSourceFile *cf = sc_srcmgr_get(pp->srcmgr, cur_file);
    if (cf == nullptr || cf->path == nullptr) return SC_FILE_NONE;
    const char *slash = strrchr(cf->path, '/');
    if (slash == nullptr) return sc_srcmgr_load_file(pp->srcmgr, rel_path);
    char path_buf[4096] = {};
    if (!sc_pp_join_path(path_buf, sizeof(path_buf), cf->path, (size_t)(slash - cf->path), rel_path)) {
        return SC_FILE_NONE;
    }
    return sc_srcmgr_load_file(pp->srcmgr, path_buf);
}

static ScFileId sc_pp_resolve_include(ScPpState *pp, ScFileId cur_file, const char *rel_path) {
    if (rel_path == nullptr || rel_path[0] == '\0') {
        return SC_FILE_NONE;
    }
    char path_buf[4096] = {};

    /* 1. Relative to current file's directory */
    ScFileId beside = sc_pp_load_beside(pp, cur_file, rel_path);
    if (beside != SC_FILE_NONE) return beside;

    /* 2. Per-TU private include directories (take precedence over global -I) */
    if (pp->opts != nullptr) {
        for (size_t i = 0; i < pp->opts->tu_include_dir_count; ++i) {
            const char *dir = pp->opts->tu_include_dirs[i];
            if (dir == nullptr) continue;
            if (!sc_pp_join_path(path_buf, sizeof(path_buf), dir, strlen(dir), rel_path)) {
                continue;
            }
            ScFileId fid = sc_srcmgr_load_file(pp->srcmgr, path_buf);
            if (fid != SC_FILE_NONE) {
                return fid;
            }
        }
    }

    /* 3. Configured global -I include directories (zero silent truncation) */
    if (pp->opts != nullptr) {
        for (size_t i = 0; i < pp->opts->include_dir_count; ++i) {
            const char *dir = pp->opts->include_dirs[i];
            if (dir == nullptr) continue;
            if (!sc_pp_join_path(path_buf, sizeof(path_buf), dir, strlen(dir), rel_path)) {
                continue;
            }
            ScFileId fid = sc_srcmgr_load_file(pp->srcmgr, path_buf);
            if (fid != SC_FILE_NONE) {
                return fid;
            }
        }
    }

    /* 4. Direct path */
    return sc_srcmgr_load_file(pp->srcmgr, rel_path);
}

static void sc_pp_token_error(ScPpState *pp, const ScPpToken *token, const char *message, const char *help) {
    ScSpan span = token->token.span, spelling = token->spelling;
    const char *location = !token->from_paste ? "token in the macro definition" :
                                                "token formed by this '##'";
    ScDiagLabel label = { .span = spelling, .message = location };
    bool show_spelling = spelling.file_id != SC_FILE_NONE &&
                         (spelling.file_id != span.file_id || spelling.offset != span.offset || spelling.len != span.len);
    sc_diag_emit(pp->diag, SC_DIAG_ERROR, "SC0029", span, message, &label, show_spelling ? 1 : 0, nullptr, help);
}

static bool sc_pp_validate_source_token(ScPpState *pp, const ScPpToken *token) {
    if (token->token.kind == SC_TOK_PP_NUMBER) {
        sc_pp_token_error(pp, token, "invalid numeric literal after preprocessing",
                          "Check the literal's digits, separators, and suffix after macro expansion.");
        return false;
    }
    return true;
}

static bool sc_pp_push_source_token(ScPpState *pp, ScTokenVec *out, const ScPpToken *token) {
    if (!sc_pp_validate_source_token(pp, token)) return false;
    sc_tokvec_push(out, token->token);
    return true;
}

static bool sc_pp_expand_source(ScPpState *pp, const ScToken *raw, size_t count, ScTokenVec *out) {
    while (count != 0 && (!pp_is_identifier((enum PpTokKind)raw->kind) || !sc_pp_is_defined(pp->macros, raw->sym))) {
        ScPpToken token = { .token = *raw, .spelling = raw->span };
        ++raw;
        if (!sc_pp_push_source_token(pp, out, &token)) return false;
        --count;
    }
    if (count == 0) return true;
    ScPpTokens expanded = {};
    bool ok = sc_pp_expand_line(pp->macros, raw, count, &expanded);
    if (ok) {
        for (size_t i = 0; i < expanded.len; ++i) {
            ok = sc_pp_push_source_token(pp, out, &expanded.data[i]);
            if (!ok) break;
        }
    }
    free(expanded.data);
    return ok;
}

static ScPpEvalToken sc_pp_eval_token(const ScPpState *pp, const ScTargetInfo *target, ScToken tok) {
    const struct PpTok view = sc_pp_tok_view(tok);
    return (ScPpEvalToken){
        .value = tok.kind == SC_TOK_INT_LIT ? tok.int_val : tok.kind == SC_TOK_CHAR_LIT ? sc_target_char_value(target, tok.int_val) : 0,
        .kind = (ScPpEvalKind)pp_eval_kind(view, pp->defined),
        .is_unsigned = tok.kind == SC_TOK_INT_LIT && tok.int_is_unsigned,
    };
}

static const struct { const char *message, *help; } SC_PP_EVAL_ERRORS[] = {
    [SC_PP_EVAL_NO_OPERAND] = { "expected an integer operand in preprocessing expression", "Add the missing integer operand." },
    [SC_PP_EVAL_BAD_OPERAND] = { "expected an integer operand in preprocessing expression",
                                 "Replace this token with an integer operand." },
    [SC_PP_EVAL_BIG_DECIMAL] = { "decimal integer literal exceeds the signed 64-bit range",
                                 "Use a smaller signed value or add a U suffix for an unsigned value." },
    [SC_PP_EVAL_HAS_FLOAT] = { "floating-point operand in preprocessing integer expression", "Use an integer literal instead." },
    [SC_PP_EVAL_HAS_DEFINED] = { "'defined' requires a direct #if or #elif expression",
                                 "Use a macro that expands to an integer here." },
    [SC_PP_EVAL_NO_RPAREN] = { "expected ')' in preprocessing integer expression",
                               "Close the parenthesized expression before the next token." },
    [SC_PP_EVAL_NO_COLON] = { "expected ':' in preprocessing integer expression",
                              "Separate the two branches of the conditional expression with ':'." },
    [SC_PP_EVAL_EXTRA_TOKEN] = { "unexpected token in preprocessing integer expression",
                                 "Add an operator between operands or remove the extra token." },
    [SC_PP_EVAL_SIGNED_OVERFLOW] = { "signed overflow in preprocessing integer expression",
                                     "Choose operands that keep the signed result within the 64-bit range." },
    [SC_PP_EVAL_SHIFT_COUNT] = { "invalid shift count in preprocessing integer expression", "Use a shift count between 0 and 63." },
    [SC_PP_EVAL_SHIFT_NEGATIVE] = { "left shift of a negative signed value", "Use a nonnegative operand or an unsigned value." },
    [SC_PP_EVAL_DIV_ZERO] = { "division by zero in preprocessing integer expression", "Use a nonzero divisor." },
    [SC_PP_EVAL_REM_ZERO] = { "remainder by zero in preprocessing integer expression", "Use a nonzero divisor." },
    [SC_PP_EVAL_DIV_OVERFLOW] = { "signed division overflows in preprocessing integer expression",
                                  "Use a different dividend or divisor for the smallest signed integer." },
    [SC_PP_EVAL_REM_OVERFLOW] = { "signed remainder requires a representable quotient",
                                  "Use a different dividend or divisor for the smallest signed integer." },
};

/* What one level of the evaluator may use. It uses about 290 bytes if optimized and 11 KiB
 * in a debug build of Fil-C. */
#ifdef __OPTIMIZE__
static constexpr size_t SC_PP_EVAL_LEVEL_BYTES = 1024;
#else
static constexpr size_t SC_PP_EVAL_LEVEL_BYTES = 16 * 1024;
#endif

/* The evaluator does not look at the stack, so there must be room for the deepest nesting
 * that this many tokens can reach, above what sc_recursion_enter keeps free. */
static bool sc_pp_eval_has_stack(ScDiagEngine *diag, ScSpan span, size_t count, uint32_t max_depth) {
#ifdef __linux__
    const uint64_t frame = (uint64_t)(uintptr_t)__builtin_frame_address(0);
    const uint64_t floor = (uint64_t)diag->recursion_stack_floor;
    if (!pp_stack_has_room(frame, floor, count, max_depth, SC_PP_EVAL_LEVEL_BYTES)) {
        sc_diag_error(diag, "SC0011", span, "compiler recursion exhausted the available stack space");
        diag->recursion_limit_exceeded = true;
        return false;
    }
#else
    (void)diag, (void)span, (void)count, (void)max_depth;
#endif
    return true;
}

static bool sc_pp_eval_tokens(ScPpState *pp, ScSpan span, const ScPpTokens *line, ScPpValue *result) {
    static_assert(SC_PP_EVAL_MAX_DEPTH == SC_MAX_RECURSION_LIMIT);
    if (pp->diag->recursion_limit_exceeded) return false;
    const uint32_t max_depth = pp->diag->recursion_limit - pp->diag->recursion_depth;
    if (!sc_pp_eval_has_stack(pp->diag, span, line->len, max_depth)) return false;

    ScPpEvalToken *tokens = calloc(line->len + 1, sizeof(*tokens));
    if (tokens == nullptr) abort();
    const ScTargetInfo target = sc_pp_target(pp);
    for (size_t i = 0; i < line->len; ++i) tokens[i] = sc_pp_eval_token(pp, &target, line->data[i].token);
    const ScPpEvalResult r = sc_pp_eval(tokens, line->len, max_depth);
    free(tokens);

    *result = r.value;
    if (r.status == SC_PP_EVAL_OK) return true;
    if (r.status == SC_PP_EVAL_TOO_DEEP) {
        sc_diag_recursion_limit(pp->diag, span);
        return false;
    }
    const ScPpToken directive = { .token = { .span = span } };
    sc_pp_token_error(pp, line->len == 0 ? &directive : &line->data[r.fault], SC_PP_EVAL_ERRORS[r.status].message,
                      SC_PP_EVAL_ERRORS[r.status].help);
    return false;
}

static bool sc_pp_eval_integer_expr(ScPpState *pp, ScSpan span, const ScToken *line, size_t count,
                                    ScPpValue *result) {
    ScPpTokens expanded = {};
    bool ok = sc_pp_expand_line(pp->macros, line, count, &expanded);
    for (size_t i = 0; ok && i < expanded.len; ++i) ok = sc_pp_validate_source_token(pp, &expanded.data[i]);
    if (ok) ok = sc_pp_eval_tokens(pp, span, &expanded, result);
    free(expanded.data);
    return ok;
}

static bool sc_pp_eval_if_expr(ScPpState *pp, ScSpan span, const ScToken *line,
                               const struct PpTok *views, size_t count, bool *result) {
    const sc_slice_c_struct_PpTok line_slice = { .ptr = views, .len = count };
    ScTokenVec prepared = {};
    bool ok = true;
    for (size_t i = 0; i < count;) {
        ScToken tok = line[i];
        if (tok.kind == SC_TOK_IDENT && tok.sym == pp->defined) {
            const struct PpDefinedScan scan = pp_scan_defined(line_slice, i);
            if (!scan.ok) {
                ok = sc_pp_macro_error(pp, tok.span, "'defined' requires a macro name");
                break;
            }
            tok.kind = SC_TOK_INT_LIT;
            tok.int_val = sc_pp_is_defined(pp->macros, line[scan.name_index].sym);
            sc_tokvec_push(&prepared, tok);
            i = scan.next_index;
        } else {
            sc_tokvec_push(&prepared, tok);
            ++i;
        }
    }
    ScPpValue value = {};
    if (ok) ok = sc_pp_eval_integer_expr(pp, span, prepared.data, prepared.len, &value);
    *result = value.bits != 0;
    sc_tokvec_destroy(&prepared);
    return ok;
}

static bool sc_pp_process_file(ScPpState *pp, ScFileId file_id, ScTokenVec *out);

/* Joins the tokens of `<name>` in `text`, and returns the name, or null for something else. The `<` and
 * the `>` may be parts of longer tokens, as in <a:> and <a->. */
static const char *sc_pp_angle_header(const ScPpState *pp, const ScPpTokens *tokens, size_t size, char text[static size]) {
    const sc_slice_uint8_t out = { .ptr = (uint8_t *)text, .len = size };
    size_t used = 0;
    for (size_t i = 0; i < tokens->len; ++i) {
        const ScPpSlice part = sc_pp_text(pp->srcmgr, &tokens->data[i]);
        const sc_slice_c_uint8_t part_slice = { .ptr = (const uint8_t *)part.data, .len = part.len };
        if (!pp_angle_append(out, &used, part_slice)) return nullptr;
    }
    const struct PpAngleResult res = pp_angle_finish(out, used);
    if (!res.ok) return nullptr;
    return text + res.start;
}

static bool sc_pp_include(ScPpState *pp, ScFileId current, ScSpan span,
                          const ScToken *line, size_t count, ScTokenVec *out) {
    ScPpTokens expanded = {};
    /* A directly written header name is already a single preprocessing item. */
    bool literal = count != 0 && (line[0].kind == SC_TOK_STR_LIT ||
                                  sc_pp_text(pp->srcmgr, &(ScPpToken){ .token = line[0], .spelling = line[0].span }).data[0] == '<');
    bool ok = true;
    if (literal) {
        for (size_t i = 0; i < count; ++i) {
            sc_pp_push(&expanded, (ScPpToken){ .token = line[i], .spelling = line[i].span });
        }
    } else {
        ok = sc_pp_expand_line(pp->macros, line, count, &expanded);
    }
    if (!ok) {
        free(expanded.data);
        return false;
    }
    char angle[1024 + 2]; /* With the `<` and the `>`. */
    const char *header = nullptr;
    bool quoted = expanded.len == 1 && expanded.data[0].token.kind == SC_TOK_STR_LIT;
    if (quoted) header = sc_intern_str(pp->intern, expanded.data[0].token.sym);
    else header = sc_pp_angle_header(pp, &expanded, sizeof angle, angle);
    free(expanded.data);
    if (header == nullptr || header[0] == '\0') {
        sc_diag_error(pp->diag, "SC0024", span, "expected a header name after #include");
        return false;
    }
    const sc_slice_c_uint8_t header_slice = sc_pp_cstr_slice(header);
    ScFileId file = SC_FILE_NONE;
    if (pp_is_curated_std_header(header_slice)) {
        /* In quotes, a file of the program's own comes before the built-in header.
         * safec23.h is always built in: the file of that name is for C compilers. */
        if (pp_header_allows_user_shadow(header_slice, quoted)) {
            file = sc_pp_load_beside(pp, current, header);
        }
        if (file == SC_FILE_NONE) {
            return !pp_header_needs_limits(header_slice) || sc_pp_define_limits(pp);
        }
    } else {
        file = sc_pp_resolve_include(pp, current, header);
    }
    if (file == SC_FILE_NONE) {
        sc_diag_error(pp->diag, "SC0025", span, "included file not found");
        return false;
    }
    ++pp->include_depth;
    ok = sc_pp_process_file(pp, file, out);
    --pp->include_depth;
    return ok;
}

static bool sc_pp_embed_parameter_error(ScPpState *pp, ScSpan span, const char *message) {
    sc_diag_emit(pp->diag, SC_DIAG_ERROR, "SC0030", span, message, nullptr, 0, nullptr,
                 "Use a single limit(...) parameter with a nonnegative integer expression.");
    return false;
}

static bool sc_pp_embed_limit(ScPpState *pp, const ScToken *line, const struct PpTok *views,
                              size_t count, bool *has_limit, uint64_t *limit, bool *limit_is_unsigned) {
    const char *first_name = (count != 0 && pp_is_identifier((enum PpTokKind)line[0].kind))
                                 ? sc_intern_str(pp->intern, line[0].sym)
                                 : "";
    const sc_slice_c_struct_PpTok args_slice = { .ptr = views, .len = count };
    const struct PpEmbedParamPlan plan = pp_parse_embed_params(args_slice, sc_pp_cstr_slice(first_name));
    switch (plan.status) {
        case PP_EMBED_NO_PARAMS:
            *has_limit = false;
            return true;
        case PP_EMBED_UNSUPPORTED_PARAM:
            return sc_pp_embed_parameter_error(pp, line[0].span, "unsupported #embed parameter; expected limit(...)");
        case PP_EMBED_NO_LPAREN:
            return sc_pp_embed_parameter_error(pp, line[0].span, "expected '(' after #embed limit");
        case PP_EMBED_NO_RPAREN:
            return sc_pp_embed_parameter_error(pp, line[0].span, "expected ')' after #embed limit expression");
        case PP_EMBED_EXTRA_PARAM:
            return sc_pp_embed_parameter_error(pp, line[plan.fault_index].span, "remove the extra #embed parameter");
        case PP_EMBED_HAS_LIMIT:
            break;
    }

    ScPpValue value = {};
    if (!sc_pp_eval_integer_expr(pp, line[0].span, line + plan.expr_start, plan.expr_len, &value)) return false;
    if (!pp_embed_limit_nonneg(value.bits, value.is_unsigned)) {
        return sc_pp_embed_parameter_error(pp, line[0].span, "#embed limit must be nonnegative");
    }
    *has_limit = true;
    *limit = value.bits;
    *limit_is_unsigned = value.is_unsigned;
    return true;
}

static bool sc_pp_embed(ScPpState *pp, ScFileId current, ScSpan span,
                        const ScToken *line, const struct PpTok *views, size_t count, ScTokenVec *out) {
    if (count == 0 || line[0].kind != SC_TOK_STR_LIT) {
        sc_diag_error(pp->diag, "SC0027", span, "expected quoted file path after #embed");
        return false;
    }
    const char *path_str = sc_intern_str(pp->intern, line[0].sym);
    if (path_str[0] == '\0') {
        sc_diag_error(pp->diag, "SC0027", line[0].span, "expected non-empty file path after #embed");
        return false;
    }
    bool has_limit = false;
    uint64_t limit = UINT64_MAX;
    bool limit_is_unsigned = true;
    if (!sc_pp_embed_limit(pp, line + 1, views + 1, count - 1, &has_limit, &limit, &limit_is_unsigned)) {
        return false;
    }

    ScToken path = line[0];
    ScFileId file = sc_pp_resolve_include(pp, current, path_str);
    if (file == SC_FILE_NONE) {
        sc_diag_error(pp->diag, "SC0028", path.span, "#embed file not found");
        return false;
    }
    const ScSourceFile *resource = sc_srcmgr_get(pp->srcmgr, file);
    if (resource == nullptr) {
        sc_diag_error(pp->diag, "SC0028", path.span, "#embed file not found");
        return false;
    }
    const struct PpEmbedLenResult clamped = pp_embed_clamp_len(limit, has_limit, limit_is_unsigned, resource->len);
    if (clamped.status == PP_EMBED_LIMIT_NEGATIVE) {
        return sc_pp_embed_parameter_error(pp, path.span, "#embed limit must be nonnegative");
    }
    if (clamped.status == PP_EMBED_LIMIT_TOO_BIG) {
        return sc_pp_embed_parameter_error(pp, path.span, "#embed resource exceeds maximum byte limit");
    }
    for (size_t i = 0; i < clamped.emit_len; ++i) {
        if (i > 0) sc_tokvec_push(out, (ScToken){ .kind = SC_TOK_COMMA, .span = path.span });
        sc_tokvec_push(out, (ScToken){
            .kind = SC_TOK_INT_LIT,
            .span = path.span,
            .int_val = (uint8_t)resource->content[i],
            .int_is_unsigned = true,
        });
    }
    return true;
}

static bool sc_pp_line_directive(ScPpState *pp, ScSpan span, const ScToken *args, size_t arg_count) {
    ScPpTokens expanded = {};
    bool ok = sc_pp_expand_line(pp->macros, args, arg_count, &expanded);
    for (size_t i = 0; ok && i < expanded.len; ++i) {
        ok = sc_pp_validate_source_token(pp, &expanded.data[i]);
    }
    if (ok) {
        struct PpTok stack_buf[8];
        struct PpTok *views = stack_buf;
        if (expanded.len > sizeof(stack_buf) / sizeof(stack_buf[0])) {
            views = malloc(expanded.len * sizeof(*views));
            if (views == nullptr) abort();
        }
        for (size_t i = 0; i < expanded.len; ++i) {
            views[i] = sc_pp_tok_view(expanded.data[i].token);
        }
        const enum PpLineStatus st = pp_validate_line((sc_slice_c_struct_PpTok){ .ptr = views, .len = expanded.len });
        if (views != stack_buf) free(views);
        if (st == PP_LINE_BAD_ARITY) {
            ok = sc_pp_macro_error(pp, span, "#line expects a positive line number and optional filename");
        } else if (st == PP_LINE_BAD_NUMBER) {
            ok = sc_pp_macro_error(pp, expanded.data[0].token.span, "#line requires a positive decimal integer");
        } else if (st == PP_LINE_BAD_FILENAME) {
            ok = sc_pp_macro_error(pp, expanded.data[1].token.span, "#line filename must be a string literal");
        }
    }
    free(expanded.data);
    return ok;
}

static bool sc_pp_eval_defined(ScPpState *pp, ScSpan span, const ScToken *args, const struct PpTok *arg_views,
                               size_t count, bool wanted, const char *message, bool *result) {
    if (pp_check_defined_arg((sc_slice_c_struct_PpTok){ .ptr = arg_views, .len = count }) != PP_MACRO_OK) {
        return sc_pp_macro_error(pp, span, message);
    }
    *result = sc_pp_is_defined(pp->macros, args[0].sym) == wanted;
    return true;
}

static bool sc_pp_process_directive(ScPpState *pp, ScFileId file_id, struct PpCondStack *conds,
                                    const ScToken *line, const struct PpTok *views,
                                    size_t line_len, ScTokenVec *out) {
    if (line_len == 0) {
        return true; /* Empty # null directive */
    }
    const bool currently_active = pp_cond_active(conds, conds->depth);
    const ScToken dir = line[0];
    const ScToken *args = line + 1;
    const struct PpTok *arg_views = views + 1;
    const size_t arg_count = line_len - 1;
    const char *dir_name = (dir.kind == SC_TOK_IDENT || dir.kind == SC_TOK_KW_IF ||
                            dir.kind == SC_TOK_KW_ELSE)
                               ? sc_intern_str(pp->intern, dir.sym)
                               : "";
    const enum PpDirectiveKind dir_kind = pp_classify_directive((enum PpTokKind)dir.kind, sc_pp_cstr_slice(dir_name));

    if (dir_kind == PP_DIR_IFDEF || dir_kind == PP_DIR_IFNDEF) {
        if (!pp_cond_can_push(conds)) {
            sc_diag_error(pp->diag, "SC0021", dir.span, "#if nesting too deep");
            return false;
        }
        bool cond = false;
        if (currently_active &&
            !sc_pp_eval_defined(pp, dir.span, args, arg_views, arg_count, dir_kind == PP_DIR_IFDEF,
                                "expected a single macro name after #ifdef/#ifndef", &cond)) {
            return false;
        }
        return pp_cond_push(conds, currently_active, cond) == PP_COND_OK;
    }

    if (dir_kind == PP_DIR_IF) {
        if (!pp_cond_can_push(conds)) {
            sc_diag_error(pp->diag, "SC0021", dir.span, "#if nesting too deep");
            return false;
        }
        bool cond = false;
        if (currently_active && !sc_pp_eval_if_expr(pp, dir.span, args, arg_views, arg_count, &cond)) {
            return false;
        }
        return pp_cond_push(conds, currently_active, cond) == PP_COND_OK;
    }

    if (dir_kind == PP_DIR_ELIFDEF || dir_kind == PP_DIR_ELIFNDEF ||
        dir_kind == PP_DIR_ELIF || dir_kind == PP_DIR_ELSE) {
        const bool is_else = dir.kind == SC_TOK_KW_ELSE;
        const struct PpCondBranchCheck chk = pp_cond_check_branch(conds, is_else, arg_count);
        if (chk.status == PP_COND_NO_MATCHING_IF) {
            sc_diag_error(pp->diag, "SC0022", dir.span, "#elif or #else without matching #if");
            return false;
        }
        if (chk.status == PP_COND_DUP_ELSE) {
            sc_diag_error(pp->diag, "SC0022", dir.span, "duplicate #else in conditional block");
            return false;
        }
        if (chk.status == PP_COND_ELIF_AFTER_ELSE) {
            sc_diag_error(pp->diag, "SC0022", dir.span, "#elif after #else");
            return false;
        }
        if (chk.status == PP_COND_TRAILING_ELSE) {
            return sc_pp_macro_error(pp, args[0].span, "unexpected tokens after #else");
        }
        bool cond = false;
        if (chk.should_eval) {
            const bool eval_ok = (dir_kind == PP_DIR_ELIFDEF || dir_kind == PP_DIR_ELIFNDEF)
                                     ? sc_pp_eval_defined(pp, dir.span, args, arg_views, arg_count,
                                                          dir_kind == PP_DIR_ELIFDEF,
                                                          "expected a single macro name after #elifdef/#elifndef", &cond)
                                     : sc_pp_eval_if_expr(pp, dir.span, args, arg_views, arg_count, &cond);
            if (!eval_ok) return false;
        }
        return pp_cond_branch(conds, is_else, arg_count, cond) == PP_COND_OK;
    }

    if (dir_kind == PP_DIR_ENDIF) {
        const enum PpCondStatus pop_st = pp_cond_pop(conds, arg_count);
        if (pop_st == PP_COND_ENDIF_NO_IF) {
            sc_diag_error(pp->diag, "SC0023", dir.span, "#endif without matching #if");
            return false;
        }
        if (pop_st == PP_COND_TRAILING_ENDIF) {
            return sc_pp_macro_error(pp, args[0].span, "unexpected tokens after #endif");
        }
        return true;
    }

    if (!currently_active) {
        return true;
    }

    switch (dir_kind) {
        case PP_DIR_DEFINE:
            return sc_pp_parse_define_views(pp, dir.span, args, arg_views, arg_count);
        case PP_DIR_UNDEF: {
            const enum PpMacroErr err = pp_check_undef((sc_slice_c_struct_PpTok){ .ptr = arg_views, .len = arg_count },
                                                       sc_pp_reserved_syms(pp));
            if (err != PP_MACRO_OK) {
                const ScSpan span = err == PP_MACRO_BAD_UNDEF ? dir.span : args[0].span;
                return sc_pp_emit_macro_err(pp, err, span, nullptr);
            }
            sc_pp_undef(pp->macros, args[0].sym);
            return true;
        }
        case PP_DIR_EMBED:
            return sc_pp_embed(pp, file_id, dir.span, args, arg_views, arg_count, out);
        case PP_DIR_INCLUDE:
            return sc_pp_include(pp, file_id, dir.span, args, arg_count, out);
        case PP_DIR_LINE:
            return sc_pp_line_directive(pp, dir.span, args, arg_count);
        case PP_DIR_PRAGMA:
            return true;
        case PP_DIR_ERROR:
            return sc_pp_macro_error(pp, dir.span, "#error directive encountered");
        default:
            return sc_pp_macro_error(pp, dir.span, "unsupported preprocessing directive");
    }
}

/* Well-founded lexicographic measure for P07 termination:
 *   mu(pp, raw, i) = (SC_PP_MAX_INCLUDE_DEPTH - pp->include_depth, raw.len - i)
 * Every loop iteration strictly advances i (decreasing raw.len - i), and every
 * recursive #include strictly increases pp->include_depth while bounded by
 * SC_PP_MAX_INCLUDE_DEPTH. Conditional nesting is bounded by SC_PP_MAX_IF_DEPTH
 * and must return to depth 0 before EOF. */
static bool sc_pp_process_file(ScPpState *pp, ScFileId file_id, ScTokenVec *out) {
    if (!pp_include_depth_ok(pp->include_depth)) {
        sc_diag_error(pp->diag, "SC0020", sc_span_make(file_id, 0, 1),
                      "#include nesting depth exceeded");
        return false;
    }

    ScTokenVec raw = {};
    sc_tokvec_init(&raw);
    if (!sc_lex_file(pp->srcmgr, pp->intern, pp->diag, file_id, &raw)) {
        sc_tokvec_destroy(&raw);
        return false;
    }

    struct PpTok *raw_views = raw.len > 0 ? malloc(raw.len * sizeof(*raw_views)) : nullptr;
    if (raw.len > 0 && raw_views == nullptr) abort();
    for (size_t k = 0; k < raw.len; ++k) {
        raw_views[k] = sc_pp_tok_view(raw.data[k]);
    }
    const sc_slice_c_struct_PpTok raw_slice = { .ptr = raw_views, .len = raw.len };

    struct PpCondStack conds = {};
    size_t i = 0;
    bool ok = true;

    for (;;) {
        const struct PpSpanStep step = pp_next_span(raw_slice, i);
        if (step.done) break;
        if (step.next <= i) abort(); /* Unreachable by construction; enforces strict measure drop. */
        if (step.is_directive) {
            if (!sc_pp_process_directive(pp, file_id, &conds,
                                         raw.data + step.item_start,
                                         raw_views + step.item_start,
                                         step.next - step.item_start, out)) {
                ok = false;
                break;
            }
        } else {
            if (pp_cond_active(&conds, conds.depth) &&
                !sc_pp_expand_source(pp, raw.data + step.item_start, step.next - step.item_start, out)) {
                ok = false;
                break;
            }
        }
        i = step.next;
    }

    if (ok && pp_cond_check_eof(&conds) == PP_COND_UNTERMINATED) {
        sc_diag_error(pp->diag, "SC0026", sc_span_make(file_id, 0, 1),
                      "unterminated #if/#ifdef directive");
        ok = false;
    }

    free(raw_views);
    sc_tokvec_destroy(&raw);
    return ok;
}

bool sc_preprocess_file(ScArena *arena,
                        ScSourceManager *srcmgr,
                        ScInterner *intern,
                        ScDiagEngine *diag,
                        ScFileId root_file,
                        const ScPpOptions *opts,
                        ScTokenVec *out_tokens) {
    (void)arena;
    ScPpState pp = {
        .srcmgr = srcmgr,
        .intern = intern,
        .diag = diag,
        .opts = opts,
        .defined = sc_intern(intern, "defined"),
        .va_args = sc_intern(intern, "__VA_ARGS__"),
        .va_opt = sc_intern(intern, "__VA_OPT__"),
    };
    pp.macros = sc_pp_expander_new(srcmgr, intern, diag);
    sc_pp_define_int(pp.macros, "__SAFEC23__", 1);
    sc_pp_define_int(pp.macros, "__STDC_VERSION__", 202311);

    bool ok = sc_pp_process_file(&pp, root_file, out_tokens);
    sc_pp_expander_free(pp.macros);

    if (ok) {
        ScToken eof = {
            .kind = SC_TOK_EOF,
            .span = sc_span_make(root_file, 0, 0),
        };
        sc_tokvec_push(out_tokens, eof);
    }
    return ok;
}

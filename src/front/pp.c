#include "front/pp.h"
#include "front/pp_eval.h"
#include "front/pp_expand.h"

#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static constexpr uint32_t SC_PP_MAX_INCLUDE_DEPTH = 64;
static constexpr uint32_t SC_PP_MAX_IF_DEPTH = 64;

static bool sc_pp_macro_error(ScPpState *pp, ScSpan span, const char *message) {
    sc_diag_error(pp->diag, "SC0029", span, message);
    return false;
}

/* `defined`, __VA_ARGS__ and __VA_OPT__ mean something else in a directive or a body, so C23
 * lets no macro have those names. */
static bool sc_pp_check_name(ScPpState *pp, ScToken name, const char *help) {
    const char *message = name.sym == pp->defined   ? "'defined' cannot be used as a macro name"
                          : name.sym == pp->va_args ? "'__VA_ARGS__' cannot be used as a macro name"
                          : name.sym == pp->va_opt  ? "'__VA_OPT__' cannot be used as a macro name"
                                                    : nullptr;
    if (message == nullptr) return true;
    sc_diag_emit(pp->diag, SC_DIAG_ERROR, "SC0029", name.span, message, nullptr, 0, nullptr, help);
    return false;
}

/* Whether `#` can stand before this token of a function-like macro. __VA_ARGS__ and __VA_OPT__ are
 * only in variadic ones, which the caller has checked. */
static bool sc_pp_can_stringize(const ScPpState *pp, const ScPpMacro *macro, ScToken token) {
    if (!sc_pp_identifier(token)) return false;
    if (token.sym == pp->va_args || token.sym == pp->va_opt) return true;
    for (size_t p = 0; p < macro->param_count; ++p) {
        if (macro->params[2 * p].sym == token.sym) return true;
    }
    return false;
}

/* What C23 requires of `#` and __VA_OPT__ in a function-like macro, called or not. The expander
 * reports the same errors, but only for a body that it comes to. */
static bool sc_pp_check_body(ScPpState *pp, const ScPpMacro *macro) {
    const ScToken *body = macro->body;
    size_t opt_end = 0; /* The `)` of the last __VA_OPT__. */
    for (size_t i = 0; i < macro->body_len; ++i) {
        const ScSpan span = body[i].span;
        if (body[i].kind == SC_TOK_HASH && (i + 1 == macro->body_len || !sc_pp_can_stringize(pp, macro, body[i + 1]))) {
            return sc_pp_macro_error(pp, span, "'#' requires a macro parameter");
        }
        if (!sc_pp_identifier(body[i]) || body[i].sym != pp->va_opt) continue;
        if (i < opt_end) return sc_pp_macro_error(pp, span, "__VA_OPT__ cannot contain another __VA_OPT__");
        const size_t open = i + 1;
        if (open == macro->body_len || body[open].kind != SC_TOK_LPAREN) {
            return sc_pp_macro_error(pp, span, "expected '(' after __VA_OPT__");
        }
        size_t depth = 1;
        for (opt_end = open + 1; opt_end < macro->body_len; ++opt_end) {
            if (body[opt_end].kind == SC_TOK_LPAREN) ++depth;
            if (body[opt_end].kind == SC_TOK_RPAREN && --depth == 0) break;
        }
        if (opt_end == macro->body_len) return sc_pp_macro_error(pp, span, "unterminated __VA_OPT__");
        const bool starts = body[open + 1].kind == SC_TOK_HASH2;
        if (starts || body[opt_end - 1].kind == SC_TOK_HASH2) {
            return sc_pp_macro_error(pp, body[starts ? open + 1 : opt_end - 1].span, "'##' requires tokens on both sides");
        }
    }
    return true;
}

static bool sc_pp_parse_define(ScPpState *pp, ScSpan directive, const ScToken *line, size_t count) {
    if (count == 0 || !sc_pp_identifier(line[0])) {
        return sc_pp_macro_error(pp, directive, "expected a macro name after #define");
    }
    if (!sc_pp_check_name(pp, line[0], "Rename the macro and update its uses.")) return false;
    ScPpMacro macro = { .name = line[0].sym };
    size_t pos = 1;
    if (pos < count && line[pos].kind == SC_TOK_LPAREN && !line[pos].has_leading_space) {
        macro.function_like = true;
        macro.params = line + 2;
        ++pos;
        if (pos < count && line[pos].kind != SC_TOK_RPAREN) {
            for (;;) {
                if (pos < count && line[pos].kind == SC_TOK_ELLIPSIS) {
                    macro.variadic = true;
                    ++pos;
                    break;
                }
                if (pos == count || !sc_pp_identifier(line[pos]) ||
                    line[pos].sym == pp->va_args || line[pos].sym == pp->va_opt) {
                    return sc_pp_macro_error(pp, directive, "expected a macro parameter name or '...'");
                }
                for (size_t p = 0; p < macro.param_count; ++p) {
                    if (macro.params[2 * p].sym == line[pos].sym) {
                        return sc_pp_macro_error(pp, line[pos].span, "duplicate macro parameter");
                    }
                }
                ++macro.param_count;
                ++pos;
                if (pos == count || line[pos].kind != SC_TOK_COMMA) break;
                ++pos;
            }
        }
        if (pos == count || line[pos++].kind != SC_TOK_RPAREN) {
            return sc_pp_macro_error(pp, directive, "expected ')' after macro parameters");
        }
    }
    macro.body = line + pos;
    macro.body_len = count - pos;
    if (macro.body_len != 0 &&
        (line[pos].kind == SC_TOK_HASH2 || line[count - 1].kind == SC_TOK_HASH2)) {
        return sc_pp_macro_error(pp, directive, "'##' requires tokens on both sides");
    }
    for (; pos < count; ++pos) {
        if (sc_pp_identifier(line[pos]) && (line[pos].sym == pp->va_args || line[pos].sym == pp->va_opt) &&
            !macro.variadic) {
            return sc_pp_macro_error(pp, line[pos].span, "variadic substitution requires a variadic macro");
        }
    }
    if (macro.function_like && !sc_pp_check_body(pp, &macro)) return false;
    sc_pp_define(pp->macros, &macro);
    return true;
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

static bool sc_pp_is_curated_std_header(const char *name) {
    static const char *const HEADERS[] = {
        "stdint.h", "stddef.h", "stdbool.h", "stdlib.h", "stdio.h",
        "string.h", "stdckdint.h", "assert.h", "limits.h", "safec23.h",
    };
    for (size_t i = 0; i < sizeof(HEADERS) / sizeof(HEADERS[0]); ++i) {
        if (strcmp(name, HEADERS[i]) == 0) {
            return true;
        }
    }
    return false;
}

static bool sc_pp_join_path(char *buf, size_t cap, const char *dir, size_t dir_len, const char *rel) {
    size_t rel_len = strlen(rel);
    if (rel_len == 0) return false;
    size_t total = 0;
    if (ckd_add(&total, dir_len, 1) || ckd_add(&total, total, rel_len) || total >= cap) {
        return false;
    }
    if (dir_len > 0) memcpy(buf, dir, dir_len);
    buf[dir_len] = '/';
    memcpy(buf + dir_len + 1, rel, rel_len + 1);
    return true;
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
    while (count != 0 && (!sc_pp_identifier(*raw) || !sc_pp_is_defined(pp->macros, raw->sym))) {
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

/* `defined` is still an identifier here only if a macro made it. */
static ScPpEvalKind sc_pp_eval_kind(const ScPpState *pp, ScToken tok) {
    switch (tok.kind) {
        case SC_TOK_INT_LIT: return tok.int_is_decimal && !tok.int_is_unsigned ? SC_PP_EVAL_DECIMAL : SC_PP_EVAL_INT;
        case SC_TOK_CHAR_LIT: return SC_PP_EVAL_CHAR;
        case SC_TOK_FLOAT_LIT: return SC_PP_EVAL_FLOAT;
        case SC_TOK_KW_TRUE: return SC_PP_EVAL_TRUE;
        case SC_TOK_LPAREN: return SC_PP_EVAL_LPAREN;
        case SC_TOK_RPAREN: return SC_PP_EVAL_RPAREN;
        case SC_TOK_QUESTION: return SC_PP_EVAL_QUESTION;
        case SC_TOK_COLON: return SC_PP_EVAL_COLON;
        case SC_TOK_BANG: return SC_PP_EVAL_BANG;
        case SC_TOK_TILDE: return SC_PP_EVAL_TILDE;
        case SC_TOK_PIPEPIPE: return SC_PP_EVAL_PIPEPIPE;
        case SC_TOK_AMPAMP: return SC_PP_EVAL_AMPAMP;
        case SC_TOK_PIPE: return SC_PP_EVAL_PIPE;
        case SC_TOK_CARET: return SC_PP_EVAL_CARET;
        case SC_TOK_AMP: return SC_PP_EVAL_AMP;
        case SC_TOK_EQEQ: return SC_PP_EVAL_EQEQ;
        case SC_TOK_BANG_EQ: return SC_PP_EVAL_BANG_EQ;
        case SC_TOK_LT: return SC_PP_EVAL_LT;
        case SC_TOK_LT_EQ: return SC_PP_EVAL_LT_EQ;
        case SC_TOK_GT: return SC_PP_EVAL_GT;
        case SC_TOK_GT_EQ: return SC_PP_EVAL_GT_EQ;
        case SC_TOK_LSHIFT: return SC_PP_EVAL_LSHIFT;
        case SC_TOK_RSHIFT: return SC_PP_EVAL_RSHIFT;
        case SC_TOK_PLUS: return SC_PP_EVAL_PLUS;
        case SC_TOK_MINUS: return SC_PP_EVAL_MINUS;
        case SC_TOK_STAR: return SC_PP_EVAL_STAR;
        case SC_TOK_SLASH: return SC_PP_EVAL_SLASH;
        case SC_TOK_PERCENT: return SC_PP_EVAL_PERCENT;
        default: break;
    }
    if (!sc_pp_identifier(tok)) return SC_PP_EVAL_OTHER;
    return tok.kind == SC_TOK_IDENT && tok.sym == pp->defined ? SC_PP_EVAL_DEFINED : SC_PP_EVAL_NAME;
}

static ScPpEvalToken sc_pp_eval_token(const ScPpState *pp, const ScTargetInfo *target, ScToken tok) {
    return (ScPpEvalToken){
        .value = tok.kind == SC_TOK_INT_LIT ? tok.int_val : tok.kind == SC_TOK_CHAR_LIT ? sc_target_char_value(target, tok.int_val) : 0,
        .kind = sc_pp_eval_kind(pp, tok),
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
    const size_t levels = count < max_depth ? count + 1 : max_depth;
    if ((uintptr_t)__builtin_frame_address(0) < diag->recursion_stack_floor + levels * SC_PP_EVAL_LEVEL_BYTES) {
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

static bool sc_pp_eval_if_expr(ScPpState *pp, ScSpan span, const ScToken *line, size_t count, bool *result) {
    ScTokenVec prepared = {};
    bool ok = true;
    for (size_t i = 0; i < count; ++i) {
        ScToken tok = line[i];
        if (tok.kind == SC_TOK_IDENT && tok.sym == pp->defined) {
            ++i;
            bool parens = i < count && line[i].kind == SC_TOK_LPAREN;
            if (parens) ++i;
            if (i == count || !sc_pp_identifier(line[i]) ||
                (parens && (i + 1 == count || line[i + 1].kind != SC_TOK_RPAREN))) {
                ok = sc_pp_macro_error(pp, tok.span, "'defined' requires a macro name");
                break;
            }
            tok.kind = SC_TOK_INT_LIT;
            tok.int_val = sc_pp_is_defined(pp->macros, line[i].sym);
            if (parens) ++i;
        }
        sc_tokvec_push(&prepared, tok);
    }
    ScPpValue value = {};
    if (ok) ok = sc_pp_eval_integer_expr(pp, span, prepared.data, prepared.len, &value);
    *result = value.bits != 0;
    sc_tokvec_destroy(&prepared);
    return ok;
}

typedef struct ScPpCondFrame {
    bool active;
    bool taken;
    bool else_seen;
} ScPpCondFrame;

typedef struct ScPpCondStack {
    ScPpCondFrame frames[SC_PP_MAX_IF_DEPTH];
    uint32_t depth;
} ScPpCondStack;

static bool sc_pp_cond_active(const ScPpCondStack *conds, uint32_t depth) {
    for (uint32_t i = 0; i < depth; ++i) {
        if (!conds->frames[i].active) return false;
    }
    return true;
}

static bool sc_pp_process_file(ScPpState *pp, ScFileId file_id, ScTokenVec *out);

/* Joins the tokens of `<name>` in `text`, and returns the name, or null for something else. The `<` and
 * the `>` may be parts of longer tokens, as in <a:> and <a->. */
static const char *sc_pp_angle_header(const ScPpState *pp, const ScPpTokens *tokens, size_t size, char text[static size]) {
    size_t used = 0;
    for (size_t i = 0; i < tokens->len; ++i) {
        const ScPpSlice part = sc_pp_text(pp->srcmgr, &tokens->data[i]);
        if (part.len >= size - used) return nullptr;
        used += sc_pp_copy_text(text + used, part);
    }
    text[used] = '\0';
    if (used < 3 || text[0] != '<' || strchr(text, '>') != text + used - 1) return nullptr;
    text[used - 1] = '\0';
    return text + 1;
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
    ScFileId file = SC_FILE_NONE;
    if (sc_pp_is_curated_std_header(header)) {
        /* In quotes, a file of the program's own comes before the built-in header.
         * safec23.h is always built in: the file of that name is for C compilers. */
        bool own = quoted && strcmp(header, "safec23.h") != 0;
        if (own) file = sc_pp_load_beside(pp, current, header);
        if (file == SC_FILE_NONE) {
            bool has_limits = strcmp(header, "stdint.h") == 0 || strcmp(header, "safec23.h") == 0;
            return !has_limits || sc_pp_define_limits(pp);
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

static bool sc_pp_embed_limit(ScPpState *pp, const ScToken *line, size_t count, uint64_t *limit) {
    if (count == 0) return true;
    const char *name = sc_pp_identifier(line[0]) ? sc_intern_str(pp->intern, line[0].sym) : "";
    if (strcmp(name, "limit") != 0 && strcmp(name, "__limit__") != 0) {
        return sc_pp_embed_parameter_error(pp, line[0].span, "unsupported #embed parameter; expected limit(...)");
    }
    if (count < 2 || line[1].kind != SC_TOK_LPAREN) {
        return sc_pp_embed_parameter_error(pp, line[0].span, "expected '(' after #embed limit");
    }

    size_t end = 2, depth = 1;
    for (; end < count; ++end) {
        if (line[end].kind == SC_TOK_LPAREN) ++depth;
        else if (line[end].kind == SC_TOK_RPAREN && --depth == 0) break;
    }
    if (end == count) {
        return sc_pp_embed_parameter_error(pp, line[0].span, "expected ')' after #embed limit expression");
    }
    if (end + 1 < count) {
        return sc_pp_embed_parameter_error(pp, line[end + 1].span, "remove the extra #embed parameter");
    }

    ScPpValue value;
    if (!sc_pp_eval_integer_expr(pp, line[0].span, line + 2, end - 2, &value)) return false;
    if (!value.is_unsigned && (int64_t)value.bits < 0) {
        return sc_pp_embed_parameter_error(pp, line[0].span, "#embed limit must be nonnegative");
    }
    *limit = value.bits;
    return true;
}

static constexpr size_t SC_PP_MAX_EMBED_BYTES = 16 * 1024 * 1024;

static bool sc_pp_embed(ScPpState *pp, ScFileId current, ScSpan span,
                        const ScToken *line, size_t count, ScTokenVec *out) {
    if (count == 0 || line[0].kind != SC_TOK_STR_LIT) {
        sc_diag_error(pp->diag, "SC0027", span, "expected quoted file path after #embed");
        return false;
    }
    const char *path_str = sc_intern_str(pp->intern, line[0].sym);
    if (path_str[0] == '\0') {
        sc_diag_error(pp->diag, "SC0027", line[0].span, "expected non-empty file path after #embed");
        return false;
    }
    uint64_t limit = UINT64_MAX;
    if (!sc_pp_embed_limit(pp, line + 1, count - 1, &limit)) return false;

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
    size_t len = limit < resource->len ? (size_t)limit : resource->len;
    if (len > SC_PP_MAX_EMBED_BYTES) {
        return sc_pp_embed_parameter_error(pp, path.span, "#embed resource exceeds maximum byte limit");
    }
    for (size_t i = 0; i < len; ++i) {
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
        if (expanded.len == 0 || expanded.len > 2) {
            ok = sc_pp_macro_error(pp, span, "#line expects a positive line number and optional filename");
        } else {
            ScToken num = expanded.data[0].token;
            if (num.kind != SC_TOK_INT_LIT || !num.int_is_decimal || num.int_is_unsigned ||
                num.int_long_count != 0 || num.int_val == 0 || num.int_val > UINT32_MAX) {
                ok = sc_pp_macro_error(pp, num.span, "#line requires a positive decimal integer");
            } else if (expanded.len == 2 && expanded.data[1].token.kind != SC_TOK_STR_LIT) {
                ok = sc_pp_macro_error(pp, expanded.data[1].token.span,
                                       "#line filename must be a string literal");
            }
        }
    }
    free(expanded.data);
    return ok;
}

static bool sc_pp_eval_defined(ScPpState *pp, ScSpan span, const ScToken *args, size_t count, bool wanted,
                               const char *message, bool *result) {
    if (count != 1 || !sc_pp_identifier(args[0])) return sc_pp_macro_error(pp, span, message);
    *result = sc_pp_is_defined(pp->macros, args[0].sym) == wanted;
    return true;
}

static bool sc_pp_process_directive(ScPpState *pp, ScFileId file_id, ScPpCondStack *conds,
                                    const ScToken *line, size_t line_len, ScTokenVec *out) {
    if (line_len == 0) {
        return true; /* Empty # null directive */
    }
    bool currently_active = sc_pp_cond_active(conds, conds->depth);
    ScToken dir = line[0];
    const ScToken *args = line + 1;
    size_t arg_count = line_len - 1;
    const char *dir_name = (dir.kind == SC_TOK_IDENT || dir.kind == SC_TOK_KW_IF ||
                            dir.kind == SC_TOK_KW_ELSE)
                               ? sc_intern_str(pp->intern, dir.sym)
                               : "";

    if (strcmp(dir_name, "ifdef") == 0 || strcmp(dir_name, "ifndef") == 0) {
        if (conds->depth >= SC_PP_MAX_IF_DEPTH) {
            sc_diag_error(pp->diag, "SC0021", dir.span, "#if nesting too deep");
            return false;
        }
        bool cond = false;
        if (currently_active &&
            !sc_pp_eval_defined(pp, dir.span, args, arg_count, dir_name[2] != 'n',
                                "expected a single macro name after #ifdef/#ifndef", &cond)) {
            return false;
        }
        conds->frames[conds->depth++] = (ScPpCondFrame){
            .active = currently_active && cond,
            .taken = cond,
            .else_seen = false,
        };
        return true;
    }

    if (strcmp(dir_name, "if") == 0) {
        if (conds->depth >= SC_PP_MAX_IF_DEPTH) {
            sc_diag_error(pp->diag, "SC0021", dir.span, "#if nesting too deep");
            return false;
        }
        bool cond = false;
        if (currently_active && !sc_pp_eval_if_expr(pp, dir.span, args, arg_count, &cond)) {
            return false;
        }
        conds->frames[conds->depth++] = (ScPpCondFrame){
            .active = currently_active && cond,
            .taken = cond,
            .else_seen = false,
        };
        return true;
    }

    bool elifdef = strcmp(dir_name, "elifdef") == 0;
    bool elifndef = strcmp(dir_name, "elifndef") == 0;
    if (elifdef || elifndef || strcmp(dir_name, "elif") == 0 || strcmp(dir_name, "else") == 0) {
        bool is_else = dir.kind == SC_TOK_KW_ELSE;
        if (conds->depth == 0) {
            sc_diag_error(pp->diag, "SC0022", dir.span, "#elif or #else without matching #if");
            return false;
        }
        ScPpCondFrame *top = &conds->frames[conds->depth - 1];
        if (top->else_seen) {
            sc_diag_error(pp->diag, "SC0022", dir.span,
                          is_else ? "duplicate #else in conditional block" : "#elif after #else");
            return false;
        }
        if (is_else && arg_count != 0) {
            return sc_pp_macro_error(pp, args[0].span, "unexpected tokens after #else");
        }
        bool available = sc_pp_cond_active(conds, conds->depth - 1) && !top->taken;
        bool cond = is_else && available;
        if (available && !is_else &&
            !(elifdef || elifndef
                  ? sc_pp_eval_defined(pp, dir.span, args, arg_count, elifdef,
                                       "expected a single macro name after #elifdef/#elifndef", &cond)
                  : sc_pp_eval_if_expr(pp, dir.span, args, arg_count, &cond))) {
            return false;
        }
        top->active = cond;
        top->taken |= cond || is_else;
        top->else_seen |= is_else;
        return true;
    }

    if (strcmp(dir_name, "endif") == 0) {
        if (conds->depth == 0) {
            sc_diag_error(pp->diag, "SC0023", dir.span, "#endif without matching #if");
            return false;
        }
        if (arg_count != 0) {
            return sc_pp_macro_error(pp, args[0].span, "unexpected tokens after #endif");
        }
        conds->depth--;
        return true;
    }

    if (!currently_active) {
        return true;
    }
    if (strcmp(dir_name, "define") == 0) {
        return sc_pp_parse_define(pp, dir.span, args, arg_count);
    }
    if (strcmp(dir_name, "undef") == 0) {
        if (arg_count != 1 || !sc_pp_identifier(args[0])) {
            return sc_pp_macro_error(pp, dir.span, "expected a single macro name after #undef");
        }
        if (!sc_pp_check_name(pp, args[0], nullptr)) return false;
        sc_pp_undef(pp->macros, args[0].sym);
        return true;
    }
    if (strcmp(dir_name, "embed") == 0) {
        return sc_pp_embed(pp, file_id, dir.span, args, arg_count, out);
    }
    if (strcmp(dir_name, "include") == 0) {
        return sc_pp_include(pp, file_id, dir.span, args, arg_count, out);
    }
    if (strcmp(dir_name, "line") == 0) {
        return sc_pp_line_directive(pp, dir.span, args, arg_count);
    }
    if (strcmp(dir_name, "pragma") == 0) {
        return true;
    }
    if (strcmp(dir_name, "error") == 0) {
        return sc_pp_macro_error(pp, dir.span, "#error directive encountered");
    }
    return sc_pp_macro_error(pp, dir.span, "unsupported preprocessing directive");
}

/* Well-founded lexicographic measure for P07 termination:
 *   mu(pp, raw, i) = (SC_PP_MAX_INCLUDE_DEPTH - pp->include_depth, raw.len - i)
 * Every loop iteration strictly advances i (decreasing raw.len - i), and every
 * recursive #include strictly increases pp->include_depth while bounded by
 * SC_PP_MAX_INCLUDE_DEPTH. Conditional nesting is bounded by SC_PP_MAX_IF_DEPTH
 * and must return to depth 0 before EOF. */
static bool sc_pp_process_file(ScPpState *pp, ScFileId file_id, ScTokenVec *out) {
    if (pp->include_depth >= SC_PP_MAX_INCLUDE_DEPTH) {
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

    ScPpCondStack conds = {};
    size_t i = 0;
    bool ok = true;

    while (i < raw.len && raw.data[i].kind != SC_TOK_EOF) {
        size_t step_start = i;
        ScToken tok = raw.data[i];
        if (tok.kind == SC_TOK_HASH && tok.at_bol) {
            i++;
            /* Collect all tokens on this directive line (strictly advances i >= step_start + 1). */
            size_t line_start = i;
            while (i < raw.len && raw.data[i].kind != SC_TOK_EOF && !raw.data[i].at_bol) {
                i++;
            }
            if (!sc_pp_process_directive(pp, file_id, &conds, raw.data + line_start, i - line_start, out)) {
                ok = false;
                break;
            }
        } else {
            bool currently_active = sc_pp_cond_active(&conds, conds.depth);
            size_t start = i++;
            while (i < raw.len && raw.data[i].kind != SC_TOK_EOF &&
                   !(raw.data[i].kind == SC_TOK_HASH && raw.data[i].at_bol)) {
                ++i;
            }
            if (currently_active && !sc_pp_expand_source(pp, raw.data + start, i - start, out)) {
                ok = false;
                break;
            }
        }
        if (i <= step_start) abort(); /* Unreachable by construction; enforces strict measure drop. */
    }

    if (ok && conds.depth > 0) {
        sc_diag_error(pp->diag, "SC0026", sc_span_make(file_id, 0, 1),
                      "unterminated #if/#ifdef directive");
        ok = false;
    }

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

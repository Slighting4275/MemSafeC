/*
 * Pure preprocessor core: directive classification, curated standard header
 * predicates, conditional-stack state machine, #define/#undef validation,
 * `defined` operator syntax scanning, #if eval-kind mapping, #embed parameter
 * and limit validation, #line operand validation, include-depth and overflow-safe
 * stack-budget checks, strict-progress directive/source span scanning, checked
 * path joining, and line-splice-stripping angle-header assembly.
 *
 * The bootstrap emits this unit with `emit-c --lib`; pp_host.c owns ScPpState,
 * 4-tier include/#embed file resolution, <stdint.h> builtin caching, lexing and
 * ScTokenVec heap ownership, pp_expand_host / pp_eval_host integration, Linux
 * stack-floor probing, diagnostic emission, and the C API in pp.h.
 *
 * Stage 0 links pp.c instead, which build/safec23 does not link.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t PP_MAX_INCLUDE_DEPTH = 64U;
static constexpr uint32_t PP_MAX_IF_DEPTH = 64U;
static constexpr uint32_t PP_MAX_EMBED_BYTES = 16777216U;
static constexpr uint32_t PP_U32_MAX = 4294967295U;
static constexpr uint64_t PP_U64_MAX = 18446744073709551615ULL;
static constexpr uint64_t PP_I64_SIGN_BIT = 9223372036854775808ULL;

/* Subset of ScTokKind values from front/token.h; pp_host.c verifies each one
 * with static_assert. */
enum PpTokKind : uint16_t {
    PP_TOK_EOF = 0,
    PP_TOK_IDENT = 2,
    PP_TOK_INT_LIT = 4,
    PP_TOK_FLOAT_LIT = 5,
    PP_TOK_CHAR_LIT = 6,
    PP_TOK_STR_LIT = 7,
    PP_TOK_PP_NUMBER = 8,
    PP_TOK_KW_AUTO = 9,
    PP_TOK_KW_ELSE = 20,
    PP_TOK_KW_IF = 27,
    PP_TOK_KW_TRUE = 44,
    PP_TOK_KW_BIT_CAST = 65,
    PP_TOK_LPAREN = 66,
    PP_TOK_RPAREN = 67,
    PP_TOK_COMMA = 75,
    PP_TOK_ELLIPSIS = 78,
    PP_TOK_COLON = 80,
    PP_TOK_QUESTION = 82,
    PP_TOK_HASH = 83,
    PP_TOK_HASH2 = 84,
    PP_TOK_PLUS = 85,
    PP_TOK_MINUS = 88,
    PP_TOK_STAR = 91,
    PP_TOK_SLASH = 93,
    PP_TOK_PERCENT = 95,
    PP_TOK_AMP = 97,
    PP_TOK_AMPAMP = 98,
    PP_TOK_PIPE = 100,
    PP_TOK_PIPEPIPE = 101,
    PP_TOK_CARET = 103,
    PP_TOK_TILDE = 105,
    PP_TOK_BANG = 106,
    PP_TOK_BANG_EQ = 107,
    PP_TOK_EQEQ = 109,
    PP_TOK_LT = 110,
    PP_TOK_LT_EQ = 111,
    PP_TOK_LSHIFT = 112,
    PP_TOK_GT = 114,
    PP_TOK_GT_EQ = 115,
    PP_TOK_RSHIFT = 116,
};

/* Same values as ScPpEvalKind in front/pp_eval.h; pp_host.c checks every one. */
enum PpEvalKind : uint8_t {
    PP_EVAL_INT = 0,
    PP_EVAL_DECIMAL = 1,
    PP_EVAL_CHAR = 2,
    PP_EVAL_TRUE = 3,
    PP_EVAL_NAME = 4,
    PP_EVAL_DEFINED = 5,
    PP_EVAL_FLOAT = 6,
    PP_EVAL_LPAREN = 7,
    PP_EVAL_RPAREN = 8,
    PP_EVAL_QUESTION = 9,
    PP_EVAL_COLON = 10,
    PP_EVAL_BANG = 11,
    PP_EVAL_TILDE = 12,
    PP_EVAL_PIPEPIPE = 13,
    PP_EVAL_AMPAMP = 14,
    PP_EVAL_PIPE = 15,
    PP_EVAL_CARET = 16,
    PP_EVAL_AMP = 17,
    PP_EVAL_EQEQ = 18,
    PP_EVAL_BANG_EQ = 19,
    PP_EVAL_LT = 20,
    PP_EVAL_LT_EQ = 21,
    PP_EVAL_GT = 22,
    PP_EVAL_GT_EQ = 23,
    PP_EVAL_LSHIFT = 24,
    PP_EVAL_RSHIFT = 25,
    PP_EVAL_PLUS = 26,
    PP_EVAL_MINUS = 27,
    PP_EVAL_STAR = 28,
    PP_EVAL_SLASH = 29,
    PP_EVAL_PERCENT = 30,
    PP_EVAL_OTHER = 31,
};

enum PpDirectiveKind : uint8_t {
    PP_DIR_UNKNOWN = 0,
    PP_DIR_IFDEF = 1,
    PP_DIR_IFNDEF = 2,
    PP_DIR_IF = 3,
    PP_DIR_ELIF = 4,
    PP_DIR_ELIFDEF = 5,
    PP_DIR_ELIFNDEF = 6,
    PP_DIR_ELSE = 7,
    PP_DIR_ENDIF = 8,
    PP_DIR_DEFINE = 9,
    PP_DIR_UNDEF = 10,
    PP_DIR_EMBED = 11,
    PP_DIR_INCLUDE = 12,
    PP_DIR_LINE = 13,
    PP_DIR_PRAGMA = 14,
    PP_DIR_ERROR = 15,
};

enum PpCondStatus : uint8_t {
    PP_COND_OK = 0,
    PP_COND_TOO_DEEP = 1,
    PP_COND_NO_MATCHING_IF = 2,
    PP_COND_DUP_ELSE = 3,
    PP_COND_ELIF_AFTER_ELSE = 4,
    PP_COND_TRAILING_ELSE = 5,
    PP_COND_ENDIF_NO_IF = 6,
    PP_COND_TRAILING_ENDIF = 7,
    PP_COND_UNTERMINATED = 8,
};

enum PpMacroErr : uint8_t {
    PP_MACRO_OK = 0,
    PP_MACRO_NO_NAME = 1,
    PP_MACRO_NAME_DEFINED = 2,
    PP_MACRO_NAME_VA_ARGS = 3,
    PP_MACRO_NAME_VA_OPT = 4,
    PP_MACRO_BAD_PARAM = 5,
    PP_MACRO_DUP_PARAM = 6,
    PP_MACRO_NO_RPAREN = 7,
    PP_MACRO_BAD_HASH2 = 8,
    PP_MACRO_NONVARIADIC_VA = 9,
    PP_MACRO_HASH_NEEDS_PARAM = 10,
    PP_MACRO_NESTED_VA_OPT = 11,
    PP_MACRO_VA_OPT_NO_LPAREN = 12,
    PP_MACRO_VA_OPT_UNTERMINATED = 13,
    PP_MACRO_BAD_UNDEF = 14,
    PP_MACRO_BAD_IFDEF = 15,
};

enum PpEmbedParamStatus : uint8_t {
    PP_EMBED_NO_PARAMS = 0,
    PP_EMBED_HAS_LIMIT = 1,
    PP_EMBED_UNSUPPORTED_PARAM = 2,
    PP_EMBED_NO_LPAREN = 3,
    PP_EMBED_NO_RPAREN = 4,
    PP_EMBED_EXTRA_PARAM = 5,
};

enum PpEmbedLimitStatus : uint8_t {
    PP_EMBED_LIMIT_OK = 0,
    PP_EMBED_LIMIT_NEGATIVE = 1,
    PP_EMBED_LIMIT_TOO_BIG = 2,
};

enum PpLineStatus : uint8_t {
    PP_LINE_OK = 0,
    PP_LINE_BAD_ARITY = 1,
    PP_LINE_BAD_NUMBER = 2,
    PP_LINE_BAD_FILENAME = 3,
};

/* Lightweight POD token-view descriptor covering the fields needed by directive
 * parsing, macro validation, defined/#if scanning, #line, and span stepping. */
struct PpTok {
    uint64_t int_val;
    uint32_t sym;
    enum PpTokKind kind;
    uint8_t int_long_count;
    bool int_is_unsigned;
    bool int_is_decimal;
    bool at_bol;
    bool has_leading_space;
};

struct PpReservedSyms {
    uint32_t defined_sym;
    uint32_t va_args_sym;
    uint32_t va_opt_sym;
};

struct PpCondFrame {
    bool active;
    bool taken;
    bool else_seen;
};

struct PpCondStack {
    struct PpCondFrame frames[64];
    uint32_t depth;
};

struct PpCondBranchCheck {
    enum PpCondStatus status;
    bool should_eval;
    bool available;
};

struct PpDefineResult {
    enum PpMacroErr err;
    size_t fault_index;
    bool use_directive_span;
    uint32_t name;
    size_t params_start;
    size_t param_count;
    size_t body_start;
    size_t body_len;
    bool function_like;
    bool variadic;
};

struct PpDefinedScan {
    bool ok;
    size_t name_index;
    size_t next_index;
};

struct PpEmbedParamPlan {
    enum PpEmbedParamStatus status;
    size_t expr_start;
    size_t expr_len;
    size_t fault_index;
};

struct PpEmbedLenResult {
    enum PpEmbedLimitStatus status;
    size_t emit_len;
};

struct PpStackBudget {
    size_t bytes;
    bool overflow;
};

struct PpSpanStep {
    size_t item_start;
    size_t next;
    bool is_directive;
    bool done;
};

struct PpPathResult {
    size_t len;
    bool ok;
};

struct PpAngleResult {
    size_t start;
    size_t len;
    bool ok;
};

static bool pp_bytes_eq(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0U; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

bool pp_is_identifier(enum PpTokKind tok_kind) {
    return tok_kind == PP_TOK_IDENT ||
           (tok_kind >= PP_TOK_KW_AUTO && tok_kind <= PP_TOK_KW_BIT_CAST);
}

enum PpDirectiveKind pp_classify_directive(enum PpTokKind tok_kind, const uint8_t[_Slice] name) {
    if (tok_kind != PP_TOK_IDENT &&
        tok_kind != PP_TOK_KW_IF &&
        tok_kind != PP_TOK_KW_ELSE) {
        return PP_DIR_UNKNOWN;
    }
    if (pp_bytes_eq(name, "ifdef")) return PP_DIR_IFDEF;
    if (pp_bytes_eq(name, "ifndef")) return PP_DIR_IFNDEF;
    if (pp_bytes_eq(name, "if")) return PP_DIR_IF;
    if (pp_bytes_eq(name, "elif")) return PP_DIR_ELIF;
    if (pp_bytes_eq(name, "elifdef")) return PP_DIR_ELIFDEF;
    if (pp_bytes_eq(name, "elifndef")) return PP_DIR_ELIFNDEF;
    if (pp_bytes_eq(name, "else")) return PP_DIR_ELSE;
    if (pp_bytes_eq(name, "endif")) return PP_DIR_ENDIF;
    if (pp_bytes_eq(name, "define")) return PP_DIR_DEFINE;
    if (pp_bytes_eq(name, "undef")) return PP_DIR_UNDEF;
    if (pp_bytes_eq(name, "embed")) return PP_DIR_EMBED;
    if (pp_bytes_eq(name, "include")) return PP_DIR_INCLUDE;
    if (pp_bytes_eq(name, "line")) return PP_DIR_LINE;
    if (pp_bytes_eq(name, "pragma")) return PP_DIR_PRAGMA;
    if (pp_bytes_eq(name, "error")) return PP_DIR_ERROR;
    return PP_DIR_UNKNOWN;
}

bool pp_is_curated_std_header(const uint8_t[_Slice] name) {
    return pp_bytes_eq(name, "stdint.h") ||
           pp_bytes_eq(name, "stddef.h") ||
           pp_bytes_eq(name, "stdbool.h") ||
           pp_bytes_eq(name, "stdlib.h") ||
           pp_bytes_eq(name, "stdio.h") ||
           pp_bytes_eq(name, "string.h") ||
           pp_bytes_eq(name, "stdckdint.h") ||
           pp_bytes_eq(name, "assert.h") ||
           pp_bytes_eq(name, "limits.h") ||
           pp_bytes_eq(name, "safec23.h");
}

bool pp_header_needs_limits(const uint8_t[_Slice] name) {
    return pp_bytes_eq(name, "stdint.h") || pp_bytes_eq(name, "safec23.h");
}

bool pp_header_allows_user_shadow(const uint8_t[_Slice] name, bool quoted) {
    return quoted && !pp_bytes_eq(name, "safec23.h");
}

/* ---- Conditional-stack state machine ---- */

bool pp_cond_active(const struct PpCondStack *conds, uint32_t depth) {
    for (uint32_t i = 0U; i < depth; ++i) {
        if (!conds->frames[i].active) return false;
    }
    return true;
}

bool pp_cond_can_push(const struct PpCondStack *conds) {
    return conds->depth < PP_MAX_IF_DEPTH;
}

enum PpCondStatus pp_cond_push(struct PpCondStack *conds, bool outer_active, bool cond) {
    if (conds->depth >= PP_MAX_IF_DEPTH) {
        return PP_COND_TOO_DEEP;
    }
    conds->frames[conds->depth] = (struct PpCondFrame){
        .active = outer_active && cond,
        .taken = cond,
        .else_seen = false,
    };
    conds->depth = conds->depth + 1U;
    return PP_COND_OK;
}

struct PpCondBranchCheck pp_cond_check_branch(const struct PpCondStack *conds, bool is_else, size_t arg_count) {
    if (conds->depth == 0U) {
        return (struct PpCondBranchCheck){
            .status = PP_COND_NO_MATCHING_IF,
            .should_eval = false,
            .available = false,
        };
    }
    uint32_t parent_depth = conds->depth - 1U;
    struct PpCondFrame top = conds->frames[parent_depth];
    if (top.else_seen) {
        return (struct PpCondBranchCheck){
            .status = is_else ? PP_COND_DUP_ELSE : PP_COND_ELIF_AFTER_ELSE,
            .should_eval = false,
            .available = false,
        };
    }
    if (is_else && arg_count != 0U) {
        return (struct PpCondBranchCheck){
            .status = PP_COND_TRAILING_ELSE,
            .should_eval = false,
            .available = false,
        };
    }
    bool available = pp_cond_active(conds, parent_depth) && !top.taken;
    return (struct PpCondBranchCheck){
        .status = PP_COND_OK,
        .should_eval = available && !is_else,
        .available = available,
    };
}

enum PpCondStatus pp_cond_branch(struct PpCondStack *conds, bool is_else, size_t arg_count, bool eval_cond) {
    struct PpCondBranchCheck chk = pp_cond_check_branch(conds, is_else, arg_count);
    if (chk.status != PP_COND_OK) {
        return chk.status;
    }
    uint32_t top_idx = conds->depth - 1U;
    bool cond = is_else ? chk.available : (chk.available && eval_cond);
    conds->frames[top_idx].active = cond;
    if (cond || is_else) {
        conds->frames[top_idx].taken = true;
    }
    if (is_else) {
        conds->frames[top_idx].else_seen = true;
    }
    return PP_COND_OK;
}

enum PpCondStatus pp_cond_pop(struct PpCondStack *conds, size_t arg_count) {
    if (conds->depth == 0U) {
        return PP_COND_ENDIF_NO_IF;
    }
    if (arg_count != 0U) {
        return PP_COND_TRAILING_ENDIF;
    }
    conds->depth = conds->depth - 1U;
    return PP_COND_OK;
}

enum PpCondStatus pp_cond_check_eof(const struct PpCondStack *conds) {
    return conds->depth > 0U ? PP_COND_UNTERMINATED : PP_COND_OK;
}

/* ---- #define / #undef / #ifdef argument validation ---- */

static enum PpMacroErr pp_check_reserved_name(uint32_t sym, struct PpReservedSyms syms) {
    if (sym == syms.defined_sym) return PP_MACRO_NAME_DEFINED;
    if (sym == syms.va_args_sym) return PP_MACRO_NAME_VA_ARGS;
    if (sym == syms.va_opt_sym) return PP_MACRO_NAME_VA_OPT;
    return PP_MACRO_OK;
}

static bool pp_can_stringize(const struct PpTok[_Slice] line, size_t params_start, size_t param_count,
                             struct PpReservedSyms syms, struct PpTok tok) {
    if (!pp_is_identifier(tok.kind)) return false;
    if (tok.sym == syms.va_args_sym || tok.sym == syms.va_opt_sym) return true;
    for (size_t p = 0U; p < param_count; ++p) {
        if (line[params_start + 2U * p].sym == tok.sym) return true;
    }
    return false;
}

static struct PpDefineResult pp_define_fail(enum PpMacroErr err, size_t fault_index, bool use_directive_span) {
    return (struct PpDefineResult){
        .err = err,
        .fault_index = fault_index,
        .use_directive_span = use_directive_span,
        .name = 0U,
        .params_start = 0U,
        .param_count = 0U,
        .body_start = 0U,
        .body_len = 0U,
        .function_like = false,
        .variadic = false,
    };
}

struct PpDefineResult pp_parse_define(const struct PpTok[_Slice] line, struct PpReservedSyms syms) {
    if (line.len == 0U || !pp_is_identifier(line[0].kind)) {
        return pp_define_fail(PP_MACRO_NO_NAME, 0U, true);
    }
    enum PpMacroErr reserved = pp_check_reserved_name(line[0].sym, syms);
    if (reserved != PP_MACRO_OK) {
        return pp_define_fail(reserved, 0U, false);
    }

    uint32_t name = line[0].sym;
    bool function_like = false;
    bool variadic = false;
    size_t params_start = 0U;
    size_t param_count = 0U;
    size_t pos = 1U;

    if (pos < line.len && line[pos].kind == PP_TOK_LPAREN && !line[pos].has_leading_space) {
        function_like = true;
        params_start = 2U;
        ++pos;
        if (pos < line.len && line[pos].kind != PP_TOK_RPAREN) {
            for (;;) {
                if (pos < line.len && line[pos].kind == PP_TOK_ELLIPSIS) {
                    variadic = true;
                    ++pos;
                    break;
                }
                if (pos == line.len || !pp_is_identifier(line[pos].kind) ||
                    line[pos].sym == syms.va_args_sym || line[pos].sym == syms.va_opt_sym) {
                    return pp_define_fail(PP_MACRO_BAD_PARAM, 0U, true);
                }
                for (size_t p = 0U; p < param_count; ++p) {
                    if (line[params_start + 2U * p].sym == line[pos].sym) {
                        return pp_define_fail(PP_MACRO_DUP_PARAM, pos, false);
                    }
                }
                ++param_count;
                ++pos;
                if (pos == line.len || line[pos].kind != PP_TOK_COMMA) {
                    break;
                }
                ++pos;
            }
        }
        if (pos == line.len || line[pos].kind != PP_TOK_RPAREN) {
            return pp_define_fail(PP_MACRO_NO_RPAREN, 0U, true);
        }
        ++pos;
    }

    size_t body_start = pos;
    size_t body_len = line.len - pos;
    if (body_len != 0U &&
        (line[pos].kind == PP_TOK_HASH2 || line[line.len - 1U].kind == PP_TOK_HASH2)) {
        return pp_define_fail(PP_MACRO_BAD_HASH2, 0U, true);
    }

    for (size_t k = pos; k < line.len; ++k) {
        if (pp_is_identifier(line[k].kind) &&
            (line[k].sym == syms.va_args_sym || line[k].sym == syms.va_opt_sym) &&
            !variadic) {
            return pp_define_fail(PP_MACRO_NONVARIADIC_VA, k, false);
        }
    }

    if (function_like) {
        size_t opt_end = 0U;
        for (size_t i = 0U; i < body_len; ++i) {
            size_t idx = body_start + i;
            if (line[idx].kind == PP_TOK_HASH &&
                (i + 1U == body_len || !pp_can_stringize(line, params_start, param_count, syms, line[idx + 1U]))) {
                return pp_define_fail(PP_MACRO_HASH_NEEDS_PARAM, idx, false);
            }
            if (!pp_is_identifier(line[idx].kind) || line[idx].sym != syms.va_opt_sym) {
                continue;
            }
            if (i < opt_end) {
                return pp_define_fail(PP_MACRO_NESTED_VA_OPT, idx, false);
            }
            size_t open = i + 1U;
            if (open == body_len || line[body_start + open].kind != PP_TOK_LPAREN) {
                return pp_define_fail(PP_MACRO_VA_OPT_NO_LPAREN, idx, false);
            }
            size_t depth = 1U;
            opt_end = open + 1U;
            while (opt_end < body_len) {
                if (line[body_start + opt_end].kind == PP_TOK_LPAREN) {
                    ++depth;
                } else if (line[body_start + opt_end].kind == PP_TOK_RPAREN) {
                    --depth;
                    if (depth == 0U) break;
                }
                ++opt_end;
            }
            if (opt_end == body_len) {
                return pp_define_fail(PP_MACRO_VA_OPT_UNTERMINATED, idx, false);
            }
            bool starts = line[body_start + open + 1U].kind == PP_TOK_HASH2;
            bool ends = line[body_start + opt_end - 1U].kind == PP_TOK_HASH2;
            if (starts || ends) {
                size_t fault = starts ? (body_start + open + 1U) : (body_start + opt_end - 1U);
                return pp_define_fail(PP_MACRO_BAD_HASH2, fault, false);
            }
        }
    }

    return (struct PpDefineResult){
        .err = PP_MACRO_OK,
        .fault_index = 0U,
        .use_directive_span = false,
        .name = name,
        .params_start = params_start,
        .param_count = param_count,
        .body_start = body_start,
        .body_len = body_len,
        .function_like = function_like,
        .variadic = variadic,
    };
}

enum PpMacroErr pp_check_undef(const struct PpTok[_Slice] args, struct PpReservedSyms syms) {
    if (args.len != 1U || !pp_is_identifier(args[0].kind)) {
        return PP_MACRO_BAD_UNDEF;
    }
    return pp_check_reserved_name(args[0].sym, syms);
}

enum PpMacroErr pp_check_defined_arg(const struct PpTok[_Slice] args) {
    if (args.len != 1U || !pp_is_identifier(args[0].kind)) {
        return PP_MACRO_BAD_IFDEF;
    }
    return PP_MACRO_OK;
}

/* ---- `defined` operator scanner & #if eval-kind mapper ---- */

struct PpDefinedScan pp_scan_defined(const struct PpTok[_Slice] line, size_t at) {
    /* Bounds-checked read of line[at] confirms caller passed a valid index. */
    enum PpTokKind first_kind = line[at].kind;
    (void)first_kind;
    size_t i = at + 1U;
    bool parens = i < line.len && line[i].kind == PP_TOK_LPAREN;
    if (parens) {
        ++i;
    }
    if (i >= line.len || !pp_is_identifier(line[i].kind)) {
        return (struct PpDefinedScan){ .ok = false, .name_index = at, .next_index = at + 1U };
    }
    if (parens && (i + 1U >= line.len || line[i + 1U].kind != PP_TOK_RPAREN)) {
        return (struct PpDefinedScan){ .ok = false, .name_index = at, .next_index = at + 1U };
    }
    return (struct PpDefinedScan){
        .ok = true,
        .name_index = i,
        .next_index = parens ? (i + 2U) : (i + 1U),
    };
}

enum PpEvalKind pp_eval_kind(struct PpTok tok, uint32_t defined_sym) {
    if (tok.kind == PP_TOK_INT_LIT) {
        return tok.int_is_decimal && !tok.int_is_unsigned ? PP_EVAL_DECIMAL : PP_EVAL_INT;
    }
    if (tok.kind == PP_TOK_CHAR_LIT) return PP_EVAL_CHAR;
    if (tok.kind == PP_TOK_FLOAT_LIT) return PP_EVAL_FLOAT;
    if (tok.kind == PP_TOK_KW_TRUE) return PP_EVAL_TRUE;
    if (tok.kind == PP_TOK_LPAREN) return PP_EVAL_LPAREN;
    if (tok.kind == PP_TOK_RPAREN) return PP_EVAL_RPAREN;
    if (tok.kind == PP_TOK_QUESTION) return PP_EVAL_QUESTION;
    if (tok.kind == PP_TOK_COLON) return PP_EVAL_COLON;
    if (tok.kind == PP_TOK_BANG) return PP_EVAL_BANG;
    if (tok.kind == PP_TOK_TILDE) return PP_EVAL_TILDE;
    if (tok.kind == PP_TOK_PIPEPIPE) return PP_EVAL_PIPEPIPE;
    if (tok.kind == PP_TOK_AMPAMP) return PP_EVAL_AMPAMP;
    if (tok.kind == PP_TOK_PIPE) return PP_EVAL_PIPE;
    if (tok.kind == PP_TOK_CARET) return PP_EVAL_CARET;
    if (tok.kind == PP_TOK_AMP) return PP_EVAL_AMP;
    if (tok.kind == PP_TOK_EQEQ) return PP_EVAL_EQEQ;
    if (tok.kind == PP_TOK_BANG_EQ) return PP_EVAL_BANG_EQ;
    if (tok.kind == PP_TOK_LT) return PP_EVAL_LT;
    if (tok.kind == PP_TOK_LT_EQ) return PP_EVAL_LT_EQ;
    if (tok.kind == PP_TOK_GT) return PP_EVAL_GT;
    if (tok.kind == PP_TOK_GT_EQ) return PP_EVAL_GT_EQ;
    if (tok.kind == PP_TOK_LSHIFT) return PP_EVAL_LSHIFT;
    if (tok.kind == PP_TOK_RSHIFT) return PP_EVAL_RSHIFT;
    if (tok.kind == PP_TOK_PLUS) return PP_EVAL_PLUS;
    if (tok.kind == PP_TOK_MINUS) return PP_EVAL_MINUS;
    if (tok.kind == PP_TOK_STAR) return PP_EVAL_STAR;
    if (tok.kind == PP_TOK_SLASH) return PP_EVAL_SLASH;
    if (tok.kind == PP_TOK_PERCENT) return PP_EVAL_PERCENT;
    if (!pp_is_identifier(tok.kind)) return PP_EVAL_OTHER;
    return tok.kind == PP_TOK_IDENT && tok.sym == defined_sym ? PP_EVAL_DEFINED : PP_EVAL_NAME;
}

/* ---- #embed parameter & limit validation ---- */

struct PpEmbedParamPlan pp_parse_embed_params(const struct PpTok[_Slice] args, const uint8_t[_Slice] first_name) {
    if (args.len == 0U) {
        return (struct PpEmbedParamPlan){
            .status = PP_EMBED_NO_PARAMS,
            .expr_start = 0U,
            .expr_len = 0U,
            .fault_index = 0U,
        };
    }
    if (!pp_is_identifier(args[0].kind) ||
        (!pp_bytes_eq(first_name, "limit") && !pp_bytes_eq(first_name, "__limit__"))) {
        return (struct PpEmbedParamPlan){
            .status = PP_EMBED_UNSUPPORTED_PARAM,
            .expr_start = 0U,
            .expr_len = 0U,
            .fault_index = 0U,
        };
    }
    if (args.len < 2U || args[1].kind != PP_TOK_LPAREN) {
        return (struct PpEmbedParamPlan){
            .status = PP_EMBED_NO_LPAREN,
            .expr_start = 0U,
            .expr_len = 0U,
            .fault_index = 0U,
        };
    }
    size_t end = 2U;
    size_t depth = 1U;
    while (end < args.len) {
        if (args[end].kind == PP_TOK_LPAREN) {
            ++depth;
        } else if (args[end].kind == PP_TOK_RPAREN) {
            --depth;
            if (depth == 0U) break;
        }
        ++end;
    }
    if (end == args.len) {
        return (struct PpEmbedParamPlan){
            .status = PP_EMBED_NO_RPAREN,
            .expr_start = 0U,
            .expr_len = 0U,
            .fault_index = 0U,
        };
    }
    if (end + 1U < args.len) {
        return (struct PpEmbedParamPlan){
            .status = PP_EMBED_EXTRA_PARAM,
            .expr_start = 0U,
            .expr_len = 0U,
            .fault_index = end + 1U,
        };
    }
    return (struct PpEmbedParamPlan){
        .status = PP_EMBED_HAS_LIMIT,
        .expr_start = 2U,
        .expr_len = end - 2U,
        .fault_index = 0U,
    };
}

bool pp_embed_limit_nonneg(uint64_t bits, bool is_unsigned) {
    return is_unsigned || bits < PP_I64_SIGN_BIT;
}

struct PpEmbedLenResult pp_embed_clamp_len(uint64_t limit, bool has_limit, bool limit_is_unsigned, size_t resource_len) {
    if (has_limit && !pp_embed_limit_nonneg(limit, limit_is_unsigned)) {
        return (struct PpEmbedLenResult){ .status = PP_EMBED_LIMIT_NEGATIVE, .emit_len = 0U };
    }
    size_t len = resource_len;
    if (has_limit && limit < (uint64_t)resource_len) {
        len = (size_t)limit;
    }
    if (len > (size_t)PP_MAX_EMBED_BYTES) {
        return (struct PpEmbedLenResult){ .status = PP_EMBED_LIMIT_TOO_BIG, .emit_len = 0U };
    }
    return (struct PpEmbedLenResult){ .status = PP_EMBED_LIMIT_OK, .emit_len = len };
}

/* ---- #line operand validation ---- */

enum PpLineStatus pp_validate_line(const struct PpTok[_Slice] expanded) {
    if (expanded.len == 0U || expanded.len > 2U) {
        return PP_LINE_BAD_ARITY;
    }
    struct PpTok num = expanded[0];
    if (num.kind != PP_TOK_INT_LIT || !num.int_is_decimal || num.int_is_unsigned ||
        num.int_long_count != 0U || num.int_val == 0ULL || num.int_val > (uint64_t)PP_U32_MAX) {
        return PP_LINE_BAD_NUMBER;
    }
    if (expanded.len == 2U && expanded[1].kind != PP_TOK_STR_LIT) {
        return PP_LINE_BAD_FILENAME;
    }
    return PP_LINE_OK;
}

/* ---- Include depth, eval stack budget, span stepping, paths, angle headers ---- */

bool pp_include_depth_ok(uint32_t depth) {
    return depth < PP_MAX_INCLUDE_DEPTH;
}

struct PpStackBudget pp_eval_stack_budget(size_t token_count, uint32_t max_depth, size_t level_bytes) {
    size_t levels = token_count < (size_t)max_depth ? (token_count + 1U) : (size_t)max_depth;
    if (levels == 0U || level_bytes == 0U) {
        return (struct PpStackBudget){ .bytes = 0U, .overflow = false };
    }
    size_t max_size = (size_t)0 - (size_t)1;
    if (levels > max_size / level_bytes) {
        return (struct PpStackBudget){ .bytes = max_size, .overflow = true };
    }
    return (struct PpStackBudget){ .bytes = levels * level_bytes, .overflow = false };
}

bool pp_stack_has_room(uint64_t frame_addr, uint64_t stack_floor, size_t token_count,
                       uint32_t max_depth, size_t level_bytes) {
    struct PpStackBudget budget = pp_eval_stack_budget(token_count, max_depth, level_bytes);
    if (budget.overflow) return false;
    uint64_t need = (uint64_t)budget.bytes;
    if (stack_floor > PP_U64_MAX - need) return false;
    return frame_addr >= stack_floor + need;
}

/* Strict-progress directive/source span scanner: whenever done == false,
 * next > start holds by construction. */
struct PpSpanStep pp_next_span(const struct PpTok[_Slice] raw, size_t start) {
    if (start >= raw.len || raw[start].kind == PP_TOK_EOF) {
        return (struct PpSpanStep){
            .item_start = start,
            .next = start,
            .is_directive = false,
            .done = true,
        };
    }
    if (raw[start].kind == PP_TOK_HASH && raw[start].at_bol) {
        size_t line_start = start + 1U;
        size_t next = line_start;
        while (next < raw.len && raw[next].kind != PP_TOK_EOF && !raw[next].at_bol) {
            ++next;
        }
        return (struct PpSpanStep){
            .item_start = line_start,
            .next = next,
            .is_directive = true,
            .done = false,
        };
    }
    size_t next = start + 1U;
    while (next < raw.len && raw[next].kind != PP_TOK_EOF &&
           !(raw[next].kind == PP_TOK_HASH && raw[next].at_bol)) {
        ++next;
    }
    return (struct PpSpanStep){
        .item_start = start,
        .next = next,
        .is_directive = false,
        .done = false,
    };
}

/* Checked path join: writes "dir/rel\0" into out with explicit unsigned bounds
 * checks (zero silent truncation, rejects empty rel or insufficient capacity). */
struct PpPathResult pp_join_path(uint8_t[_Slice] out, const uint8_t[_Slice] dir, const uint8_t[_Slice] rel) {
    if (rel.len == 0U || out.len == 0U || dir.len >= out.len) {
        return (struct PpPathResult){ .len = 0U, .ok = false };
    }
    size_t rem = out.len - dir.len;
    if (rem < 2U || rel.len > rem - 2U) {
        return (struct PpPathResult){ .len = 0U, .ok = false };
    }
    for (size_t i = 0U; i < dir.len; ++i) {
        out[i] = dir[i];
    }
    out[dir.len] = (uint8_t)'/';
    for (size_t i = 0U; i < rel.len; ++i) {
        out[dir.len + 1U + i] = rel[i];
    }
    size_t total = dir.len + 1U + rel.len;
    out[total] = 0U;
    return (struct PpPathResult){ .len = total, .ok = true };
}

static size_t pp_splice_len(const uint8_t[_Slice] text, size_t at) {
    if (text[at] != (uint8_t)'\\') return 0U;
    size_t rem = text.len - at;
    if (rem > 1U && text[at + 1U] == (uint8_t)'\n') return 2U;
    if (rem > 2U && text[at + 1U] == (uint8_t)'\r' && text[at + 2U] == (uint8_t)'\n') return 3U;
    return 0U;
}

/* Copies src into out while stripping `\\\n` and `\\\r\n` splices (single pass,
 * no re-splicing). Caller ensures out has room for the stripped bytes. */
size_t pp_strip_line_splices(const uint8_t[_Slice] src, uint8_t[_Slice] out) {
    size_t used = 0U;
    size_t at = 0U;
    while (at < src.len) {
        size_t sp = pp_splice_len(src, at);
        if (sp == 0U) {
            out[used] = src[at];
            ++used;
            ++at;
        } else {
            at += sp;
        }
    }
    return used;
}

/* Appends one token's raw spelling into out[*used..], checking raw length
 * against remaining room (preserving trailing NUL slot) and stripping splices. */
bool pp_angle_append(uint8_t[_Slice] out, size_t *used, const uint8_t[_Slice] part) {
    if (*used >= out.len) return false;
    if (part.len >= out.len - *used) return false;
    size_t written = pp_strip_line_splices(part, out[*used..]);
    *used = *used + written;
    return true;
}

/* Finalizes an assembled angle-bracket header in buf[..used]: writes NUL at
 * buf[used], verifies `<...>` with a single `>` at the final byte and no NUL
 * bytes inside, then replaces the closing `>` with NUL. */
struct PpAngleResult pp_angle_finish(uint8_t[_Slice] buf, size_t used) {
    buf[used] = 0U;
    if (used < 3U || buf[0] != (uint8_t)'<') {
        return (struct PpAngleResult){ .start = 0U, .len = 0U, .ok = false };
    }
    size_t close_pos = used;
    for (size_t i = 0U; i < used; ++i) {
        if (buf[i] == 0U) {
            return (struct PpAngleResult){ .start = 0U, .len = 0U, .ok = false };
        }
        if (buf[i] == (uint8_t)'>') {
            close_pos = i;
            break;
        }
    }
    if (close_pos != used - 1U) {
        return (struct PpAngleResult){ .start = 0U, .len = 0U, .ok = false };
    }
    buf[used - 1U] = 0U;
    return (struct PpAngleResult){ .start = 1U, .len = used - 2U, .ok = true };
}

/* Single-slice helper combining line-splice stripping and angle-header validation. */
struct PpAngleResult pp_join_angle_header(const uint8_t[_Slice] raw, uint8_t[_Slice] out) {
    size_t used = 0U;
    if (!pp_angle_append(out, &used, raw)) {
        return (struct PpAngleResult){ .start = 0U, .len = 0U, .ok = false };
    }
    return pp_angle_finish(out, used);
}

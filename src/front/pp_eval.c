/*
 * The evaluator of pp_eval.h in C23, for stage 0 only: it cannot link pp_eval.sc, which
 * it has to emit. build/safec23 links pp_eval_host.c. selfhost_wf_test compares the two,
 * so a change here belongs in pp_eval.sc too.
 */

#include "front/pp_eval.h"

#include <stdckdint.h>

typedef struct ScPpEval {
    const ScPpEvalToken *tokens;
    size_t count, pos;
    size_t fault;
    uint32_t depth, max_depth;
    ScPpEvalStatus status;
} ScPpEval;

static bool sc_pp_take(ScPpEval *expr, ScPpEvalKind kind) {
    if (expr->pos == expr->count || expr->tokens[expr->pos].kind != kind) return false;
    ++expr->pos;
    return true;
}

/* Only the first error counts. */
static ScPpValue sc_pp_fail(ScPpEval *expr, size_t at, ScPpEvalStatus status) {
    if (expr->status == SC_PP_EVAL_OK) {
        expr->status = status;
        expr->fault = at;
    }
    return (ScPpValue){};
}

/* At the next token, or at the last one if there is none. */
static ScPpValue sc_pp_fail_here(ScPpEval *expr, ScPpEvalStatus status) {
    return sc_pp_fail(expr, expr->pos < expr->count || expr->count == 0 ? expr->pos : expr->count - 1, status);
}

static unsigned sc_pp_precedence(ScPpEvalKind op) {
    switch (op) {
        case SC_PP_EVAL_PIPEPIPE: return 1;
        case SC_PP_EVAL_AMPAMP: return 2;
        case SC_PP_EVAL_PIPE: return 3;
        case SC_PP_EVAL_CARET: return 4;
        case SC_PP_EVAL_AMP: return 5;
        case SC_PP_EVAL_EQEQ: case SC_PP_EVAL_BANG_EQ: return 6;
        case SC_PP_EVAL_LT: case SC_PP_EVAL_LT_EQ: case SC_PP_EVAL_GT: case SC_PP_EVAL_GT_EQ: return 7;
        case SC_PP_EVAL_LSHIFT: case SC_PP_EVAL_RSHIFT: return 8;
        case SC_PP_EVAL_PLUS: case SC_PP_EVAL_MINUS: return 9;
        case SC_PP_EVAL_STAR: case SC_PP_EVAL_SLASH: case SC_PP_EVAL_PERCENT: return 10;
        default: return 0;
    }
}

static ScPpValue sc_pp_apply_op(ScPpEval *expr, size_t at, ScPpValue left, ScPpValue right, bool evaluate) {
    uint64_t a = left.bits, b = right.bits;
    int64_t sa = (int64_t)a, sb = (int64_t)b, signed_result;
    bool is_unsigned = left.is_unsigned || right.is_unsigned;
    ScPpEvalKind op = expr->tokens[at].kind;
    switch (op) {
        case SC_PP_EVAL_PIPEPIPE: return (ScPpValue){ .bits = a != 0 || b != 0 };
        case SC_PP_EVAL_AMPAMP: return (ScPpValue){ .bits = a != 0 && b != 0 };
        case SC_PP_EVAL_PIPE: return (ScPpValue){ a | b, is_unsigned };
        case SC_PP_EVAL_CARET: return (ScPpValue){ a ^ b, is_unsigned };
        case SC_PP_EVAL_AMP: return (ScPpValue){ a & b, is_unsigned };
        case SC_PP_EVAL_EQEQ: return (ScPpValue){ .bits = a == b };
        case SC_PP_EVAL_BANG_EQ: return (ScPpValue){ .bits = a != b };
        case SC_PP_EVAL_LT: return (ScPpValue){ .bits = is_unsigned ? a < b : sa < sb };
        case SC_PP_EVAL_LT_EQ: return (ScPpValue){ .bits = is_unsigned ? a <= b : sa <= sb };
        case SC_PP_EVAL_GT: return (ScPpValue){ .bits = is_unsigned ? a > b : sa > sb };
        case SC_PP_EVAL_GT_EQ: return (ScPpValue){ .bits = is_unsigned ? a >= b : sa >= sb };
        case SC_PP_EVAL_LSHIFT:
        case SC_PP_EVAL_RSHIFT:
            if (!evaluate) return (ScPpValue){ 0, left.is_unsigned };
            if (b >= 64) return sc_pp_fail(expr, at, SC_PP_EVAL_SHIFT_COUNT);
            if (op == SC_PP_EVAL_LSHIFT && !left.is_unsigned) {
                if (sa < 0) return sc_pp_fail(expr, at, SC_PP_EVAL_SHIFT_NEGATIVE);
                if (a > (uint64_t)INT64_MAX >> b) break;
            }
            return (ScPpValue){ op == SC_PP_EVAL_LSHIFT ? a << b :
                                left.is_unsigned ? a >> b : (uint64_t)(sa >> b), left.is_unsigned };
        case SC_PP_EVAL_PLUS:
            if (evaluate && !is_unsigned && ckd_add(&signed_result, sa, sb)) break;
            return (ScPpValue){ a + b, is_unsigned };
        case SC_PP_EVAL_MINUS:
            if (evaluate && !is_unsigned && ckd_sub(&signed_result, sa, sb)) break;
            return (ScPpValue){ a - b, is_unsigned };
        case SC_PP_EVAL_STAR:
            if (evaluate && !is_unsigned && ckd_mul(&signed_result, sa, sb)) break;
            return (ScPpValue){ a * b, is_unsigned };
        case SC_PP_EVAL_SLASH:
        case SC_PP_EVAL_PERCENT:
            if (!evaluate) return (ScPpValue){ 0, is_unsigned };
            if (b == 0) return sc_pp_fail(expr, at, op == SC_PP_EVAL_SLASH ? SC_PP_EVAL_DIV_ZERO : SC_PP_EVAL_REM_ZERO);
            if (!is_unsigned && sa == INT64_MIN && sb == -1) {
                return sc_pp_fail(expr, at, op == SC_PP_EVAL_SLASH ? SC_PP_EVAL_DIV_OVERFLOW : SC_PP_EVAL_REM_OVERFLOW);
            }
            return (ScPpValue){ op == SC_PP_EVAL_SLASH ? (is_unsigned ? a / b : (uint64_t)(sa / sb)) :
                                                         (is_unsigned ? a % b : (uint64_t)(sa % sb)), is_unsigned };
        default: return sc_pp_fail(expr, at, SC_PP_EVAL_EXTRA_TOKEN); /* Not reached: the callers pass operators. */
    }
    return sc_pp_fail(expr, at, SC_PP_EVAL_SIGNED_OVERFLOW);
}

static ScPpValue sc_pp_parse_integer_expr(ScPpEval *expr, unsigned precedence, bool evaluate);

static ScPpValue sc_pp_parse_integer_operand(ScPpEval *expr, bool evaluate) {
    if (expr->pos == expr->count) return sc_pp_fail_here(expr, SC_PP_EVAL_NO_OPERAND);
    const size_t at = expr->pos++;
    const ScPpEvalToken tok = expr->tokens[at];
    switch (tok.kind) {
        case SC_PP_EVAL_LPAREN: {
            ScPpValue result = sc_pp_parse_integer_expr(expr, 0, evaluate);
            if (!sc_pp_take(expr, SC_PP_EVAL_RPAREN)) sc_pp_fail_here(expr, SC_PP_EVAL_NO_RPAREN);
            return result;
        }
        case SC_PP_EVAL_CHAR: return (ScPpValue){ .bits = tok.value };
        case SC_PP_EVAL_INT: return (ScPpValue){ tok.value, tok.is_unsigned || tok.value > INT64_MAX };
        case SC_PP_EVAL_DECIMAL:
            if (tok.value > INT64_MAX) return sc_pp_fail(expr, at, SC_PP_EVAL_BIG_DECIMAL);
            return (ScPpValue){ .bits = tok.value };
        case SC_PP_EVAL_TRUE: return (ScPpValue){ .bits = 1 };
        case SC_PP_EVAL_NAME: return (ScPpValue){};
        case SC_PP_EVAL_DEFINED: return sc_pp_fail(expr, at, SC_PP_EVAL_HAS_DEFINED);
        case SC_PP_EVAL_FLOAT: return sc_pp_fail(expr, at, SC_PP_EVAL_HAS_FLOAT);
        case SC_PP_EVAL_PLUS: case SC_PP_EVAL_MINUS: case SC_PP_EVAL_TILDE: case SC_PP_EVAL_BANG: {
            ScPpValue result = sc_pp_parse_integer_expr(expr, 11, evaluate);
            if (tok.kind == SC_PP_EVAL_MINUS) return sc_pp_apply_op(expr, at, (ScPpValue){}, result, evaluate);
            if (tok.kind == SC_PP_EVAL_TILDE) result.bits = ~result.bits;
            if (tok.kind == SC_PP_EVAL_BANG) result = (ScPpValue){ .bits = result.bits == 0 };
            return result;
        }
        default: return sc_pp_fail(expr, at, SC_PP_EVAL_BAD_OPERAND);
    }
}

static ScPpValue sc_pp_parse_integer_expr(ScPpEval *expr, unsigned precedence, bool evaluate) {
    if (expr->depth >= expr->max_depth) return sc_pp_fail_here(expr, SC_PP_EVAL_TOO_DEEP);
    ++expr->depth;
    ScPpValue left = sc_pp_parse_integer_operand(expr, evaluate);
    while (expr->status == SC_PP_EVAL_OK && expr->pos < expr->count) {
        const size_t at = expr->pos;
        const ScPpEvalKind op = expr->tokens[at].kind;
        unsigned next = sc_pp_precedence(op);
        if (next == 0 || next < precedence) break;
        ++expr->pos;
        bool take_right = !((op == SC_PP_EVAL_PIPEPIPE && left.bits != 0) || (op == SC_PP_EVAL_AMPAMP && left.bits == 0));
        ScPpValue right = sc_pp_parse_integer_expr(expr, next + 1, evaluate && take_right);
        left = sc_pp_apply_op(expr, at, left, right, evaluate);
    }
    if (expr->status == SC_PP_EVAL_OK && precedence == 0 && sc_pp_take(expr, SC_PP_EVAL_QUESTION)) {
        ScPpValue yes = sc_pp_parse_integer_expr(expr, 0, evaluate && left.bits != 0);
        if (!sc_pp_take(expr, SC_PP_EVAL_COLON)) sc_pp_fail_here(expr, SC_PP_EVAL_NO_COLON);
        ScPpValue no = expr->status == SC_PP_EVAL_OK ? sc_pp_parse_integer_expr(expr, 0, evaluate && left.bits == 0) :
                                                       (ScPpValue){};
        left = (ScPpValue){ left.bits != 0 ? yes.bits : no.bits, yes.is_unsigned || no.is_unsigned };
    }
    --expr->depth;
    return left;
}

ScPpEvalResult sc_pp_eval(const ScPpEvalToken *tokens, size_t count, uint32_t max_depth) {
    ScPpEval expr = { .tokens = tokens, .count = count,
                      .max_depth = max_depth < SC_PP_EVAL_MAX_DEPTH ? max_depth : SC_PP_EVAL_MAX_DEPTH };
    ScPpValue value = sc_pp_parse_integer_expr(&expr, 0, true);
    if (expr.pos != expr.count) sc_pp_fail_here(&expr, SC_PP_EVAL_EXTRA_TOKEN);
    if (expr.status != SC_PP_EVAL_OK) return (ScPpEvalResult){ .status = expr.status, .fault = expr.fault };
    return (ScPpEvalResult){ .value = value };
}

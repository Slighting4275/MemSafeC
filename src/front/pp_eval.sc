/*
 * The evaluator of #if, #elif and #embed limit(...) in Safe C23. The bootstrap emits this
 * unit with `emit-c --lib`; pp_eval_host.c adapts it to the C API in pp_eval.h.
 *
 * Nothing here allocates. pp.c has already expanded the macros and turned each token into
 * a kind, a value and a sign. This module parses them by precedence and computes in 64
 * bits. The first error ends the evaluation, and the result says which token is at fault.
 *
 * Recursion is bounded by a depth that the caller chooses, at most PX_MAX_DEPTH. pp.c
 * makes sure once, before the call, that the stack has room for that.
 *
 * Stage 0 cannot link this module, because it needs an evaluator to emit it. It has
 * pp_eval.c instead, which nothing else links. selfhost_wf_test compares the two.
 */

#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>

/* Same values as ScPpEvalKind in pp_eval.h; pp_eval_host.c checks that. */
enum PxKind : uint8_t {
    PX_INT = 0,
    PX_DECIMAL,
    PX_CHAR,
    PX_TRUE,
    PX_NAME,
    PX_DEFINED,
    PX_FLOAT,

    PX_LPAREN,
    PX_RPAREN,
    PX_QUESTION,
    PX_COLON,
    PX_BANG,
    PX_TILDE,

    PX_PIPEPIPE,
    PX_AMPAMP,
    PX_PIPE,
    PX_CARET,
    PX_AMP,
    PX_EQEQ,
    PX_BANG_EQ,
    PX_LT,
    PX_LT_EQ,
    PX_GT,
    PX_GT_EQ,
    PX_LSHIFT,
    PX_RSHIFT,
    PX_PLUS,
    PX_MINUS,
    PX_STAR,
    PX_SLASH,
    PX_PERCENT,

    PX_OTHER,
};

/* Same values as ScPpEvalStatus. */
enum PxStatus : uint8_t {
    PX_OK = 0,
    PX_TOO_DEEP,
    PX_NO_OPERAND,
    PX_BAD_OPERAND,
    PX_BIG_DECIMAL,
    PX_HAS_FLOAT,
    PX_HAS_DEFINED,
    PX_NO_RPAREN,
    PX_NO_COLON,
    PX_EXTRA_TOKEN,
    PX_SIGNED_OVERFLOW,
    PX_SHIFT_COUNT,
    PX_SHIFT_NEGATIVE,
    PX_DIV_ZERO,
    PX_REM_ZERO,
    PX_DIV_OVERFLOW,
    PX_REM_OVERFLOW,
};

struct PxToken {
    uint64_t value;
    enum PxKind kind;
    bool is_unsigned;
};

struct PxResult {
    uint64_t bits; /* 0 unless the status is PX_OK, like is_unsigned. */
    size_t fault;
    enum PxStatus status;
    bool is_unsigned;
};

/* Same as SC_PP_EVAL_MAX_DEPTH. */
static constexpr uint32_t PX_MAX_DEPTH = 256;

struct PxValue {
    uint64_t bits;
    bool is_unsigned;
};

struct PxExpr {
    const struct PxToken[_Slice] tokens;
    size_t pos;
    size_t fault;
    uint32_t depth;
    uint32_t max_depth;
    enum PxStatus status;
};

static struct PxValue parse(struct PxExpr *e, uint32_t precedence, bool evaluate);

static struct PxValue signed_value(uint64_t bits) {
    return (struct PxValue){ .bits = bits, .is_unsigned = false };
}

static struct PxValue truth(bool value) {
    return signed_value(value ? 1 : 0);
}

/* Only the first error counts. */
static struct PxValue fail(struct PxExpr *e, size_t at, enum PxStatus status) {
    if (e->status == PX_OK) {
        e->status = status;
        e->fault = at;
    }
    return signed_value(0);
}

/* At the next token, or at the last one if there is none. */
static struct PxValue fail_here(struct PxExpr *e, enum PxStatus status) {
    size_t at = e->pos;
    if (at >= e->tokens.len && e->tokens.len > 0) at = e->tokens.len - 1;
    return fail(e, at, status);
}

static bool take(struct PxExpr *e, enum PxKind kind) {
    if (e->pos >= e->tokens.len || e->tokens[e->pos].kind != kind) return false;
    e->pos = e->pos + 1;
    return true;
}

/* 0 for anything but a binary operator. */
static uint32_t precedence_of(enum PxKind op) {
    switch (op) {
        case PX_PIPEPIPE: return 1;
        case PX_AMPAMP: return 2;
        case PX_PIPE: return 3;
        case PX_CARET: return 4;
        case PX_AMP: return 5;
        case PX_EQEQ: case PX_BANG_EQ: return 6;
        case PX_LT: case PX_LT_EQ: case PX_GT: case PX_GT_EQ: return 7;
        case PX_LSHIFT: case PX_RSHIFT: return 8;
        case PX_PLUS: case PX_MINUS: return 9;
        case PX_STAR: case PX_SLASH: case PX_PERCENT: return 10;
        default: return 0;
    }
}

static constexpr uint32_t UNARY = 11;

/* The result has the type of the left operand. */
static struct PxValue shift(struct PxExpr *e, size_t at, struct PxValue l, struct PxValue r) {
    bool left = e->tokens[at].kind == PX_LSHIFT;
    if (r.bits >= 64) return fail(e, at, PX_SHIFT_COUNT);
    if (!left) {
        uint64_t bits = l.is_unsigned ? l.bits >> r.bits : (uint64_t)((int64_t)l.bits >> r.bits);
        return (struct PxValue){ .bits = bits, .is_unsigned = l.is_unsigned };
    }
    if (!l.is_unsigned) {
        if ((int64_t)l.bits < 0) return fail(e, at, PX_SHIFT_NEGATIVE);
        if (l.bits > (uint64_t)INT64_MAX >> r.bits) return fail(e, at, PX_SIGNED_OVERFLOW);
    }
    return (struct PxValue){ .bits = l.bits << r.bits, .is_unsigned = l.is_unsigned };
}

static struct PxValue divide(struct PxExpr *e, size_t at, struct PxValue l, struct PxValue r) {
    bool quotient = e->tokens[at].kind == PX_SLASH;
    if (r.bits == 0) return fail(e, at, quotient ? PX_DIV_ZERO : PX_REM_ZERO);
    if (l.is_unsigned || r.is_unsigned) {
        return (struct PxValue){ .bits = quotient ? l.bits / r.bits : l.bits % r.bits, .is_unsigned = true };
    }
    int64_t a = (int64_t)l.bits;
    int64_t b = (int64_t)r.bits;
    if (a == INT64_MIN && b == -1) return fail(e, at, quotient ? PX_DIV_OVERFLOW : PX_REM_OVERFLOW);
    return signed_value((uint64_t)(quotient ? a / b : a % b));
}

/* The operator is the token at `at`. A minus sign applies to 0 and its operand. Where
 * nothing is evaluated the arithmetic cannot fail, and only the sign of the result counts. */
static struct PxValue apply(struct PxExpr *e, size_t at, struct PxValue l, struct PxValue r, bool evaluate) {
    bool is_unsigned = l.is_unsigned || r.is_unsigned;
    int64_t a = (int64_t)l.bits;
    int64_t b = (int64_t)r.bits;
    int64_t checked = 0;
    bool overflow = false;
    uint64_t bits = 0;
    switch (e->tokens[at].kind) {
        case PX_PIPEPIPE: return truth(l.bits != 0 || r.bits != 0);
        case PX_AMPAMP: return truth(l.bits != 0 && r.bits != 0);
        case PX_EQEQ: return truth(l.bits == r.bits);
        case PX_BANG_EQ: return truth(l.bits != r.bits);
        case PX_LT: return truth(is_unsigned ? l.bits < r.bits : a < b);
        case PX_LT_EQ: return truth(is_unsigned ? l.bits <= r.bits : a <= b);
        case PX_GT: return truth(is_unsigned ? l.bits > r.bits : a > b);
        case PX_GT_EQ: return truth(is_unsigned ? l.bits >= r.bits : a >= b);
        case PX_PIPE: bits = l.bits | r.bits; break;
        case PX_CARET: bits = l.bits ^ r.bits; break;
        case PX_AMP: bits = l.bits & r.bits; break;
        case PX_LSHIFT: case PX_RSHIFT:
            if (evaluate) return shift(e, at, l, r);
            return (struct PxValue){ .bits = 0, .is_unsigned = l.is_unsigned };
        case PX_PLUS: overflow = ckd_add(&checked, a, b); bits = l.bits + r.bits; break;
        case PX_MINUS: overflow = ckd_sub(&checked, a, b); bits = l.bits - r.bits; break;
        case PX_STAR: overflow = ckd_mul(&checked, a, b); bits = l.bits * r.bits; break;
        case PX_SLASH: case PX_PERCENT:
            if (evaluate) return divide(e, at, l, r);
            break;
        default: return fail(e, at, PX_EXTRA_TOKEN); /* Not reached: the callers pass operators. */
    }
    if (overflow && evaluate && !is_unsigned) return fail(e, at, PX_SIGNED_OVERFLOW);
    return (struct PxValue){ .bits = bits, .is_unsigned = is_unsigned };
}

static struct PxValue operand(struct PxExpr *e, bool evaluate) {
    if (e->pos >= e->tokens.len) return fail_here(e, PX_NO_OPERAND);
    size_t at = e->pos;
    struct PxToken t = e->tokens[at];
    e->pos = at + 1;
    switch (t.kind) {
        case PX_INT: return (struct PxValue){ .bits = t.value, .is_unsigned = t.is_unsigned || t.value > INT64_MAX };
        case PX_DECIMAL: return t.value > INT64_MAX ? fail(e, at, PX_BIG_DECIMAL) : signed_value(t.value);
        case PX_CHAR: return signed_value(t.value);
        case PX_TRUE: return signed_value(1);
        case PX_NAME: return signed_value(0);
        case PX_DEFINED: return fail(e, at, PX_HAS_DEFINED);
        case PX_FLOAT: return fail(e, at, PX_HAS_FLOAT);
        case PX_LPAREN: {
            struct PxValue inner = parse(e, 0, evaluate);
            if (!take(e, PX_RPAREN)) return fail_here(e, PX_NO_RPAREN);
            return inner;
        }
        case PX_PLUS: return parse(e, UNARY, evaluate);
        case PX_MINUS: return apply(e, at, signed_value(0), parse(e, UNARY, evaluate), evaluate);
        case PX_TILDE: {
            struct PxValue v = parse(e, UNARY, evaluate);
            return (struct PxValue){ .bits = ~v.bits, .is_unsigned = v.is_unsigned };
        }
        case PX_BANG: return truth(parse(e, UNARY, evaluate).bits == 0);
        default: return fail(e, at, PX_BAD_OPERAND);
    }
}

/* An operand and the binary operators after it that bind at least this tightly. Only
 * precedence 0 takes a `?`. */
static struct PxValue parse(struct PxExpr *e, uint32_t precedence, bool evaluate) {
    if (e->depth >= e->max_depth) return fail_here(e, PX_TOO_DEEP);
    e->depth = e->depth + 1;
    struct PxValue left = operand(e, evaluate);
    while (e->status == PX_OK && e->pos < e->tokens.len) {
        size_t at = e->pos;
        enum PxKind op = e->tokens[at].kind;
        uint32_t next = precedence_of(op);
        if (next == 0 || next < precedence) break;
        e->pos = at + 1;
        bool decided = (op == PX_PIPEPIPE && left.bits != 0) || (op == PX_AMPAMP && left.bits == 0);
        struct PxValue right = parse(e, next + 1, evaluate && !decided);
        left = apply(e, at, left, right, evaluate);
    }
    if (e->status == PX_OK && precedence == 0 && take(e, PX_QUESTION)) {
        bool first = left.bits != 0;
        struct PxValue yes = parse(e, 0, evaluate && first);
        if (!take(e, PX_COLON)) return fail_here(e, PX_NO_COLON);
        struct PxValue no = parse(e, 0, evaluate && !first);
        left = (struct PxValue){ .bits = first ? yes.bits : no.bits, .is_unsigned = yes.is_unsigned || no.is_unsigned };
    }
    e->depth = e->depth - 1;
    return left;
}

struct PxResult sc_pp_eval_core_run(const struct PxToken[_Slice] tokens, uint32_t max_depth) {
    struct PxExpr e = {
        .tokens = tokens,
        .pos = 0,
        .fault = 0,
        .depth = 0,
        .max_depth = max_depth < PX_MAX_DEPTH ? max_depth : PX_MAX_DEPTH,
        .status = PX_OK,
    };
    struct PxValue value = parse(&e, 0, true);
    if (e.pos < tokens.len) (void)fail_here(&e, PX_EXTRA_TOKEN);
    if (e.status != PX_OK) return (struct PxResult){ .bits = 0, .fault = e.fault, .status = e.status, .is_unsigned = false };
    return (struct PxResult){ .bits = value.bits, .fault = 0, .status = PX_OK, .is_unsigned = value.is_unsigned };
}

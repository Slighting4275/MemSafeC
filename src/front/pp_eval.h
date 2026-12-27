#ifndef SC_FRONT_PP_EVAL_H
#define SC_FRONT_PP_EVAL_H

#include <stddef.h>
#include <stdint.h>

/* The integer expressions of #if, #elif and #embed limit(...). pp.c expands macros,
 * turns each token into an ScPpEvalToken and reports what is wrong. build/safec23 links
 * pp_eval_host.c over pp_eval.sc, and stage 0 links pp_eval.c. */

typedef enum ScPpEvalKind : uint8_t {
    /* Operands. */
    SC_PP_EVAL_INT,     /* Unsigned if it has a U suffix or needs the high bit. */
    SC_PP_EVAL_DECIMAL, /* Without a U suffix, so it must fit int64_t. */
    SC_PP_EVAL_CHAR,    /* Its value on the target. */
    SC_PP_EVAL_TRUE,
    SC_PP_EVAL_NAME,    /* Any other identifier or keyword, which is 0. */
    SC_PP_EVAL_DEFINED, /* From a macro, so an error. */
    SC_PP_EVAL_FLOAT,   /* An error. */

    SC_PP_EVAL_LPAREN,
    SC_PP_EVAL_RPAREN,
    SC_PP_EVAL_QUESTION,
    SC_PP_EVAL_COLON,
    SC_PP_EVAL_BANG,
    SC_PP_EVAL_TILDE,

    SC_PP_EVAL_PIPEPIPE,
    SC_PP_EVAL_AMPAMP,
    SC_PP_EVAL_PIPE,
    SC_PP_EVAL_CARET,
    SC_PP_EVAL_AMP,
    SC_PP_EVAL_EQEQ,
    SC_PP_EVAL_BANG_EQ,
    SC_PP_EVAL_LT,
    SC_PP_EVAL_LT_EQ,
    SC_PP_EVAL_GT,
    SC_PP_EVAL_GT_EQ,
    SC_PP_EVAL_LSHIFT,
    SC_PP_EVAL_RSHIFT,
    SC_PP_EVAL_PLUS,
    SC_PP_EVAL_MINUS,
    SC_PP_EVAL_STAR,
    SC_PP_EVAL_SLASH,
    SC_PP_EVAL_PERCENT,

    SC_PP_EVAL_OTHER, /* No part of an expression. */
} ScPpEvalKind;

typedef struct ScPpEvalToken {
    uint64_t value; /* Of an INT, DECIMAL or CHAR. */
    ScPpEvalKind kind;
    bool is_unsigned; /* The U suffix of an INT. */
} ScPpEvalToken;

typedef enum ScPpEvalStatus : uint8_t {
    SC_PP_EVAL_OK,
    SC_PP_EVAL_TOO_DEEP,
    SC_PP_EVAL_NO_OPERAND,  /* The expression ends where an operand must be. */
    SC_PP_EVAL_BAD_OPERAND, /* Another token is there. */
    SC_PP_EVAL_BIG_DECIMAL,
    SC_PP_EVAL_HAS_FLOAT,
    SC_PP_EVAL_HAS_DEFINED,
    SC_PP_EVAL_NO_RPAREN,
    SC_PP_EVAL_NO_COLON,
    SC_PP_EVAL_EXTRA_TOKEN,
    SC_PP_EVAL_SIGNED_OVERFLOW,
    SC_PP_EVAL_SHIFT_COUNT,
    SC_PP_EVAL_SHIFT_NEGATIVE,
    SC_PP_EVAL_DIV_ZERO,
    SC_PP_EVAL_REM_ZERO,
    SC_PP_EVAL_DIV_OVERFLOW,
    SC_PP_EVAL_REM_OVERFLOW,
} ScPpEvalStatus;

typedef struct ScPpValue {
    uint64_t bits;
    bool is_unsigned;
} ScPpValue;

typedef struct ScPpEvalResult {
    ScPpValue value; /* Zero unless the status is OK. */
    ScPpEvalStatus status;
    size_t fault; /* The token at fault: the last one if the expression ends too soon, and 0 if it is empty. */
} ScPpEvalResult;

/* An operand, and the right side of each operator, is one level below what contains it.
 * No call nests deeper than this, even if max_depth is larger. */
static constexpr uint32_t SC_PP_EVAL_MAX_DEPTH = 256;

[[nodiscard]] ScPpEvalResult sc_pp_eval(const ScPpEvalToken *tokens, size_t count, uint32_t max_depth);

#endif /* SC_FRONT_PP_EVAL_H */

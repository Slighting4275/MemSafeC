/*
 * The C API of pp_eval.h over the Safe C23 evaluator in pp_eval.sc. This file only
 * converts the tokens and the result.
 *
 * build/safec23 links this file. Stage 0 links pp_eval.c.
 */

#include "front/pp_eval.h"
#include "pp_eval_sc.h" /* Generated from pp_eval.sc by the bootstrap. */

#include <stdlib.h>

#define SAME(name) static_assert((int)PX_##name == (int)SC_PP_EVAL_##name)
SAME(INT); SAME(DECIMAL); SAME(CHAR); SAME(TRUE); SAME(NAME); SAME(DEFINED); SAME(FLOAT); SAME(LPAREN);
SAME(RPAREN); SAME(QUESTION); SAME(COLON); SAME(BANG); SAME(TILDE); SAME(PIPEPIPE); SAME(AMPAMP); SAME(PIPE);
SAME(CARET); SAME(AMP); SAME(EQEQ); SAME(BANG_EQ); SAME(LT); SAME(LT_EQ); SAME(GT); SAME(GT_EQ);
SAME(LSHIFT); SAME(RSHIFT); SAME(PLUS); SAME(MINUS); SAME(STAR); SAME(SLASH); SAME(PERCENT); SAME(OTHER);
SAME(OK); SAME(TOO_DEEP); SAME(NO_OPERAND); SAME(BAD_OPERAND); SAME(BIG_DECIMAL); SAME(HAS_FLOAT);
SAME(HAS_DEFINED); SAME(NO_RPAREN); SAME(NO_COLON); SAME(EXTRA_TOKEN); SAME(SIGNED_OVERFLOW);
SAME(SHIFT_COUNT); SAME(SHIFT_NEGATIVE); SAME(DIV_ZERO); SAME(REM_ZERO); SAME(DIV_OVERFLOW); SAME(REM_OVERFLOW);
#undef SAME
static_assert(sizeof(enum PxKind) == sizeof(ScPpEvalKind) && sizeof(enum PxStatus) == sizeof(ScPpEvalStatus));
static_assert(sizeof(struct PxToken) == sizeof(ScPpEvalToken));

ScPpEvalResult sc_pp_eval(const ScPpEvalToken *tokens, size_t count, uint32_t max_depth) {
    static constexpr size_t SMALL = 64;
    struct PxToken small[SMALL];
    struct PxToken *copy = small;
    if (count > SMALL) {
        copy = count > SIZE_MAX / sizeof *copy ? nullptr : malloc(count * sizeof *copy);
        if (copy == nullptr) abort();
    }
    for (size_t i = 0; i < count; ++i) {
        copy[i] = (struct PxToken){
            .value = tokens[i].value,
            .kind = (enum PxKind)tokens[i].kind,
            .is_unsigned = tokens[i].is_unsigned,
        };
    }
    const struct PxResult r = sc_pp_eval_core_run((sc_slice_c_struct_PxToken){ .ptr = copy, .len = count }, max_depth);
    if (copy != small) free(copy);
    return (ScPpEvalResult){
        .value = { .bits = r.bits, .is_unsigned = r.is_unsigned },
        .status = (ScPpEvalStatus)r.status,
        .fault = r.fault,
    };
}

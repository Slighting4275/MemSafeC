#include "sema/ast_query.h"

#include "sema/type.h"

ScSymId sc_call_target(const ScExpr *call) {
    const ScExpr *callee = call->call.callee;
    if (callee->kind != SC_EXPR_IDENT || callee->ty == nullptr || callee->ty->kind != SC_TY_FUNC) return SC_SYM_NONE;
    return callee->ident;
}

ScSymId sc_call_builtin(const ScExpr *call) {
    return call->call.is_builtin_call ? sc_call_target(call) : SC_SYM_NONE;
}

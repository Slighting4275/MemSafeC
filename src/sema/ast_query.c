#include "sema/ast_query.h"

#include "sema/type.h"

ScSymId sc_call_target(const ScExpr *call) {
    const ScExpr *callee = call->call.callee;
    if (callee->kind != SC_EXPR_IDENT || callee->ty == nullptr || callee->ty->kind != SC_TY_FUNC) return SC_SYM_NONE;
    return callee->ident;
}

ScBuiltinId sc_call_builtin(const ScExpr *call) {
    if (sc_call_target(call) == SC_SYM_NONE) return SC_BI_NONE;
    const ScBuiltin *row = call->call.callee->ty->func.builtin;
    return row != nullptr ? row->id : SC_BI_NONE;
}

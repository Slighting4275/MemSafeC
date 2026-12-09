#include "sema/checks.h"

#include "sema/type.h"

ScIndexCheck sc_index_check(const ScExpr *e) {
    if (e->index.cstr_bytes) return SC_INDEX_CSTR;
    if (e->index.bounds_elided) return SC_INDEX_NONE;
    if (e->index.crt_argc != nullptr) return SC_INDEX_ARGV;
    const ScType *base = e->index.base->ty;
    if (base != nullptr && base->kind == SC_TY_ARRAY) return SC_INDEX_ARRAY;
    if (base != nullptr && base->kind == SC_TY_SLICE) return SC_INDEX_SLICE;
    return SC_INDEX_NONE;
}

ScArithCheck sc_arith_check(ScTokKind op) {
    switch (op) {
        case SC_TOK_SLASH: case SC_TOK_PERCENT: case SC_TOK_SLASH_EQ: case SC_TOK_PERCENT_EQ:
            return SC_ARITH_DIVISOR;
        case SC_TOK_LSHIFT: case SC_TOK_RSHIFT: case SC_TOK_LSHIFT_EQ: case SC_TOK_RSHIFT_EQ:
            return SC_ARITH_SHIFT;
        default:
            return SC_ARITH_NONE;
    }
}

#include "sema/ctype.h"

bool sc_ctype_is_unsigned(const ScTargetInfo *target, const ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->kind == SC_TY_BITINT) return ty->bitint.is_unsigned;
    if (ty->kind != SC_TY_PRIM) return false;
    switch (ty->prim) {
        case SC_PRIM_BOOL:
        case SC_PRIM_U8:
        case SC_PRIM_U16:
        case SC_PRIM_U32:
        case SC_PRIM_ULONG:
        case SC_PRIM_ULLONG:
        case SC_PRIM_U64:
        case SC_PRIM_USIZE:
            return true;
        case SC_PRIM_CHAR:
            return target != nullptr && !target->char_is_signed;
        default:
            return false;
    }
}

ScCInt sc_ctype_promote(ScCInt t) {
    if (t.bits > 0 && t.bits < 32 && !t.bit_precise) return (ScCInt){ .bits = 32 };
    return t;
}

ScCInt sc_ctype_common(ScCInt a, ScCInt b) {
    if (a.bits == 0 || b.bits == 0) return (ScCInt){};
    a = sc_ctype_promote(a);
    b = sc_ctype_promote(b);
    if (a.bits == b.bits) {
        return (ScCInt){ .bits = a.bits, .is_unsigned = a.is_unsigned || b.is_unsigned,
                         .bit_precise = a.bit_precise && b.bit_precise };
    }
    return a.bits > b.bits ? a : b;
}

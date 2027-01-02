/*
 * Pure Safe C23 type-checker core (Stage 17d):
 *   - Multi-TU symbol mangling length checks and checked-slice formatting
 *   - Constant-expression integer folding (overflow-checked signed arithmetic,
 *     width reduction, narrowing checks, unary & binary folding) with zero
 *     <stdckdint.h> dependency and zero signed-overflow UB
 *   - Banned-libc lookup, <stdckdint.h> primitive eligibility, bitfield
 *     declaration validation, integer literal typing (LP64/LLP64), cast /
 *     operand / truth / equality checks, switch duplicate detection,
 *     nesting-depth and array-byte-fit checks, and dynamic table growth plans
 *
 * Emitted as a standalone library unit (`typeck_sc.{c,h}`) by Stage 0 and
 * wrapped by `src/sema/typeck_host.c` to preserve the exact `src/sema/typeck.h`
 * ABI and all live proof anchors. Zero `__unsafe`, zero heap allocation,
 * `<stddef.h>` and `<stdint.h>` only, and explicit unsigned numeric constants
 * for byte-identical emission across glibc, musl, and all five compiler targets.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr size_t TC_SIZE_MAX = (size_t)18446744073709551615ULL;
static constexpr uint64_t TC_U64_MAX = 18446744073709551615ULL;
static constexpr uint64_t TC_I64_MAX_U = 9223372036854775807ULL;
static constexpr uint64_t TC_I64_MIN_U = 9223372036854775808ULL;
static constexpr uint64_t TC_I32_MAX_U = 2147483647ULL;
static constexpr uint64_t TC_U32_MAX_U = 4294967295ULL;

/* Matches ScCKind in src/sema/ctype.h. */
enum TcCKind : uint8_t {
    TC_C_OTHER = 0U,
    TC_C_INT = 1U,
    TC_C_BOOL = 2U,
    TC_C_FLOAT = 3U,
};

/* Matches ScPrimKind in src/front/ast.h. */
enum TcPrimKind : uint8_t {
    TC_PRIM_VOID = 0U,
    TC_PRIM_BOOL = 1U,
    TC_PRIM_CHAR = 2U,
    TC_PRIM_I8 = 3U,
    TC_PRIM_U8 = 4U,
    TC_PRIM_I16 = 5U,
    TC_PRIM_U16 = 6U,
    TC_PRIM_I32 = 7U,
    TC_PRIM_U32 = 8U,
    TC_PRIM_LONG = 9U,
    TC_PRIM_ULONG = 10U,
    TC_PRIM_LLONG = 11U,
    TC_PRIM_ULLONG = 12U,
    TC_PRIM_I64 = 13U,
    TC_PRIM_U64 = 14U,
    TC_PRIM_ISIZE = 15U,
    TC_PRIM_USIZE = 16U,
    TC_PRIM_F32 = 17U,
    TC_PRIM_F64 = 18U,
};

/* Matches ScTypeKind in src/sema/type.h. */
enum TcTypeKind : uint8_t {
    TC_TY_ERROR = 0U,
    TC_TY_PRIM = 1U,
    TC_TY_STRUCT = 2U,
    TC_TY_ENUM = 3U,
    TC_TY_PTR = 4U,
    TC_TY_ARRAY = 5U,
    TC_TY_SLICE = 6U,
    TC_TY_BITINT = 7U,
    TC_TY_NULLPTR = 8U,
    TC_TY_FUNC = 9U,
};

/* Matches ScFoldMode in src/sema/typeck_host.c. */
enum TcFoldMode : uint8_t {
    TC_FOLD_VALUE = 0U,
    TC_FOLD_INTEGER_CONSTANT = 1U,
    TC_FOLD_UNEVALUATED_CONST = 2U,
    TC_FOLD_STATIC = 3U,
};

enum TcUnaryOp : uint8_t {
    TC_UOP_PLUS = 0U,
    TC_UOP_MINUS = 1U,
    TC_UOP_TILDE = 2U,
    TC_UOP_BANG = 3U,
    TC_UOP_OTHER = 4U,
};

enum TcBinOp : uint8_t {
    TC_BOP_PLUS = 0U,
    TC_BOP_MINUS = 1U,
    TC_BOP_STAR = 2U,
    TC_BOP_SLASH = 3U,
    TC_BOP_PERCENT = 4U,
    TC_BOP_AMP = 5U,
    TC_BOP_PIPE = 6U,
    TC_BOP_CARET = 7U,
    TC_BOP_LSHIFT = 8U,
    TC_BOP_RSHIFT = 9U,
    TC_BOP_EQEQ = 10U,
    TC_BOP_BANG_EQ = 11U,
    TC_BOP_LT = 12U,
    TC_BOP_LT_EQ = 13U,
    TC_BOP_GT = 14U,
    TC_BOP_GT_EQ = 15U,
    TC_BOP_TILDE = 16U,
    TC_BOP_OTHER = 17U,
};

enum TcBitfieldErr : uint8_t {
    TC_BF_OK = 0U,
    TC_BF_UNION = 1U,
    TC_BF_PACKED = 2U,
    TC_BF_BAD_TYPE = 3U,
    TC_BF_NON_CONST = 4U,
    TC_BF_BAD_WIDTH = 5U,
    TC_BF_NAMED_ZERO = 6U,
    TC_BF_OWNED = 7U,
};

enum TcCastErr : uint8_t {
    TC_CAST_OK = 0U,
    TC_CAST_RAW_PTR = 1U,
    TC_CAST_NON_ARITH = 2U,
};

enum TcOpErr : uint8_t {
    TC_OP_OK = 0U,
    TC_OP_SILENT_ERROR = 1U,
    TC_OP_PTR_ARITH = 2U,
    TC_OP_NON_ARITH = 3U,
    TC_OP_FLOAT_INT_ONLY = 4U,
};

enum TcTruthErr : uint8_t {
    TC_TRUTH_OK = 0U,
    TC_TRUTH_ALWAYS_TRUE = 1U,
    TC_TRUTH_INVALID = 2U,
};

enum TcEqErr : uint8_t {
    TC_EQ_OK = 0U,
    TC_EQ_INCOMPAT_PTR = 1U,
    TC_EQ_PTR_NUMBER = 2U,
    TC_EQ_NON_SCALAR = 3U,
};

struct TcLenPlan {
    bool ok;
    size_t len;
};

struct TcScalar {
    enum TcCKind kind;
    uint32_t bits;
    bool is_u;
    bool bit_precise;
};

struct TcIntVal {
    uint64_t v;
    struct TcScalar t;
};

struct TcFoldOut {
    bool ok;
    struct TcIntVal val;
};

struct TcGrowPlan {
    bool ok;
    size_t new_cap;
    size_t bytes;
};

struct TcSwitchCase {
    bool is_default;
    bool valid_value;
    int64_t value;
};

struct TcBitfieldIn {
    bool is_union_variant;
    bool is_tagged_union;
    bool is_union;
    bool is_packed;
    uint32_t type_bits;
    bool width_is_const_int;
    int64_t width;
    bool has_name;
    bool is_owned;
};

struct TcEqIn {
    enum TcTypeKind a_kind;
    enum TcTypeKind b_kind;
    bool a_arith;
    bool b_arith;
    bool a_has_pointee;
    bool b_has_pointee;
    bool pointees_equal;
    bool a_pointee_void;
    bool b_pointee_void;
    bool a_pointee_func;
    bool b_pointee_func;
};

/* ---- Internal pure helpers ---------------------------------------------- */

static bool tc_s64_lt(uint64_t a, uint64_t b) {
    return (a ^ TC_I64_MIN_U) < (b ^ TC_I64_MIN_U);
}

static bool tc_scalar_is_int(struct TcScalar t) {
    return t.kind == TC_C_INT || t.kind == TC_C_BOOL;
}

static uint8_t tc_hex_nibble(uint8_t v) {
    return (uint8_t)(v < 10U ? 48U + v : 87U + v);
}

static bool tc_bytes_eq(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) {
        return false;
    }
    for (size_t i = 0U; i < a.len; ++i) {
        if (a[i] != b[i]) {
            return false;
        }
    }
    return true;
}

/* ---- 1. Multi-TU symbol mangling ---------------------------------------- */

struct TcLenPlan tc_mangle_mod_len(size_t mod_len, size_t raw_len) {
    if (mod_len > TC_SIZE_MAX - raw_len) {
        return (struct TcLenPlan){ .ok = false, .len = 0U };
    }
    size_t sum = mod_len + raw_len;
    if (sum > (TC_SIZE_MAX - 13U) / 2U) {
        return (struct TcLenPlan){ .ok = false, .len = 0U };
    }
    return (struct TcLenPlan){ .ok = true, .len = sum * 2U + 12U };
}

size_t tc_format_mangle_mod(const uint8_t[_Slice] mod, const uint8_t[_Slice] raw,
                            uint8_t[_Slice] out) {
    /* "msc11_tu_" */
    out[0U] = (uint8_t)109U;
    out[1U] = (uint8_t)115U;
    out[2U] = (uint8_t)99U;
    out[3U] = (uint8_t)49U;
    out[4U] = (uint8_t)49U;
    out[5U] = (uint8_t)95U;
    out[6U] = (uint8_t)116U;
    out[7U] = (uint8_t)117U;
    out[8U] = (uint8_t)95U;
    size_t pos = 9U;
    for (size_t i = 0U; i < mod.len; ++i) {
        uint8_t b = mod[i];
        out[pos] = tc_hex_nibble((uint8_t)(b >> 4U));
        out[pos + 1U] = tc_hex_nibble((uint8_t)(b & 15U));
        pos += 2U;
    }
    /* "_n_" */
    out[pos] = (uint8_t)95U;
    out[pos + 1U] = (uint8_t)110U;
    out[pos + 2U] = (uint8_t)95U;
    pos += 3U;
    for (size_t i = 0U; i < raw.len; ++i) {
        uint8_t b = raw[i];
        out[pos] = tc_hex_nibble((uint8_t)(b >> 4U));
        out[pos + 1U] = tc_hex_nibble((uint8_t)(b & 15U));
        pos += 2U;
    }
    return pos;
}

struct TcLenPlan tc_mangle_tu_len(uint32_t tu_id, size_t raw_len) {
    size_t digits = 1U;
    uint32_t t = tu_id;
    while (t >= 10U) {
        t /= 10U;
        ++digits;
    }
    size_t prefix_len = 8U + digits; /* "__sc_tu" (7) + digits + "_" (1) */
    if (raw_len > TC_SIZE_MAX - prefix_len - 1U) {
        return (struct TcLenPlan){ .ok = false, .len = 0U };
    }
    return (struct TcLenPlan){ .ok = true, .len = prefix_len + raw_len };
}

size_t tc_format_mangle_tu(uint32_t tu_id, const uint8_t[_Slice] raw, uint8_t[_Slice] out) {
    /* "__sc_tu" */
    out[0U] = (uint8_t)95U;
    out[1U] = (uint8_t)95U;
    out[2U] = (uint8_t)115U;
    out[3U] = (uint8_t)99U;
    out[4U] = (uint8_t)95U;
    out[5U] = (uint8_t)116U;
    out[6U] = (uint8_t)117U;
    size_t pos = 7U;
    uint8_t rev[10] = {};
    size_t dcount = 0U;
    uint32_t t = tu_id;
    do {
        rev[dcount] = (uint8_t)(48U + (t % 10U));
        ++dcount;
        t /= 10U;
    } while (t != 0U);
    while (dcount > 0U) {
        --dcount;
        out[pos] = rev[dcount];
        ++pos;
    }
    /* "_" */
    out[pos] = (uint8_t)95U;
    ++pos;
    for (size_t i = 0U; i < raw.len; ++i) {
        out[pos] = raw[i];
        ++pos;
    }
    return pos;
}

/* ---- 2. Constant-expression integer folding ----------------------------- */

bool tc_fold_strict(enum TcFoldMode mode) {
    return mode == TC_FOLD_INTEGER_CONSTANT || mode == TC_FOLD_UNEVALUATED_CONST;
}

uint64_t tc_fold_reduce(uint64_t v, struct TcScalar t) {
    if (t.kind == TC_C_BOOL) {
        return v != 0ULL ? 1ULL : 0ULL;
    }
    if (t.bits == 0U || t.bits >= 64U) {
        return v;
    }
    uint64_t mask = (1ULL << t.bits) - 1ULL;
    uint64_t r = v & mask;
    if (!t.is_u && ((r >> (t.bits - 1U)) != 0ULL)) {
        r |= ~mask;
    }
    return r;
}

bool tc_fold_is_min(uint64_t v, struct TcScalar t) {
    if (t.is_u || t.bits == 0U || t.bits > 64U) {
        return false;
    }
    return v == (TC_U64_MAX << (t.bits - 1U));
}

bool tc_fold_narrows_int(struct TcIntVal from, struct TcIntVal to) {
    if (to.t.kind == TC_C_BOOL) {
        return false;
    }
    if (from.t.bits == 0U || to.t.bits == 0U) {
        return false;
    }
    if (to.t.bits >= from.t.bits || tc_fold_reduce(to.v, from.t) == from.v) {
        return false;
    }
    uint64_t lowest = TC_U64_MAX << (to.t.bits - 1U);
    return from.t.is_u || !to.t.is_u || ((from.v >> 63U) == 0ULL) || tc_s64_lt(from.v, lowest);
}

struct TcFoldOut tc_fold_unary_int(enum TcUnaryOp op, struct TcIntVal x,
                                   struct TcScalar promoted, enum TcFoldMode mode) {
    struct TcScalar int32_ty = {
        .kind = TC_C_INT,
        .bits = 32U,
        .is_u = false,
        .bit_precise = false,
    };
    if (op == TC_UOP_BANG) {
        return (struct TcFoldOut){
            .ok = true,
            .val = { .v = x.v == 0ULL ? 1ULL : 0ULL, .t = int32_ty },
        };
    }
    if (!tc_scalar_is_int(promoted) || promoted.bits == 0U || promoted.bits > 64U) {
        return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = promoted } };
    }
    uint64_t xv = tc_fold_reduce(x.v, promoted);
    if (op == TC_UOP_PLUS) {
        return (struct TcFoldOut){ .ok = true, .val = { .v = xv, .t = promoted } };
    }
    if (op == TC_UOP_MINUS) {
        if ((mode == TC_FOLD_INTEGER_CONSTANT || mode == TC_FOLD_STATIC) &&
            tc_fold_is_min(xv, promoted)) {
            return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = promoted } };
        }
        return (struct TcFoldOut){
            .ok = true,
            .val = { .v = tc_fold_reduce(0ULL - xv, promoted), .t = promoted },
        };
    }
    if (op == TC_UOP_TILDE) {
        return (struct TcFoldOut){
            .ok = true,
            .val = { .v = tc_fold_reduce(~xv, promoted), .t = promoted },
        };
    }
    return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = promoted } };
}

struct TcFoldOut tc_fold_binary_int(enum TcBinOp op, struct TcIntVal a, struct TcIntVal b,
                                    struct TcScalar target_ty, enum TcFoldMode mode) {
    struct TcScalar int32_ty = {
        .kind = TC_C_INT,
        .bits = 32U,
        .is_u = false,
        .bit_precise = false,
    };
    if (!tc_scalar_is_int(target_ty) || target_ty.bits == 0U || target_ty.bits > 64U) {
        return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = target_ty } };
    }

    if (op == TC_BOP_LSHIFT || op == TC_BOP_RSHIFT) {
        if (mode == TC_FOLD_UNEVALUATED_CONST) {
            return (struct TcFoldOut){ .ok = true, .val = { .v = 0ULL, .t = target_ty } };
        }
        uint64_t av = tc_fold_reduce(a.v, target_ty);
        bool b_neg = !b.t.is_u && ((b.v >> 63U) != 0ULL);
        if (b_neg || b.v >= (uint64_t)target_ty.bits) {
            return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = target_ty } };
        }
        uint64_t r = 0ULL;
        if (op == TC_BOP_LSHIFT) {
            uint64_t signed_max = (1ULL << (target_ty.bits - 1U)) - 1ULL;
            if (mode == TC_FOLD_INTEGER_CONSTANT && !target_ty.is_u &&
                av > (signed_max >> b.v)) {
                return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = target_ty } };
            }
            r = av << b.v;
        } else if (target_ty.is_u || ((av >> 63U) == 0ULL)) {
            r = av >> b.v;
        } else {
            r = ~(~av >> b.v);
        }
        return (struct TcFoldOut){
            .ok = true,
            .val = { .v = tc_fold_reduce(r, target_ty), .t = target_ty },
        };
    }

    uint64_t av = tc_fold_reduce(a.v, target_ty);
    uint64_t bv = tc_fold_reduce(b.v, target_ty);

    if ((mode == TC_FOLD_INTEGER_CONSTANT || mode == TC_FOLD_STATIC) && !target_ty.is_u &&
        (op == TC_BOP_PLUS || op == TC_BOP_MINUS || op == TC_BOP_STAR)) {
        bool a_neg = (av >> 63U) != 0ULL;
        bool b_neg = (bv >> 63U) != 0ULL;
        bool overflow = false;
        uint64_t value = 0ULL;
        if (op == TC_BOP_PLUS) {
            value = av + bv;
            bool v_neg = (value >> 63U) != 0ULL;
            overflow = (a_neg == b_neg) && (v_neg != a_neg);
        } else if (op == TC_BOP_MINUS) {
            value = av - bv;
            bool v_neg = (value >> 63U) != 0ULL;
            overflow = (a_neg != b_neg) && (v_neg != a_neg);
        } else {
            uint64_t am = a_neg ? (0ULL - av) : av;
            uint64_t bm = b_neg ? (0ULL - bv) : bv;
            if (am == 0ULL || bm == 0ULL) {
                value = 0ULL;
                overflow = false;
            } else {
                bool res_neg = a_neg != b_neg;
                uint64_t max_mag = res_neg ? TC_I64_MIN_U : TC_I64_MAX_U;
                if (am > max_mag / bm) {
                    overflow = true;
                } else {
                    uint64_t mag = am * bm;
                    value = res_neg ? (0ULL - mag) : mag;
                }
            }
        }
        if (overflow || tc_fold_reduce(value, target_ty) != value) {
            return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = target_ty } };
        }
        return (struct TcFoldOut){ .ok = true, .val = { .v = value, .t = target_ty } };
    }

    uint64_t r = 0ULL;
    switch (op) {
        case TC_BOP_PLUS:
            r = av + bv;
            break;
        case TC_BOP_MINUS:
            r = av - bv;
            break;
        case TC_BOP_STAR:
            r = av * bv;
            break;
        case TC_BOP_AMP:
            r = av & bv;
            break;
        case TC_BOP_PIPE:
            r = av | bv;
            break;
        case TC_BOP_CARET:
            r = av ^ bv;
            break;
        case TC_BOP_SLASH:
        case TC_BOP_PERCENT:
            if (mode == TC_FOLD_UNEVALUATED_CONST) {
                r = 0ULL;
                break;
            }
            if (bv == 0ULL) {
                return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = target_ty } };
            }
            if (target_ty.is_u) {
                r = op == TC_BOP_SLASH ? av / bv : av % bv;
            } else {
                if (bv == TC_U64_MAX && tc_fold_is_min(av, target_ty)) {
                    return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = target_ty } };
                }
                bool a_neg = (av >> 63U) != 0ULL;
                bool b_neg = (bv >> 63U) != 0ULL;
                uint64_t am = a_neg ? (0ULL - av) : av;
                uint64_t bm = b_neg ? (0ULL - bv) : bv;
                if (op == TC_BOP_SLASH) {
                    uint64_t q = am / bm;
                    r = (a_neg != b_neg) ? (0ULL - q) : q;
                } else {
                    uint64_t rem = am % bm;
                    r = a_neg ? (0ULL - rem) : rem;
                }
            }
            break;
        case TC_BOP_EQEQ:
        case TC_BOP_BANG_EQ:
        case TC_BOP_LT:
        case TC_BOP_LT_EQ:
        case TC_BOP_GT:
        case TC_BOP_GT_EQ: {
            bool lt = target_ty.is_u ? (av < bv) : tc_s64_lt(av, bv);
            bool gt = target_ty.is_u ? (av > bv) : tc_s64_lt(bv, av);
            bool eq = av == bv;
            bool truth = false;
            if (op == TC_BOP_EQEQ) {
                truth = eq;
            } else if (op == TC_BOP_BANG_EQ) {
                truth = !eq;
            } else if (op == TC_BOP_LT) {
                truth = lt;
            } else if (op == TC_BOP_LT_EQ) {
                truth = lt || eq;
            } else if (op == TC_BOP_GT) {
                truth = gt;
            } else {
                truth = gt || eq;
            }
            return (struct TcFoldOut){
                .ok = true,
                .val = { .v = truth ? 1ULL : 0ULL, .t = int32_ty },
            };
        }
        default:
            return (struct TcFoldOut){ .ok = false, .val = { .v = 0ULL, .t = target_ty } };
    }
    return (struct TcFoldOut){
        .ok = true,
        .val = { .v = tc_fold_reduce(r, target_ty), .t = target_ty },
    };
}

/* ---- 3. Pure lookup/validation predicates & tables ---------------------- */

bool tc_is_banned_unsafe_libc(const uint8_t[_Slice] name) {
    switch (name.len) {
        case 4U:
            return tc_bytes_eq(name, "gets") || tc_bytes_eq(name, "rand");
        case 6U:
            return tc_bytes_eq(name, "strcpy") || tc_bytes_eq(name, "strcat") ||
                   tc_bytes_eq(name, "strtok") || tc_bytes_eq(name, "tmpnam") ||
                   tc_bytes_eq(name, "setjmp") || tc_bytes_eq(name, "alloca");
        case 7U:
            return tc_bytes_eq(name, "sprintf") || tc_bytes_eq(name, "longjmp");
        case 8U:
            return tc_bytes_eq(name, "vsprintf") || tc_bytes_eq(name, "strerror");
        case 9U:
            return tc_bytes_eq(name, "localtime");
        default:
            return false;
    }
}

bool tc_is_stdckdint_prim(enum TcPrimKind pk) {
    switch (pk) {
        case TC_PRIM_I8:
        case TC_PRIM_U8:
        case TC_PRIM_I16:
        case TC_PRIM_U16:
        case TC_PRIM_I32:
        case TC_PRIM_U32:
        case TC_PRIM_LONG:
        case TC_PRIM_ULONG:
        case TC_PRIM_LLONG:
        case TC_PRIM_ULLONG:
        case TC_PRIM_I64:
        case TC_PRIM_U64:
        case TC_PRIM_ISIZE:
        case TC_PRIM_USIZE:
            return true;
        default:
            return false;
    }
}

uint32_t tc_bitfield_type_bits(enum TcTypeKind kind, enum TcPrimKind prim,
                               uint32_t bitint_bits, uint32_t prim_bytes) {
    if (kind == TC_TY_BITINT) {
        return bitint_bits;
    }
    if (kind != TC_TY_PRIM) {
        return 0U;
    }
    switch (prim) {
        case TC_PRIM_BOOL:
            return 1U;
        case TC_PRIM_CHAR:
        case TC_PRIM_I8:
        case TC_PRIM_U8:
        case TC_PRIM_I16:
        case TC_PRIM_U16:
        case TC_PRIM_I32:
        case TC_PRIM_U32:
        case TC_PRIM_I64:
        case TC_PRIM_U64:
        case TC_PRIM_LONG:
        case TC_PRIM_ULONG:
        case TC_PRIM_LLONG:
        case TC_PRIM_ULLONG:
        case TC_PRIM_ISIZE:
        case TC_PRIM_USIZE:
            return prim_bytes * 8U;
        default:
            return 0U;
    }
}

enum TcBitfieldErr tc_check_bitfield_decl(struct TcBitfieldIn in) {
    if (in.is_union_variant || in.is_tagged_union || in.is_union) {
        return TC_BF_UNION;
    }
    if (in.is_packed) {
        return TC_BF_PACKED;
    }
    if (in.type_bits == 0U || in.type_bits > 64U) {
        return TC_BF_BAD_TYPE;
    }
    if (!in.width_is_const_int) {
        return TC_BF_NON_CONST;
    }
    if (in.width < 0 || (uint64_t)in.width > (uint64_t)in.type_bits) {
        return TC_BF_BAD_WIDTH;
    }
    if (in.width == 0 && in.has_name) {
        return TC_BF_NAMED_ZERO;
    }
    if (in.is_owned) {
        return TC_BF_OWNED;
    }
    return TC_BF_OK;
}

enum TcPrimKind tc_int_literal_prim(uint64_t val, bool is_unsigned, uint8_t long_count,
                                    bool is_decimal, bool long_is_wide) {
    bool signed_candidate = !is_unsigned;
    bool unsigned_candidate = is_unsigned || !is_decimal;
    if (long_count == 0U) {
        if (signed_candidate && val <= TC_I32_MAX_U) {
            return TC_PRIM_I32;
        }
        if (unsigned_candidate && val <= TC_U32_MAX_U) {
            return TC_PRIM_U32;
        }
    }
    if (long_count <= 1U) {
        uint64_t long_smax = long_is_wide ? TC_I64_MAX_U : TC_I32_MAX_U;
        uint64_t long_umax = long_is_wide ? TC_U64_MAX : TC_U32_MAX_U;
        if (signed_candidate && val <= long_smax) {
            return TC_PRIM_LONG;
        }
        if (unsigned_candidate && val <= long_umax) {
            return TC_PRIM_ULONG;
        }
    }
    return (signed_candidate && val <= TC_I64_MAX_U) ? TC_PRIM_LLONG : TC_PRIM_ULLONG;
}

enum TcCastErr tc_check_cast_rule(enum TcTypeKind dst_kind, bool dst_is_void, bool dst_is_arith,
                                  enum TcTypeKind src_kind, bool src_is_arith) {
    if (dst_kind == TC_TY_ERROR || src_kind == TC_TY_ERROR || dst_is_void) {
        return TC_CAST_OK;
    }
    if (dst_is_arith && src_is_arith) {
        return TC_CAST_OK;
    }
    bool decays = src_kind == TC_TY_NULLPTR || src_kind == TC_TY_ARRAY || src_kind == TC_TY_FUNC;
    if (dst_kind == TC_TY_PTR || src_kind == TC_TY_PTR || (decays && dst_is_arith)) {
        return TC_CAST_RAW_PTR;
    }
    return TC_CAST_NON_ARITH;
}

enum TcOpErr tc_check_operand_rule(enum TcBinOp op, enum TcTypeKind ty_kind, enum TcCKind ckind) {
    if (ty_kind == TC_TY_ERROR) {
        return TC_OP_SILENT_ERROR;
    }
    if (ty_kind == TC_TY_PTR || ty_kind == TC_TY_ARRAY || ty_kind == TC_TY_FUNC ||
        ty_kind == TC_TY_NULLPTR) {
        return TC_OP_PTR_ARITH;
    }
    if (ckind == TC_C_OTHER) {
        return TC_OP_NON_ARITH;
    }
    bool integers = op == TC_BOP_PERCENT || op == TC_BOP_AMP || op == TC_BOP_PIPE ||
                    op == TC_BOP_CARET || op == TC_BOP_TILDE || op == TC_BOP_LSHIFT ||
                    op == TC_BOP_RSHIFT;
    if (!integers || ckind != TC_C_FLOAT) {
        return TC_OP_OK;
    }
    return TC_OP_FLOAT_INT_ONLY;
}

enum TcTruthErr tc_check_truth_rule(enum TcTypeKind ty_kind, bool is_arith) {
    if (ty_kind == TC_TY_ERROR || ty_kind == TC_TY_PTR || ty_kind == TC_TY_NULLPTR || is_arith) {
        return TC_TRUTH_OK;
    }
    if (ty_kind == TC_TY_ARRAY || ty_kind == TC_TY_FUNC) {
        return TC_TRUTH_ALWAYS_TRUE;
    }
    return TC_TRUTH_INVALID;
}

enum TcEqErr tc_check_equality_rule(struct TcEqIn in) {
    if (in.a_kind == TC_TY_ERROR || in.b_kind == TC_TY_ERROR) {
        return TC_EQ_OK;
    }
    if (in.a_arith && in.b_arith) {
        return TC_EQ_OK;
    }
    bool a_pointer = in.a_has_pointee || in.a_kind == TC_TY_NULLPTR;
    bool b_pointer = in.b_has_pointee || in.b_kind == TC_TY_NULLPTR;
    if (a_pointer && b_pointer) {
        if (!in.a_has_pointee || !in.b_has_pointee || in.pointees_equal) {
            return TC_EQ_OK;
        }
        if ((in.a_pointee_void && !in.b_pointee_func) ||
            (in.b_pointee_void && !in.a_pointee_func)) {
            return TC_EQ_OK;
        }
        return TC_EQ_INCOMPAT_PTR;
    }
    if ((a_pointer && in.b_arith) || (b_pointer && in.a_arith)) {
        return TC_EQ_PTR_NUMBER;
    }
    return TC_EQ_NON_SCALAR;
}

bool tc_check_switch_dup(const struct TcSwitchCase[_Slice] prior, struct TcSwitchCase cur) {
    if (!cur.is_default && !cur.valid_value) {
        return false;
    }
    for (size_t i = 0U; i < prior.len; ++i) {
        if (prior[i].is_default == cur.is_default &&
            (cur.is_default || (prior[i].valid_value && prior[i].value == cur.value))) {
            return true;
        }
    }
    return false;
}

bool tc_check_nesting_depth(uint32_t depth, uint32_t limit) {
    return depth <= limit;
}

bool tc_array_bytes_fit(uint64_t len, uint64_t elem_bytes) {
    return elem_bytes > 0ULL && len <= TC_I32_MAX_U / elem_bytes;
}

struct TcGrowPlan tc_plan_grow(size_t count, size_t cap, size_t init_cap, size_t elem_size) {
    if (count < cap) {
        return (struct TcGrowPlan){ .ok = true, .new_cap = cap, .bytes = 0U };
    }
    if (elem_size == 0U || init_cap == 0U || count == TC_SIZE_MAX) {
        return (struct TcGrowPlan){ .ok = false, .new_cap = 0U, .bytes = 0U };
    }
    size_t nc = cap == 0U ? init_cap : cap;
    while (nc <= count) {
        if (nc > TC_SIZE_MAX / 2U) {
            return (struct TcGrowPlan){ .ok = false, .new_cap = 0U, .bytes = 0U };
        }
        nc *= 2U;
    }
    if (nc > TC_SIZE_MAX / elem_size) {
        return (struct TcGrowPlan){ .ok = false, .new_cap = 0U, .bytes = 0U };
    }
    return (struct TcGrowPlan){ .ok = true, .new_cap = nc, .bytes = nc * elem_size };
}

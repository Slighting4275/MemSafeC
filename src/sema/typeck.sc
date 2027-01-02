/*
 * Pure Safe C23 type-checker core (Stage 17d + Stage 17e):
 *   - Multi-TU symbol mangling length checks and checked-slice formatting
 *   - Constant-expression integer folding (overflow-checked signed arithmetic,
 *     width reduction, narrowing checks, unary & binary folding) with zero
 *     <stdckdint.h> dependency and zero signed-overflow UB
 *   - Banned-libc lookup, <stdckdint.h> primitive eligibility, bitfield
 *     declaration validation, integer literal typing (LP64/LLP64), cast /
 *     operand / truth / equality checks, switch duplicate detection,
 *     nesting-depth and array-byte-fit checks, and dynamic table growth plans
 *   - Tier 1 (Stage 17e): assignability, pointer/ternary arm joins, atomic
 *     scalar checks, lvalue/write-target/array-storage/packed-field/mutex
 *     classifiers, and initializer field-index/omission/tagged-union checks
 *   - Tier 2 (Stage 17e): scoped symbol/typedef/struct/enum/earlier-global
 *     lookups, multi-TU structural tag compatibility & merge planner,
 *     spawn/cell/ckd/call-arg/sc_bytes contract classifiers, and _Generic
 *     association selection planner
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

/* ========================================================================= */
/* Stage 17e — Tier 1 + Tier 2 Pure Semantic Decision Cores                  */
/* ========================================================================= */

/* ---- Stage 17e types & enums -------------------------------------------- */

struct TcQuals {
    bool is_const;
    bool is_volatile;
    bool is_restrict;
};

enum TcJoinArmAction : uint8_t {
    TC_JOIN_ERR_TYPES = 0U,
    TC_JOIN_ERR_PTRS = 1U,
    TC_JOIN_ERR_ARRAY = 2U,
    TC_JOIN_PTRS = 3U,
    TC_JOIN_ARRAY = 4U,
    TC_JOIN_USE_A = 5U,
    TC_JOIN_COMMON_FLOAT = 6U,
};

enum TcLvalueKind : uint8_t {
    TC_LVK_OTHER = 0U,
    TC_LVK_IDENT = 1U,
    TC_LVK_MEMBER = 2U,
    TC_LVK_INDEX = 3U,
    TC_LVK_INIT_LIST = 4U,
    TC_LVK_DEREF = 5U,
    TC_LVK_TERNARY = 6U,
};

enum TcLvalueStep : uint8_t {
    TC_LV_FALSE = 0U,
    TC_LV_TRUE = 1U,
    TC_LV_FOLLOW_MEMBER = 2U,
    TC_LV_CHECK_STORED_INDEX = 3U,
    TC_LV_SPLIT_TERNARY = 4U,
};

enum TcWriteErr : uint8_t {
    TC_WRITE_OK = 0U,
    TC_WRITE_CONST_OBJECT = 1U,
    TC_WRITE_NOT_LVALUE = 2U,
    TC_WRITE_CONST_MEMBER = 3U,
    TC_WRITE_CONST_SLICE_ELEM = 4U,
    TC_WRITE_SLICE_META = 5U,
    TC_WRITE_TAGGED_LOCK = 6U,
    TC_WRITE_COUNT_LOCK = 7U,
    TC_WRITE_TAGGED_AND_COUNT_LOCK = 8U,
};

enum TcInitOmitKind : uint8_t {
    TC_OMIT_NONE = 0U,
    TC_OMIT_ARRAY_TAIL = 1U,
    TC_OMIT_STRUCT_FIELDS = 2U,
    TC_OMIT_EMPTY_SCALAR = 3U,
};

enum TcTaggedInitErr : uint8_t {
    TC_TINIT_OK = 0U,
    TC_TINIT_MULTI_VARIANT = 1U,
    TC_TINIT_NON_CONST_TAG = 2U,
    TC_TINIT_VARIANT_MISMATCH = 3U,
    TC_TINIT_ZERO_INVALID_VARIANT = 4U,
};

enum TcTagDeclKind : uint8_t {
    TC_TDECL_OTHER = 0U,
    TC_TDECL_STRUCT = 1U,
    TC_TDECL_ENUM = 2U,
};

enum TcTagMergeFlag : uint8_t {
    TC_TMF_KEEP = 0U,
    TC_TMF_DROP_REPEATED = 1U,
    TC_TMF_SET_HAS_FORWARD = 2U,
    TC_TMF_DROP_AND_FORWARD = 3U,
};

enum TcTagMergeErr : uint8_t {
    TC_TME_OK = 0U,
    TC_TME_FORWARD_CONFLICT = 1U,
    TC_TME_CONFLICT_OR_REPEATED = 2U,
};

enum TcSpawnErr : uint8_t {
    TC_SPAWN_OK = 0U,
    TC_SPAWN_SILENT_ERROR = 1U,
    TC_SPAWN_ARITY_SCOPED = 2U,
    TC_SPAWN_ARITY_UNSCOPED = 3U,
    TC_SPAWN_BAD_SCOPE = 4U,
    TC_SPAWN_NOT_FUNC = 5U,
    TC_SPAWN_FOREIGN = 6U,
    TC_SPAWN_UNSAFE = 7U,
    TC_SPAWN_VARIADIC = 8U,
    TC_SPAWN_DIRECT_BUILTIN = 9U,
    TC_SPAWN_REQUIRES_LOCK = 10U,
    TC_SPAWN_BAD_PARAM_COUNT = 11U,
    TC_SPAWN_BAD_RET_TYPE = 12U,
};

enum TcCellErr : uint8_t {
    TC_CELL_OK = 0U,
    TC_CELL_ARITY = 1U,
    TC_CELL_NOT_CELL_PTR = 2U,
};

enum TcCkdErr : uint8_t {
    TC_CKD_OK = 0U,
    TC_CKD_SILENT_ERROR = 1U,
    TC_CKD_ARITY = 2U,
    TC_CKD_BAD_RESULT_PTR = 3U,
    TC_CKD_BAD_ARG1 = 4U,
    TC_CKD_BAD_ARG2 = 5U,
};

enum TcCallArityErr : uint8_t {
    TC_ARITY_OK = 0U,
    TC_ARITY_TOO_FEW = 1U,
    TC_ARITY_TOO_MANY = 2U,
};

enum TcCallArgErr : uint8_t {
    TC_CARG_OK = 0U,
    TC_CARG_CELL_ARRAY_PTR = 1U,
    TC_CARG_RVALUE_ARRAY_ESCAPE = 2U,
    TC_CARG_STDOUT_BYTE_ARG = 3U,
    TC_CARG_OWNER_INTO_BORROW = 4U,
    TC_CARG_INCOMPATIBLE = 5U,
};

enum TcGenericAssocErr : uint8_t {
    TC_GEN_AERR_NONE = 0U,
    TC_GEN_AERR_DUP_DEFAULT = 1U,
    TC_GEN_AERR_DUP_TYPE = 2U,
    TC_GEN_AERR_MULTI_MATCH = 3U,
};

struct TcTypeDesc {
    enum TcTypeKind kind;
    enum TcPrimKind prim;
    enum TcTypeKind inner_kind;
    enum TcPrimKind inner_prim;
    struct TcQuals quals;
    struct TcQuals inner_quals;
    bool is_owned;
    bool is_nullable;
    bool is_noescape;
    bool is_static_lt;
    bool has_inner;
};

struct TcAssignIn {
    struct TcTypeDesc dst;
    struct TcTypeDesc src;
    bool types_equal;
    bool inner_equal;
    bool ignore_null;
    bool allow_array_decay;
};

struct TcJoinPtrIn {
    struct TcTypeDesc a;
    struct TcTypeDesc b;
    bool inners_equal;
};

struct TcJoinPtrPlan {
    bool ok;
    bool swapped;
    bool is_nullptr_arm;
    bool is_nullable;
    bool is_noescape;
    bool is_static_lt;
    bool inner_from_other;
    bool lifetime_from_other;
    bool clone_inner_quals;
    struct TcQuals new_inner_quals;
};

struct TcJoinArmsIn {
    enum TcTypeKind a_kind;
    enum TcPrimKind a_prim;
    struct TcQuals a_quals;
    uint64_t a_array_len;
    bool a_arith;
    bool a_is_float;
    enum TcTypeKind b_kind;
    enum TcPrimKind b_prim;
    struct TcQuals b_quals;
    uint64_t b_array_len;
    bool b_arith;
    bool b_is_float;
    bool array_elems_equal;
};

struct TcJoinArmsPlan {
    enum TcJoinArmAction action;
    bool decay_a_func;
    bool decay_b_func;
    bool array_from_b;
    uint64_t array_len;
};

struct TcLvalueNode {
    enum TcLvalueKind kind;
    bool member_is_arrow;
    bool index_base_is_array;
    bool index_has_crt_argc;
    bool index_is_cstr_bytes;
    bool init_has_type;
};

struct TcWriteIn {
    enum TcTypeKind target_kind;
    bool target_is_const;
    bool target_has_const_member;
    bool is_lvalue;
    bool is_ident;
    bool ident_found;
    bool ident_has_type;
    enum TcTypeKind ident_type_kind;
    bool ident_is_const;
    bool ident_is_static_storage;
    bool is_index;
    bool index_base_is_const_slice;
    bool is_member;
    enum TcTypeKind member_base_kind;
    bool member_is_tagged_tag;
    bool member_is_count_locked;
};

struct TcPackedFieldIn {
    bool top_is_array;
    uint32_t top_align;
    bool any_volatile;
    enum TcTypeKind leaf_kind;
    enum TcPrimKind leaf_prim;
    bool leaf_is_packed;
    uint32_t leaf_byte_align;
};

struct TcFieldMeta {
    uint32_t name;
    bool is_bitfield;
    bool is_union_variant;
    bool zero_invalid;
    int64_t when_val;
};

struct TcInitFieldOut {
    size_t field;
    size_t next;
};

struct TcInitItemDesc {
    size_t destination;
};

struct TcTaggedScanOut {
    enum TcTaggedInitErr err;
    size_t bad_item_idx;
    bool has_tag_item;
    size_t tag_item_idx;
    bool has_variant;
    size_t variant_item_idx;
    size_t variant_field_idx;
};

struct TcTaggedVerifyOut {
    enum TcTaggedInitErr err;
    size_t zero_invalid_count;
};

struct TcSymKey {
    uint32_t name;
    uint32_t orig_name;
    uint32_t local_decl_name;
    uint32_t scope_depth;
    uint32_t tu_id;
    bool is_tu_private;
    bool has_local_decl;
};

struct TcEnumVarKey {
    uint32_t name;
    int64_t value;
};

struct TcEnumValOut {
    bool found;
    int64_t value;
};

struct TcGlobalKey {
    uint32_t name;
    uint32_t tu_id;
    bool is_global;
    bool is_static;
};

struct TcTagTok {
    uint16_t kind;
    uint32_t sym;
    uint64_t int_val;
    double float_val;
    bool is_float_lit;
    bool is_int_or_char_lit;
    bool int_is_unsigned;
    uint8_t int_long_count;
    bool int_is_decimal;
    bool float_is_f32;
};

struct TcTagDeclDesc {
    enum TcTagDeclKind kind;
    uint32_t name;
    uint32_t tag_input;
    bool is_forward;
    bool is_union;
    bool is_packed;
    size_t tok_off;
    size_t tok_len;
};

struct TcTagMergeOut {
    enum TcTagMergeErr err;
    size_t err_decl_idx;
};

struct TcSpawnIn {
    bool scoped;
    size_t arg_count;
    size_t expected_params;
    bool scope_is_error;
    enum TcTypeKind scope_kind;
    bool scope_is_owned;
    bool scope_has_inner;
    bool scope_inner_const;
    enum TcTypeKind scope_inner_kind;
    bool scope_inner_is_thread_scope;
    bool fn_arg_is_error;
    enum TcTypeKind fn_ty_kind;
    bool fn_is_foreign_or_filc;
    bool fn_is_unsafe;
    bool fn_is_variadic;
    bool fn_needs_direct_call;
    uint8_t fn_requires_lock_count;
    size_t fn_param_count;
    bool fn_has_ret;
    enum TcTypeKind fn_ret_kind;
    enum TcPrimKind fn_ret_prim;
};

struct TcCellIn {
    size_t arg_count;
    size_t expected_params;
    bool has_arg0_type;
    enum TcTypeKind arg0_kind;
    bool arg0_has_inner;
    enum TcTypeKind arg0_inner_kind;
    bool arg0_inner_is_cell;
};

struct TcCkdIn {
    size_t arg_count;
    size_t expected_params;
    bool any_arg_error;
    bool arg0_has_type;
    enum TcTypeKind arg0_kind;
    bool arg0_has_inner;
    bool arg0_inner_const;
    enum TcTypeKind arg0_inner_kind;
    enum TcPrimKind arg0_inner_prim;
    enum TcTypeKind arg1_kind;
    enum TcPrimKind arg1_prim;
    enum TcTypeKind arg2_kind;
    enum TcPrimKind arg2_prim;
};

struct TcCallArgIn {
    struct TcAssignIn assign;
    bool projects_into_cell;
    bool is_stored_array;
    bool call_may_keep_pointer;
    bool stdout_byte_fallback_ok;
};

struct TcGenericAssoc {
    bool is_default;
    bool type_valid;
    bool matches_control;
};

struct TcGenericPlan {
    bool ok;
    bool no_match;
    size_t selected_idx;
};

/* ---- Stage 17e internal helpers ----------------------------------------- */

static bool tc_quals_dropped(struct TcQuals dst_q, struct TcQuals src_q) {
    return (src_q.is_const && !dst_q.is_const) ||
           (src_q.is_volatile && !dst_q.is_volatile) ||
           (src_q.is_restrict && !dst_q.is_restrict);
}

static bool tc_quals_equal(struct TcQuals a, struct TcQuals b) {
    return a.is_const == b.is_const &&
           a.is_volatile == b.is_volatile &&
           a.is_restrict == b.is_restrict;
}

static struct TcQuals tc_quals_union(struct TcQuals a, struct TcQuals b) {
    return (struct TcQuals){
        .is_const = a.is_const || b.is_const,
        .is_volatile = a.is_volatile || b.is_volatile,
        .is_restrict = a.is_restrict || b.is_restrict,
    };
}

static enum TcTagMergeFlag tc_tmf_or(enum TcTagMergeFlag cur, enum TcTagMergeFlag add) {
    return (enum TcTagMergeFlag)((uint8_t)cur | (uint8_t)add);
}

static bool tc_prim_is_integer(enum TcPrimKind pk) {
    switch (pk) {
        case TC_PRIM_CHAR:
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

static bool tc_desc_is_integer(enum TcTypeKind kind, enum TcPrimKind prim) {
    if (kind == TC_TY_BITINT) {
        return true;
    }
    return kind == TC_TY_PRIM && tc_prim_is_integer(prim);
}

static bool tc_desc_is_numeric(enum TcTypeKind kind, enum TcPrimKind prim) {
    if (tc_desc_is_integer(kind, prim)) {
        return true;
    }
    return kind == TC_TY_PRIM && (prim == TC_PRIM_F32 || prim == TC_PRIM_F64);
}

/* ---- 4. Tier 1: Assignability, pointer/arm joins & atomic scalar -------- */

bool tc_is_atomic_scalar(enum TcTypeKind kind, enum TcPrimKind prim) {
    if (kind != TC_TY_PRIM) {
        return false;
    }
    return prim == TC_PRIM_BOOL || tc_prim_is_integer(prim);
}

bool tc_is_assignable(struct TcAssignIn in) {
    struct TcTypeDesc dst = in.dst;
    struct TcTypeDesc src = in.src;
    if (dst.kind == TC_TY_ERROR || src.kind == TC_TY_ERROR) {
        return true;
    }
    if (in.allow_array_decay && dst.kind == TC_TY_PTR && src.kind == TC_TY_ARRAY && src.has_inner) {
        src = (struct TcTypeDesc){
            .kind = TC_TY_PTR,
            .prim = TC_PRIM_VOID,
            .inner_kind = src.inner_kind,
            .inner_prim = src.inner_prim,
            .quals = { .is_const = false, .is_volatile = false, .is_restrict = false },
            .inner_quals = src.inner_quals,
            .is_owned = false,
            .is_nullable = false,
            .is_noescape = false,
            .is_static_lt = false,
            .has_inner = true,
        };
    }
    if (dst.kind == TC_TY_PTR && src.kind == TC_TY_NULLPTR) {
        return dst.is_nullable;
    }
    if (dst.kind == TC_TY_PTR && dst.has_inner && dst.inner_kind == TC_TY_FUNC &&
        src.kind == TC_TY_FUNC) {
        return in.inner_equal;
    }
    if (dst.kind == TC_TY_PTR && src.kind == TC_TY_PTR) {
        if (!in.ignore_null && src.is_nullable && !dst.is_nullable) {
            return false;
        }
        if (dst.is_owned && !src.is_owned) {
            return false;
        }
        if (!dst.is_owned && src.is_owned) {
            return false;
        }
        if (tc_quals_dropped(dst.inner_quals, src.inner_quals)) {
            return false;
        }
        if (dst.has_inner && dst.inner_kind == TC_TY_PRIM && dst.inner_prim == TC_PRIM_VOID &&
            src.has_inner && src.inner_kind != TC_TY_FUNC && !dst.is_owned) {
            return true;
        }
        return in.inner_equal;
    }
    if (dst.kind == TC_TY_SLICE && src.kind == TC_TY_SLICE) {
        if (tc_quals_dropped(dst.inner_quals, src.inner_quals)) {
            return false;
        }
        if (dst.is_owned != src.is_owned) {
            return false;
        }
        return in.inner_equal;
    }
    if (dst.kind == TC_TY_ARRAY && src.kind == TC_TY_ARRAY &&
        tc_quals_dropped(dst.quals, src.quals)) {
        return false;
    }
    if (src.kind == TC_TY_PRIM && src.prim == TC_PRIM_BOOL &&
        tc_desc_is_integer(dst.kind, dst.prim)) {
        return true;
    }
    if (tc_desc_is_numeric(dst.kind, dst.prim) && tc_desc_is_numeric(src.kind, src.prim)) {
        return true;
    }
    if ((dst.kind == TC_TY_ENUM && tc_desc_is_integer(src.kind, src.prim)) ||
        (tc_desc_is_integer(dst.kind, dst.prim) && src.kind == TC_TY_ENUM)) {
        return true;
    }
    if (dst.kind == TC_TY_PRIM && dst.prim == TC_PRIM_BOOL &&
        src.kind == TC_TY_PRIM && src.prim == TC_PRIM_BOOL) {
        return true;
    }
    return in.types_equal;
}

bool tc_owner_into_borrow(struct TcTypeDesc dst, struct TcTypeDesc src) {
    if (dst.kind == TC_TY_PTR && src.kind == TC_TY_PTR) {
        return src.is_owned && !dst.is_owned;
    }
    if (dst.kind == TC_TY_SLICE && src.kind == TC_TY_SLICE) {
        return src.is_owned && !dst.is_owned;
    }
    return false;
}

struct TcJoinPtrPlan tc_join_pointers_plan(struct TcJoinPtrIn in) {
    struct TcJoinPtrPlan none = {};
    struct TcTypeDesc a = in.a;
    struct TcTypeDesc b = in.b;
    bool swapped = false;
    if (a.kind != TC_TY_PTR) {
        struct TcTypeDesc tmp = a;
        a = b;
        b = tmp;
        swapped = true;
    }
    if (a.kind != TC_TY_PTR) {
        return none;
    }
    if (b.kind == TC_TY_NULLPTR) {
        return (struct TcJoinPtrPlan){
            .ok = true,
            .swapped = swapped,
            .is_nullptr_arm = true,
            .is_nullable = true,
            .is_noescape = a.is_noescape,
            .is_static_lt = a.is_static_lt,
            .inner_from_other = false,
            .lifetime_from_other = false,
            .clone_inner_quals = false,
            .new_inner_quals = a.inner_quals,
        };
    }
    if (b.kind != TC_TY_PTR) {
        return none;
    }
    bool is_nullable = a.is_nullable || b.is_nullable;
    bool is_noescape = a.is_noescape || b.is_noescape;
    bool is_static_lt = a.is_static_lt && b.is_static_lt;

    bool x_void = a.has_inner && a.inner_kind == TC_TY_PRIM && a.inner_prim == TC_PRIM_VOID;
    bool y_void = b.has_inner && b.inner_kind == TC_TY_PRIM && b.inner_prim == TC_PRIM_VOID;
    struct TcQuals xq = a.inner_quals;
    struct TcQuals yq = b.inner_quals;
    bool from_b = y_void || (!x_void && tc_quals_dropped(xq, yq));

    enum TcTypeKind inner_kind = from_b ? b.inner_kind : a.inner_kind;
    enum TcPrimKind inner_prim = from_b ? b.inner_prim : a.inner_prim;
    bool inner_has = from_b ? b.has_inner : a.has_inner;
    struct TcQuals cur_iq = from_b ? yq : xq;

    bool lender_from_b = from_b;
    bool lender_static = lender_from_b ? b.is_static_lt : a.is_static_lt;
    if (lender_static) {
        lender_from_b = !from_b;
    }

    struct TcQuals quals = tc_quals_union(xq, yq);
    bool clone_inner = !tc_quals_equal(cur_iq, quals) &&
                       inner_kind != TC_TY_ARRAY && inner_kind != TC_TY_SLICE;
    struct TcQuals joined_iq = clone_inner ? quals : cur_iq;

    struct TcTypeDesc joined = a;
    joined.is_nullable = is_nullable;
    joined.is_noescape = is_noescape;
    joined.is_static_lt = is_static_lt;
    joined.inner_kind = inner_kind;
    joined.inner_prim = inner_prim;
    joined.inner_quals = joined_iq;
    joined.has_inner = inner_has;

    bool eq_a = from_b ? in.inners_equal : true;
    bool eq_b = from_b ? true : in.inners_equal;
    if (!tc_is_assignable((struct TcAssignIn){
            .dst = joined, .src = a, .types_equal = false, .inner_equal = eq_a,
            .ignore_null = false, .allow_array_decay = false,
        }) ||
        !tc_is_assignable((struct TcAssignIn){
            .dst = joined, .src = b, .types_equal = false, .inner_equal = eq_b,
            .ignore_null = false, .allow_array_decay = false,
        })) {
        return none;
    }
    return (struct TcJoinPtrPlan){
        .ok = true,
        .swapped = swapped,
        .is_nullptr_arm = false,
        .is_nullable = is_nullable,
        .is_noescape = is_noescape,
        .is_static_lt = is_static_lt,
        .inner_from_other = from_b,
        .lifetime_from_other = lender_from_b,
        .clone_inner_quals = clone_inner,
        .new_inner_quals = joined_iq,
    };
}

struct TcJoinArmsPlan tc_join_arms_plan(struct TcJoinArmsIn in) {
    bool decay_a = in.a_kind == TC_TY_FUNC;
    bool decay_b = in.b_kind == TC_TY_FUNC;
    enum TcTypeKind ak = decay_a ? TC_TY_PTR : in.a_kind;
    enum TcTypeKind bk = decay_b ? TC_TY_PTR : in.b_kind;
    if (ak == TC_TY_PTR || bk == TC_TY_PTR) {
        return (struct TcJoinArmsPlan){
            .action = TC_JOIN_PTRS,
            .decay_a_func = decay_a,
            .decay_b_func = decay_b,
            .array_from_b = false,
            .array_len = 0ULL,
        };
    }
    if (ak == TC_TY_ARRAY && bk == TC_TY_ARRAY) {
        bool from_b = tc_quals_dropped(in.a_quals, in.b_quals);
        if (!in.array_elems_equal || (from_b && tc_quals_dropped(in.b_quals, in.a_quals))) {
            return (struct TcJoinArmsPlan){ .action = TC_JOIN_ERR_ARRAY };
        }
        uint64_t min_len = in.a_array_len < in.b_array_len ? in.a_array_len : in.b_array_len;
        return (struct TcJoinArmsPlan){
            .action = TC_JOIN_ARRAY,
            .decay_a_func = false,
            .decay_b_func = false,
            .array_from_b = from_b,
            .array_len = min_len,
        };
    }
    if (in.a_arith && in.b_arith) {
        return (struct TcJoinArmsPlan){
            .action = in.a_is_float == in.b_is_float ? TC_JOIN_USE_A : TC_JOIN_COMMON_FLOAT,
        };
    }
    bool a_void = ak == TC_TY_PRIM && in.a_prim == TC_PRIM_VOID;
    bool b_void = bk == TC_TY_PRIM && in.b_prim == TC_PRIM_VOID;
    if ((ak == TC_TY_NULLPTR && bk == TC_TY_NULLPTR) || (a_void && b_void)) {
        return (struct TcJoinArmsPlan){ .action = TC_JOIN_USE_A };
    }
    return (struct TcJoinArmsPlan){ .action = TC_JOIN_ERR_TYPES };
}

/* ---- 5. Tier 1: Lvalue, write-target, array, packed-field & mutex ------- */

enum TcLvalueStep tc_classify_lvalue_node(struct TcLvalueNode n) {
    if (n.kind == TC_LVK_MEMBER) {
        return n.member_is_arrow ? TC_LV_TRUE : TC_LV_FOLLOW_MEMBER;
    }
    if (n.kind == TC_LVK_INDEX) {
        if (n.index_base_is_array) {
            return TC_LV_CHECK_STORED_INDEX;
        }
        return (!n.index_has_crt_argc && !n.index_is_cstr_bytes) ? TC_LV_TRUE : TC_LV_FALSE;
    }
    if (n.kind == TC_LVK_IDENT || n.kind == TC_LVK_DEREF) {
        return TC_LV_TRUE;
    }
    if (n.kind == TC_LVK_INIT_LIST) {
        return n.init_has_type ? TC_LV_TRUE : TC_LV_FALSE;
    }
    return TC_LV_FALSE;
}

enum TcLvalueStep tc_classify_stored_array_node(struct TcLvalueNode n) {
    if (n.kind == TC_LVK_TERNARY) {
        return TC_LV_SPLIT_TERNARY;
    }
    return tc_classify_lvalue_node(n);
}

enum TcWriteErr tc_check_write_target(struct TcWriteIn in) {
    if (in.target_kind == TC_TY_ERROR) {
        return TC_WRITE_OK;
    }
    bool lvalue = in.is_lvalue;
    if (in.is_ident) {
        lvalue = in.ident_found && in.ident_has_type && in.ident_type_kind != TC_TY_FUNC;
        if (lvalue && in.ident_is_const &&
            (in.ident_type_kind != TC_TY_SLICE || in.ident_is_static_storage)) {
            return TC_WRITE_CONST_OBJECT;
        }
    }
    if (!lvalue || in.target_kind == TC_TY_FUNC || in.target_kind == TC_TY_ARRAY) {
        return TC_WRITE_NOT_LVALUE;
    }
    if (in.target_is_const) {
        return TC_WRITE_CONST_OBJECT;
    }
    if (in.target_kind == TC_TY_STRUCT && in.target_has_const_member) {
        return TC_WRITE_CONST_MEMBER;
    }
    if (in.is_index && in.index_base_is_const_slice) {
        return TC_WRITE_CONST_SLICE_ELEM;
    }
    if (!in.is_member) {
        return TC_WRITE_OK;
    }
    if (in.member_base_kind == TC_TY_SLICE) {
        return TC_WRITE_SLICE_META;
    }
    if (in.member_base_kind != TC_TY_STRUCT) {
        return TC_WRITE_OK;
    }
    if (in.member_is_tagged_tag && in.member_is_count_locked) {
        return TC_WRITE_TAGGED_AND_COUNT_LOCK;
    }
    if (in.member_is_tagged_tag) {
        return TC_WRITE_TAGGED_LOCK;
    }
    if (in.member_is_count_locked) {
        return TC_WRITE_COUNT_LOCK;
    }
    return TC_WRITE_OK;
}

bool tc_check_array_storage(bool contains_owning_array) {
    return contains_owning_array;
}

bool tc_check_const_array_owner(bool contains_owning_array, enum TcTypeKind leaf_kind,
                                bool qualified, bool leaf_is_const, bool leaf_needs_drop) {
    if (!contains_owning_array) {
        return false;
    }
    return leaf_kind == TC_TY_STRUCT && (qualified || leaf_is_const) && leaf_needs_drop;
}

bool tc_check_array_indirection(bool owned, enum TcTypeKind elem_kind, bool elem_needs_drop) {
    return owned && elem_kind == TC_TY_ARRAY && elem_needs_drop;
}

bool tc_supported_packed_field(struct TcPackedFieldIn in) {
    if (in.top_is_array && in.top_align != 1U) {
        return false;
    }
    if (in.any_volatile) {
        return false;
    }
    if (in.leaf_kind == TC_TY_ERROR) {
        return true;
    }
    if (in.leaf_kind == TC_TY_STRUCT) {
        return in.leaf_is_packed && in.leaf_byte_align == 1U;
    }
    return in.leaf_kind == TC_TY_PRIM && tc_prim_is_integer(in.leaf_prim);
}

bool tc_names_mutex(bool is_addr_of, bool operand_is_member,
                    bool operand_is_ident, bool ident_found) {
    if (!is_addr_of) {
        return false;
    }
    if (operand_is_member) {
        return true;
    }
    return operand_is_ident && ident_found;
}

/* ---- 6. Tier 1: Initializer field-index, omissions & tagged-union ------- */

struct TcInitFieldOut tc_init_field(const struct TcFieldMeta[_Slice] fields,
                                    uint32_t name, size_t next) {
    size_t field = next;
    if (name != 0U) {
        field = fields.len;
        for (size_t i = 0U; i < fields.len; ++i) {
            if (fields[i].name == name) {
                field = i;
                break;
            }
        }
    } else {
        while (field < fields.len && fields[field].is_bitfield && fields[field].name == 0U) {
            ++field;
        }
    }
    size_t out_next = field < fields.len ? field + 1U : next;
    return (struct TcInitFieldOut){ .field = field, .next = out_next };
}

enum TcInitOmitKind tc_check_init_omission_kind(enum TcTypeKind kind, bool is_union,
                                                bool has_elem, uint64_t array_len,
                                                size_t init_count, bool zero_invalid) {
    if (kind == TC_TY_ARRAY) {
        return (has_elem && (uint64_t)init_count < array_len && zero_invalid)
                   ? TC_OMIT_ARRAY_TAIL
                   : TC_OMIT_NONE;
    }
    if (kind == TC_TY_STRUCT && !is_union) {
        return TC_OMIT_STRUCT_FIELDS;
    }
    if (init_count == 0U && zero_invalid) {
        return TC_OMIT_EMPTY_SCALAR;
    }
    return TC_OMIT_NONE;
}

size_t tc_find_omitted_fields(const struct TcFieldMeta[_Slice] fields,
                              const uint8_t[_Slice] covered,
                              uint8_t[_Slice] out_reject) {
    size_t n = 0U;
    for (size_t f = 0U; f < fields.len; ++f) {
        bool bad = (covered[f] == 0U) && !fields[f].is_union_variant && fields[f].zero_invalid;
        out_reject[f] = bad ? 1U : 0U;
        if (bad) {
            ++n;
        }
    }
    return n;
}

struct TcTaggedScanOut tc_tagged_init_scan(const struct TcFieldMeta[_Slice] fields,
                                           uint32_t tagged_by,
                                           const struct TcInitItemDesc[_Slice] items) {
    struct TcTaggedScanOut out = {};
    for (size_t i = 0U; i < items.len; ++i) {
        const size_t dest = items[i].destination;
        if (dest >= fields.len) {
            continue;
        }
        const struct TcFieldMeta fd = fields[dest];
        if (fd.name == tagged_by) {
            out.has_tag_item = true;
            out.tag_item_idx = i;
        } else if (fd.is_union_variant) {
            if (out.has_variant) {
                out.err = TC_TINIT_MULTI_VARIANT;
                out.bad_item_idx = i;
                return out;
            }
            out.has_variant = true;
            out.variant_item_idx = i;
            out.variant_field_idx = dest;
        }
    }
    return out;
}

struct TcTaggedVerifyOut tc_tagged_init_verify(const struct TcFieldMeta[_Slice] fields,
                                               bool has_tag_item, bool tag_is_const,
                                               int64_t tag_val, bool has_variant,
                                               size_t variant_field_idx) {
    if (has_tag_item && !tag_is_const) {
        return (struct TcTaggedVerifyOut){ .err = TC_TINIT_NON_CONST_TAG, .zero_invalid_count = 0U };
    }
    int64_t tag = has_tag_item ? tag_val : 0;
    if (has_variant) {
        if (fields[variant_field_idx].when_val != tag) {
            return (struct TcTaggedVerifyOut){
                .err = TC_TINIT_VARIANT_MISMATCH,
                .zero_invalid_count = 0U,
            };
        }
        return (struct TcTaggedVerifyOut){ .err = TC_TINIT_OK, .zero_invalid_count = 0U };
    }
    size_t bad = 0U;
    for (size_t f = 0U; f < fields.len; ++f) {
        if (fields[f].is_union_variant && fields[f].when_val == tag && fields[f].zero_invalid) {
            ++bad;
        }
    }
    if (bad > 0U) {
        return (struct TcTaggedVerifyOut){
            .err = TC_TINIT_ZERO_INVALID_VARIANT,
            .zero_invalid_count = bad,
        };
    }
    return (struct TcTaggedVerifyOut){ .err = TC_TINIT_OK, .zero_invalid_count = 0U };
}

/* ---- 7. Tier 2: Scoped lookups & multi-TU tag compatibility/merge ------- */

size_t tc_lookup_sym_scoped(const struct TcSymKey[_Slice] syms, uint32_t name,
                            uint32_t current_tu_id) {
    for (size_t i = syms.len; i > 0U; --i) {
        const struct TcSymKey e = syms[i - 1U];
        if (e.scope_depth == 0U) {
            break;
        }
        if (e.name == name || (e.has_local_decl && e.local_decl_name == name)) {
            return i - 1U;
        }
    }
    for (size_t i = syms.len; i > 0U; --i) {
        const struct TcSymKey e = syms[i - 1U];
        if (e.scope_depth > 0U) {
            continue;
        }
        if (e.is_tu_private && e.tu_id == current_tu_id &&
            (e.orig_name == name || e.name == name)) {
            return i - 1U;
        }
    }
    for (size_t i = syms.len; i > 0U; --i) {
        const struct TcSymKey e = syms[i - 1U];
        if (e.scope_depth > 0U || e.is_tu_private) {
            continue;
        }
        if (e.name == name) {
            return i - 1U;
        }
    }
    return TC_SIZE_MAX;
}

size_t tc_lookup_name_first(const uint32_t[_Slice] names, uint32_t target) {
    for (size_t i = 0U; i < names.len; ++i) {
        if (names[i] == target) {
            return i;
        }
    }
    return TC_SIZE_MAX;
}

size_t tc_lookup_struct_idx(const uint32_t[_Slice] names, bool has_mutex, uint32_t mutex_name,
                            bool has_guard, uint32_t guard_name, uint32_t target) {
    size_t idx = tc_lookup_name_first(names, target);
    if (idx != TC_SIZE_MAX) {
        return idx;
    }
    if (has_mutex && mutex_name == target) {
        return names.len;
    }
    if (has_guard && guard_name == target) {
        return names.len + 1U;
    }
    return TC_SIZE_MAX;
}

struct TcEnumValOut tc_lookup_enum_val(const struct TcEnumVarKey[_Slice] vars, uint32_t name) {
    for (size_t i = 0U; i < vars.len; ++i) {
        if (vars[i].name == name) {
            return (struct TcEnumValOut){ .found = true, .value = vars[i].value };
        }
    }
    return (struct TcEnumValOut){ .found = false, .value = 0 };
}

size_t tc_lookup_earlier_global(const struct TcGlobalKey[_Slice] decls, uint32_t name,
                                uint32_t current_tu_id) {
    for (size_t i = decls.len; i > 0U; --i) {
        const struct TcGlobalKey d = decls[i - 1U];
        if (d.is_global && d.name == name && (!d.is_static || d.tu_id == current_tu_id)) {
            return i - 1U;
        }
    }
    return TC_SIZE_MAX;
}

bool tc_same_tag_tokens(bool is_struct, bool a_packed, bool b_packed,
                        const struct TcTagTok[_Slice] a_toks,
                        const struct TcTagTok[_Slice] b_toks) {
    if (is_struct && a_packed != b_packed) {
        return false;
    }
    if (a_toks.len == 0U || a_toks.len != b_toks.len) {
        return false;
    }
    for (size_t i = 0U; i < a_toks.len; ++i) {
        const struct TcTagTok x = a_toks[i];
        const struct TcTagTok y = b_toks[i];
        if (x.kind != y.kind || x.sym != y.sym ||
            (x.is_float_lit && x.float_val != y.float_val) ||
            (x.is_int_or_char_lit && x.int_val != y.int_val) ||
            x.int_is_unsigned != y.int_is_unsigned ||
            x.int_long_count != y.int_long_count ||
            x.int_is_decimal != y.int_is_decimal ||
            x.float_is_f32 != y.float_is_f32) {
            return false;
        }
    }
    return true;
}

struct TcTagMergeOut tc_merge_tags_plan(const struct TcTagDeclDesc[_Slice] decls,
                                        const struct TcTagTok[_Slice] all_toks,
                                        enum TcTagMergeFlag[_Slice] out_flags) {
    for (size_t i = 0U; i < decls.len; ++i) {
        out_flags[i] = TC_TMF_KEEP;
    }
    for (size_t i = 0U; i < decls.len; ++i) {
        const struct TcTagDeclDesc decl = decls[i];
        if (decl.kind != TC_TDECL_STRUCT && decl.kind != TC_TDECL_ENUM) {
            continue;
        }
        bool forward = decl.kind == TC_TDECL_STRUCT && decl.is_forward;
        for (size_t j = 0U; j < i; ++j) {
            const struct TcTagDeclDesc prior = decls[j];
            if (prior.name != decl.name ||
                (prior.kind != TC_TDECL_STRUCT && prior.kind != TC_TDECL_ENUM)) {
                continue;
            }
            bool prior_forward = prior.kind == TC_TDECL_STRUCT && prior.is_forward;
            if (forward || prior_forward) {
                if (prior.kind != decl.kind || prior.is_union != decl.is_union) {
                    return (struct TcTagMergeOut){
                        .err = TC_TME_FORWARD_CONFLICT,
                        .err_decl_idx = i,
                    };
                }
                if (forward) {
                    out_flags[i] = tc_tmf_or(out_flags[i], TC_TMF_DROP_REPEATED);
                } else {
                    out_flags[j] = tc_tmf_or(out_flags[j], TC_TMF_DROP_REPEATED);
                    if (prior.tag_input == decl.tag_input) {
                        out_flags[i] = tc_tmf_or(out_flags[i], TC_TMF_SET_HAS_FORWARD);
                    }
                }
                continue;
            }
            if (prior.kind != decl.kind) {
                continue;
            }
            if (prior.tag_input == decl.tag_input) {
                return (struct TcTagMergeOut){
                    .err = TC_TME_CONFLICT_OR_REPEATED,
                    .err_decl_idx = i,
                };
            }
            const struct TcTagTok[_Slice] ptoks = all_toks[prior.tok_off..prior.tok_off + prior.tok_len];
            const struct TcTagTok[_Slice] dtoks = all_toks[decl.tok_off..decl.tok_off + decl.tok_len];
            if (!tc_same_tag_tokens(decl.kind == TC_TDECL_STRUCT, prior.is_packed, decl.is_packed,
                                    ptoks, dtoks)) {
                return (struct TcTagMergeOut){
                    .err = TC_TME_CONFLICT_OR_REPEATED,
                    .err_decl_idx = i,
                };
            }
            out_flags[i] = tc_tmf_or(out_flags[i], TC_TMF_DROP_REPEATED);
        }
    }
    return (struct TcTagMergeOut){ .err = TC_TME_OK, .err_decl_idx = 0U };
}

/* ---- 8. Tier 2: Built-in call & call-argument contract classifiers ------ */

enum TcSpawnErr tc_check_spawn_call(struct TcSpawnIn in) {
    if (in.arg_count != in.expected_params) {
        return in.scoped ? TC_SPAWN_ARITY_SCOPED : TC_SPAWN_ARITY_UNSCOPED;
    }
    if (in.scoped) {
        if (in.scope_is_error) {
            return TC_SPAWN_SILENT_ERROR;
        }
        if (in.scope_kind != TC_TY_PTR || in.scope_is_owned || !in.scope_has_inner ||
            in.scope_inner_const || in.scope_inner_kind != TC_TY_STRUCT ||
            !in.scope_inner_is_thread_scope) {
            return TC_SPAWN_BAD_SCOPE;
        }
    }
    if (in.fn_arg_is_error) {
        return TC_SPAWN_SILENT_ERROR;
    }
    if (in.fn_ty_kind != TC_TY_FUNC) {
        return TC_SPAWN_NOT_FUNC;
    }
    if (in.fn_is_foreign_or_filc) {
        return TC_SPAWN_FOREIGN;
    }
    if (in.fn_is_unsafe) {
        return TC_SPAWN_UNSAFE;
    }
    if (in.fn_is_variadic) {
        return TC_SPAWN_VARIADIC;
    }
    if (in.fn_needs_direct_call) {
        return TC_SPAWN_DIRECT_BUILTIN;
    }
    if (in.fn_requires_lock_count > 0U) {
        return TC_SPAWN_REQUIRES_LOCK;
    }
    if (in.fn_param_count != 1U) {
        return TC_SPAWN_BAD_PARAM_COUNT;
    }
    bool ret_ok = in.fn_has_ret &&
                  (in.fn_ret_kind == TC_TY_ENUM ||
                   (in.fn_ret_kind == TC_TY_PRIM &&
                    (in.fn_ret_prim == TC_PRIM_VOID || in.fn_ret_prim == TC_PRIM_BOOL ||
                     tc_prim_is_integer(in.fn_ret_prim))));
    if (!ret_ok) {
        return TC_SPAWN_BAD_RET_TYPE;
    }
    return TC_SPAWN_OK;
}

enum TcCellErr tc_check_cell_call(struct TcCellIn in) {
    if (in.arg_count != in.expected_params) {
        return TC_CELL_ARITY;
    }
    if (!in.has_arg0_type || in.arg0_kind != TC_TY_PTR || !in.arg0_has_inner ||
        in.arg0_inner_kind != TC_TY_STRUCT || !in.arg0_inner_is_cell) {
        return TC_CELL_NOT_CELL_PTR;
    }
    return TC_CELL_OK;
}

enum TcCkdErr tc_check_ckd_call(struct TcCkdIn in) {
    if (in.arg_count != in.expected_params) {
        return TC_CKD_ARITY;
    }
    if (in.any_arg_error) {
        return TC_CKD_SILENT_ERROR;
    }
    if (!in.arg0_has_type || in.arg0_kind != TC_TY_PTR || !in.arg0_has_inner ||
        in.arg0_inner_const || in.arg0_inner_kind != TC_TY_PRIM ||
        !tc_is_stdckdint_prim(in.arg0_inner_prim)) {
        return TC_CKD_BAD_RESULT_PTR;
    }
    if (in.arg1_kind != TC_TY_PRIM || !tc_is_stdckdint_prim(in.arg1_prim)) {
        return TC_CKD_BAD_ARG1;
    }
    if (in.arg2_kind != TC_TY_PRIM || !tc_is_stdckdint_prim(in.arg2_prim)) {
        return TC_CKD_BAD_ARG2;
    }
    return TC_CKD_OK;
}

enum TcCallArityErr tc_check_call_arity(bool is_variadic, size_t arg_count, size_t param_count) {
    if (is_variadic || arg_count == param_count) {
        return TC_ARITY_OK;
    }
    return arg_count < param_count ? TC_ARITY_TOO_FEW : TC_ARITY_TOO_MANY;
}

enum TcCallArgErr tc_check_call_arg(struct TcCallArgIn in) {
    if (in.assign.src.kind == TC_TY_ERROR) {
        return TC_CARG_OK;
    }
    bool to_pointer = in.assign.src.kind == TC_TY_ARRAY &&
                      (in.assign.dst.kind == TC_TY_PTR || in.assign.dst.kind == TC_TY_ARRAY);
    if (to_pointer && in.projects_into_cell) {
        return TC_CARG_CELL_ARRAY_PTR;
    }
    if (to_pointer && !in.is_stored_array && in.call_may_keep_pointer) {
        return TC_CARG_RVALUE_ARRAY_ESCAPE;
    }
    if (tc_is_assignable(in.assign)) {
        return TC_CARG_OK;
    }
    if (in.stdout_byte_fallback_ok) {
        return TC_CARG_STDOUT_BYTE_ARG;
    }
    if (tc_owner_into_borrow(in.assign.dst, in.assign.src)) {
        return TC_CARG_OWNER_INTO_BORROW;
    }
    return TC_CARG_INCOMPATIBLE;
}

bool tc_is_bytes_call_name(const uint8_t[_Slice] name, bool is_ident, bool shadowed) {
    return is_ident && !shadowed && tc_bytes_eq(name, "sc_bytes");
}

bool tc_check_bytes_call_arg(size_t arg_count, bool arg_is_str, bool arg_is_crt_string) {
    return arg_count == 1U && (arg_is_str || arg_is_crt_string);
}

/* ---- 9. Tier 2: _Generic association selection planner ------------------ */

struct TcGenericPlan tc_select_generic_plan(const struct TcGenericAssoc[_Slice] assocs,
                                            const uint8_t[_Slice] compat_matrix,
                                            enum TcGenericAssocErr[_Slice] out_assoc_errs) {
    size_t n = assocs.len;
    bool valid = true;
    bool has_selected = false;
    bool has_fallback = false;
    size_t selected = 0U;
    size_t fallback = 0U;

    for (size_t i = 0U; i < n; ++i) {
        out_assoc_errs[i] = TC_GEN_AERR_NONE;
        const struct TcGenericAssoc a = assocs[i];
        if (a.is_default) {
            if (has_fallback) {
                out_assoc_errs[i] = TC_GEN_AERR_DUP_DEFAULT;
                valid = false;
            }
            has_fallback = true;
            fallback = i;
            continue;
        }
        if (!a.type_valid) {
            valid = false;
            continue;
        }
        for (size_t j = 0U; j < i; ++j) {
            if (!assocs[j].is_default && assocs[j].type_valid &&
                compat_matrix[i * n + j] != 0U) {
                out_assoc_errs[i] = TC_GEN_AERR_DUP_TYPE;
                valid = false;
                break;
            }
        }
        if (a.matches_control) {
            if (has_selected && valid) {
                out_assoc_errs[i] = TC_GEN_AERR_MULTI_MATCH;
                valid = false;
            }
            has_selected = true;
            selected = i;
        }
    }

    if (!valid) {
        return (struct TcGenericPlan){ .ok = false, .no_match = false, .selected_idx = 0U };
    }
    if (has_selected) {
        return (struct TcGenericPlan){ .ok = true, .no_match = false, .selected_idx = selected };
    }
    if (has_fallback) {
        return (struct TcGenericPlan){ .ok = true, .no_match = false, .selected_idx = fallback };
    }
    return (struct TcGenericPlan){ .ok = false, .no_match = true, .selected_idx = 0U };
}

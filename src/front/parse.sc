/*
 * Pure parser core (Stage 15a): token-stream cursor and sentinel validation,
 * joined `]]` half-bracket span splitting, overflow-safe scratch growth
 * planning, operator precedence and token classification tables, built-in type
 * and typedef classifiers, standard C23 and `[[sc::*]]` attribute classifiers,
 * primitive type-specifier resolution, `_BitInt(N)` width bounds, attribute
 * placement and limit checks, signed 64-bit enum arithmetic without stdckdint,
 * strict trailing-comma and `_Generic`/record-declaration predicates, and
 * checked `_sc_local_tag_<file_id>_<count>` formatting.
 *
 * The bootstrap emits this unit with `emit-c --lib`; parse_host.c owns
 * ScParser state, recursive-descent AST construction, ScArena allocation,
 * ScInterner interning, ScDiagEngine reporting, sc_check_source_tokens
 * (verified by GD17 ownership proofs), and the C API in parse.h.
 *
 * Stage 0 links parse.c instead, which build/safec23 does not link.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t PARSE_U32_MAX = 4294967295U;
static constexpr uint64_t PARSE_U64_MAX = 18446744073709551615ULL;
static constexpr uint64_t PARSE_I64_MAX_U64 = 9223372036854775807ULL;
static constexpr uint64_t PARSE_I64_MIN_MAG = 9223372036854775808ULL;
static constexpr uint64_t PARSE_I32_MAX_U64 = 2147483647ULL;
static constexpr uint64_t PARSE_I32_MIN_MAG = 2147483648ULL;
static constexpr uint8_t PARSE_MAX_FUNC_LOCKS = 8U;
static constexpr size_t PARSE_MAX_LIFETIMES = 16U;

/* Exact ScTokKind numeric values from front/token.h; parse_host.c checks every
 * constant with static_assert. */
enum ParseTokKind : uint16_t {
    PARSE_TOK_EOF = 0,
    PARSE_TOK_IDENT = 2,
    PARSE_TOK_LIFETIME = 3,
    PARSE_TOK_KW_AUTO = 9,
    PARSE_TOK_KW_BOOL = 10,
    PARSE_TOK_KW_CHAR = 13,
    PARSE_TOK_KW_CONST = 14,
    PARSE_TOK_KW_CONSTEXPR = 15,
    PARSE_TOK_KW_DOUBLE = 19,
    PARSE_TOK_KW_ENUM = 21,
    PARSE_TOK_KW_FLOAT = 24,
    PARSE_TOK_KW_INT = 29,
    PARSE_TOK_KW_LONG = 30,
    PARSE_TOK_KW_RESTRICT = 32,
    PARSE_TOK_KW_SHORT = 34,
    PARSE_TOK_KW_SIGNED = 35,
    PARSE_TOK_KW_ALIGNAS = 38,
    PARSE_TOK_KW_STRUCT = 42,
    PARSE_TOK_KW_TYPEOF = 46,
    PARSE_TOK_KW_TYPEOF_UNQUAL = 47,
    PARSE_TOK_KW_BITINT = 48,
    PARSE_TOK_KW_UNION = 49,
    PARSE_TOK_KW_UNSIGNED = 50,
    PARSE_TOK_KW_VOID = 51,
    PARSE_TOK_KW_VOLATILE = 52,
    PARSE_TOK_KW_ATOMIC = 54,
    PARSE_TOK_RPAREN = 67,
    PARSE_TOK_LBRACE = 68,
    PARSE_TOK_SEMI = 74,
    PARSE_TOK_COLON = 80,
    PARSE_TOK_PLUS = 85,
    PARSE_TOK_PLUSPLUS = 86,
    PARSE_TOK_PLUS_EQ = 87,
    PARSE_TOK_MINUS = 88,
    PARSE_TOK_MINUSMINUS = 89,
    PARSE_TOK_MINUS_EQ = 90,
    PARSE_TOK_STAR = 91,
    PARSE_TOK_STAR_EQ = 92,
    PARSE_TOK_SLASH = 93,
    PARSE_TOK_SLASH_EQ = 94,
    PARSE_TOK_PERCENT = 95,
    PARSE_TOK_PERCENT_EQ = 96,
    PARSE_TOK_AMP = 97,
    PARSE_TOK_AMPAMP = 98,
    PARSE_TOK_AMP_EQ = 99,
    PARSE_TOK_PIPE = 100,
    PARSE_TOK_PIPEPIPE = 101,
    PARSE_TOK_PIPE_EQ = 102,
    PARSE_TOK_CARET = 103,
    PARSE_TOK_CARET_EQ = 104,
    PARSE_TOK_TILDE = 105,
    PARSE_TOK_BANG = 106,
    PARSE_TOK_BANG_EQ = 107,
    PARSE_TOK_EQ = 108,
    PARSE_TOK_EQEQ = 109,
    PARSE_TOK_LT = 110,
    PARSE_TOK_LT_EQ = 111,
    PARSE_TOK_LSHIFT = 112,
    PARSE_TOK_LSHIFT_EQ = 113,
    PARSE_TOK_GT = 114,
    PARSE_TOK_GT_EQ = 115,
    PARSE_TOK_RSHIFT = 116,
    PARSE_TOK_RSHIFT_EQ = 117,
};

/* Exact ScPrimKind numeric values from front/ast.h; parse_host.c checks every
 * constant with static_assert. */
enum ParsePrimKind : uint8_t {
    PARSE_PRIM_VOID = 0,
    PARSE_PRIM_BOOL = 1,
    PARSE_PRIM_CHAR = 2,
    PARSE_PRIM_I8 = 3,
    PARSE_PRIM_U8 = 4,
    PARSE_PRIM_I16 = 5,
    PARSE_PRIM_U16 = 6,
    PARSE_PRIM_I32 = 7,
    PARSE_PRIM_U32 = 8,
    PARSE_PRIM_LONG = 9,
    PARSE_PRIM_ULONG = 10,
    PARSE_PRIM_LLONG = 11,
    PARSE_PRIM_ULLONG = 12,
    PARSE_PRIM_I64 = 13,
    PARSE_PRIM_U64 = 14,
    PARSE_PRIM_ISIZE = 15,
    PARSE_PRIM_USIZE = 16,
    PARSE_PRIM_F32 = 17,
    PARSE_PRIM_F64 = 18,
};

enum ParseAttrArgs : uint8_t {
    PARSE_ATTR_ANYTHING = 0,
    PARSE_ATTR_MESSAGE = 1,
    PARSE_ATTR_NOTHING = 2,
};

enum ParseScAttrKind : uint8_t {
    PARSE_SC_ATTR_UNKNOWN = 0,
    PARSE_SC_ATTR_CELL = 1,
    PARSE_SC_ATTR_PACKED = 2,
    PARSE_SC_ATTR_FILC_EXTERN = 3,
    PARSE_SC_ATTR_GUARDED_BY = 4,
    PARSE_SC_ATTR_REQUIRES_LOCK = 5,
    PARSE_SC_ATTR_DROP = 6,
    PARSE_SC_ATTR_DROP_PTR = 7,
    PARSE_SC_ATTR_TAGGED_BY = 8,
    PARSE_SC_ATTR_WHEN = 9,
    PARSE_SC_ATTR_COUNTED_BY = 10,
    PARSE_SC_ATTR_SIZED_BY = 11,
};

enum ParseMisplacedAttr : uint8_t {
    PARSE_ATTR_OK = 0,
    PARSE_ATTR_BAD_CELL = 1,
    PARSE_ATTR_BAD_GUARDED_BY = 2,
    PARSE_ATTR_BAD_REQUIRES_LOCK = 3,
    PARSE_ATTR_BAD_FILC_EXTERN = 4,
};

enum ParseTrailingCommaKind : uint8_t {
    PARSE_COMMA_OK = 0,
    PARSE_COMMA_CALL_ARG = 1,
    PARSE_COMMA_PARAM = 2,
};

struct ParseRBracketSplit {
    uint32_t span_offset;
    uint32_t span_len;
    size_t next_half_closed;
    bool advance;
};

struct ParseGrowPlan {
    size_t new_cap;
    size_t bytes;
    bool ok;
};

struct ParsePrimResult {
    enum ParsePrimKind prim;
    bool found;
};

struct ParsePrimFlags {
    uint8_t long_count;
    bool saw_void;
    bool saw_bool;
    bool saw_float;
    bool saw_double;
    bool saw_char;
    bool saw_short;
    bool saw_int;
    bool saw_signed;
    bool saw_unsigned;
};

struct ParseEnumVal {
    int64_t value;
    bool ok;
};

struct ParseFormatResult {
    size_t len;
    bool ok;
};

static bool parse_bytes_eq(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0U; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static size_t parse_u64_digits(uint64_t val) {
    size_t n = 0U;
    uint64_t rest = val;
    do {
        ++n;
        rest /= 10ULL;
    } while (rest != 0ULL);
    return n;
}

/* ---- Cursor & sentinel validation ---- */

bool parse_stream_valid(bool has_data, size_t len, enum ParseTokKind last_kind) {
    return has_data && len > 0U && last_kind == PARSE_TOK_EOF;
}

/* Checked tail check for callers that pass a slice of token kinds directly. */
bool parse_check_stream_tail(const enum ParseTokKind[_Slice] kinds, size_t len) {
    if (len == 0U) return false;
    return kinds[len - 1U] == PARSE_TOK_EOF;
}

/* Clamped token index for sc_peek; returns 0 (== len) when len == 0. */
size_t parse_peek_idx(size_t len, size_t pos) {
    if (len == 0U) return 0U;
    if (pos >= len) return len - 1U;
    return pos;
}

/* Overflow-safe lookahead index for sc_peek_at; returns 0 (== len) when len == 0. */
size_t parse_peek_at_idx(size_t len, size_t pos, size_t offset) {
    if (len == 0U) return 0U;
    if (offset >= len || pos >= len - offset) return len - 1U;
    return pos + offset;
}

/* Overflow-safe cursor advance; stops at len - 1 (the EOF sentinel). */
size_t parse_advance_idx(size_t len, size_t pos) {
    if (len > 0U && pos < len - 1U) return pos + 1U;
    return pos;
}

/* ---- Joined `]]` half-bracket splitting ---- */

struct ParseRBracketSplit parse_split_rbracket(uint32_t span_offset, uint32_t span_len,
                                               uint64_t first_len_val, size_t pos,
                                               size_t half_closed) {
    bool halves = first_len_val < (uint64_t)span_len;
    uint32_t first = halves ? (uint32_t)first_len_val : 0U;
    size_t max_size = (size_t)0 - (size_t)1;
    size_t pos_tag = pos < max_size ? pos + 1U : max_size;
    bool second = half_closed != 0U && half_closed == pos_tag;
    if (second) {
        return (struct ParseRBracketSplit){
            .span_offset = span_offset + first,
            .span_len = span_len - first,
            .next_half_closed = 0U,
            .advance = true,
        };
    }
    return (struct ParseRBracketSplit){
        .span_offset = span_offset,
        .span_len = halves ? first : span_len,
        .next_half_closed = pos_tag,
        .advance = false,
    };
}

/* ---- Overflow-safe scratch capacity doubling without ckd_mul ---- */

struct ParseGrowPlan parse_plan_grow(size_t cur_cap, size_t elem_size, size_t init_cap) {
    struct ParseGrowPlan fail = { .new_cap = 0U, .bytes = 0U, .ok = false };
    if (elem_size == 0U) return fail;
    size_t max_size = (size_t)0 - (size_t)1;
    size_t new_cap = 0U;
    if (cur_cap == 0U) {
        if (init_cap == 0U) return fail;
        new_cap = init_cap;
    } else {
        if (cur_cap > max_size / 2U) return fail;
        new_cap = cur_cap * 2U;
    }
    if (new_cap > max_size / elem_size) return fail;
    return (struct ParseGrowPlan){
        .new_cap = new_cap,
        .bytes = new_cap * elem_size,
        .ok = true,
    };
}

/* ---- Operator & precedence tables ---- */

int32_t parse_binop_prec(enum ParseTokKind k) {
    switch (k) {
        case PARSE_TOK_STAR:
        case PARSE_TOK_SLASH:
        case PARSE_TOK_PERCENT:
            return 10;
        case PARSE_TOK_PLUS:
        case PARSE_TOK_MINUS:
            return 9;
        case PARSE_TOK_LSHIFT:
        case PARSE_TOK_RSHIFT:
            return 8;
        case PARSE_TOK_LT:
        case PARSE_TOK_LT_EQ:
        case PARSE_TOK_GT:
        case PARSE_TOK_GT_EQ:
            return 7;
        case PARSE_TOK_EQEQ:
        case PARSE_TOK_BANG_EQ:
            return 6;
        case PARSE_TOK_AMP:
            return 5;
        case PARSE_TOK_CARET:
            return 4;
        case PARSE_TOK_PIPE:
            return 3;
        case PARSE_TOK_AMPAMP:
            return 2;
        case PARSE_TOK_PIPEPIPE:
            return 1;
        default:
            return 0;
    }
}

bool parse_is_assign_tok(enum ParseTokKind k) {
    switch (k) {
        case PARSE_TOK_EQ:
        case PARSE_TOK_PLUS_EQ:
        case PARSE_TOK_MINUS_EQ:
        case PARSE_TOK_STAR_EQ:
        case PARSE_TOK_SLASH_EQ:
        case PARSE_TOK_PERCENT_EQ:
        case PARSE_TOK_AMP_EQ:
        case PARSE_TOK_PIPE_EQ:
        case PARSE_TOK_CARET_EQ:
        case PARSE_TOK_LSHIFT_EQ:
        case PARSE_TOK_RSHIFT_EQ:
            return true;
        default:
            return false;
    }
}

bool parse_is_unary_prefix_tok(enum ParseTokKind k) {
    switch (k) {
        case PARSE_TOK_MINUS:
        case PARSE_TOK_PLUS:
        case PARSE_TOK_BANG:
        case PARSE_TOK_TILDE:
        case PARSE_TOK_AMP:
        case PARSE_TOK_STAR:
        case PARSE_TOK_PLUSPLUS:
        case PARSE_TOK_MINUSMINUS:
            return true;
        default:
            return false;
    }
}

/* ---- Keyword, identifier, and attribute classifiers ---- */

struct ParsePrimResult parse_builtin_type_name(const uint8_t[_Slice] name) {
    if (parse_bytes_eq(name, "int8_t"))    return (struct ParsePrimResult){ .prim = PARSE_PRIM_I8, .found = true };
    if (parse_bytes_eq(name, "uint8_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_U8, .found = true };
    if (parse_bytes_eq(name, "int16_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_I16, .found = true };
    if (parse_bytes_eq(name, "uint16_t"))  return (struct ParsePrimResult){ .prim = PARSE_PRIM_U16, .found = true };
    if (parse_bytes_eq(name, "int32_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_I32, .found = true };
    if (parse_bytes_eq(name, "uint32_t"))  return (struct ParsePrimResult){ .prim = PARSE_PRIM_U32, .found = true };
    if (parse_bytes_eq(name, "int64_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_I64, .found = true };
    if (parse_bytes_eq(name, "uint64_t"))  return (struct ParsePrimResult){ .prim = PARSE_PRIM_U64, .found = true };
    if (parse_bytes_eq(name, "size_t"))    return (struct ParsePrimResult){ .prim = PARSE_PRIM_USIZE, .found = true };
    if (parse_bytes_eq(name, "ssize_t"))   return (struct ParsePrimResult){ .prim = PARSE_PRIM_ISIZE, .found = true };
    if (parse_bytes_eq(name, "ptrdiff_t")) return (struct ParsePrimResult){ .prim = PARSE_PRIM_ISIZE, .found = true };
    if (parse_bytes_eq(name, "uintptr_t")) return (struct ParsePrimResult){ .prim = PARSE_PRIM_USIZE, .found = true };
    if (parse_bytes_eq(name, "intptr_t"))  return (struct ParsePrimResult){ .prim = PARSE_PRIM_ISIZE, .found = true };
    return (struct ParsePrimResult){ .prim = PARSE_PRIM_VOID, .found = false };
}

bool parse_builtin_typedef_name(const uint8_t[_Slice] name) {
    return parse_bytes_eq(name, "ScMutex") ||
           parse_bytes_eq(name, "ScLockGuard") ||
           parse_bytes_eq(name, "ScJoinHandle") ||
           parse_bytes_eq(name, "ScThreadScope");
}

bool parse_typedef_list_contains(const uint32_t[_Slice] typedefs, size_t count, uint32_t sym) {
    for (size_t i = 0U; i < count; ++i) {
        if (typedefs[i] == sym) return true;
    }
    return false;
}

bool parse_starts_type_tok(enum ParseTokKind k) {
    switch (k) {
        case PARSE_TOK_KW_AUTO:
        case PARSE_TOK_KW_TYPEOF:
        case PARSE_TOK_KW_TYPEOF_UNQUAL:
        case PARSE_TOK_KW_BITINT:
        case PARSE_TOK_KW_ALIGNAS:
        case PARSE_TOK_KW_CONST:
        case PARSE_TOK_KW_CONSTEXPR:
        case PARSE_TOK_KW_VOLATILE:
        case PARSE_TOK_KW_RESTRICT:
        case PARSE_TOK_KW_VOID:
        case PARSE_TOK_KW_BOOL:
        case PARSE_TOK_KW_CHAR:
        case PARSE_TOK_KW_SHORT:
        case PARSE_TOK_KW_INT:
        case PARSE_TOK_KW_LONG:
        case PARSE_TOK_KW_SIGNED:
        case PARSE_TOK_KW_UNSIGNED:
        case PARSE_TOK_KW_FLOAT:
        case PARSE_TOK_KW_DOUBLE:
        case PARSE_TOK_KW_STRUCT:
        case PARSE_TOK_KW_UNION:
        case PARSE_TOK_KW_ENUM:
        case PARSE_TOK_KW_ATOMIC:
            return true;
        default:
            return false;
    }
}

bool parse_starts_string_prefix(const uint8_t[_Slice] prefix) {
    return parse_bytes_eq(prefix, "u8") ||
           parse_bytes_eq(prefix, "u") ||
           parse_bytes_eq(prefix, "U") ||
           parse_bytes_eq(prefix, "L");
}

enum ParseAttrArgs parse_attr_arguments(const uint8_t[_Slice] name) {
    const uint8_t[_Slice] core =
        (name.len > 4U &&
         name[0] == (uint8_t)'_' && name[1] == (uint8_t)'_' &&
         name[name.len - 2U] == (uint8_t)'_' && name[name.len - 1U] == (uint8_t)'_')
            ? name[2U..name.len - 2U]
            : name;
    if (parse_bytes_eq(core, "deprecated") || parse_bytes_eq(core, "nodiscard")) {
        return PARSE_ATTR_MESSAGE;
    }
    if (parse_bytes_eq(core, "maybe_unused") ||
        parse_bytes_eq(core, "noreturn") ||
        parse_bytes_eq(core, "_Noreturn") ||
        parse_bytes_eq(core, "fallthrough") ||
        parse_bytes_eq(core, "unsequenced") ||
        parse_bytes_eq(core, "reproducible")) {
        return PARSE_ATTR_NOTHING;
    }
    return PARSE_ATTR_ANYTHING;
}

enum ParseScAttrKind parse_sc_attr_kind(const uint8_t[_Slice] name) {
    if (parse_bytes_eq(name, "cell"))          return PARSE_SC_ATTR_CELL;
    if (parse_bytes_eq(name, "packed"))        return PARSE_SC_ATTR_PACKED;
    if (parse_bytes_eq(name, "filc_extern"))   return PARSE_SC_ATTR_FILC_EXTERN;
    if (parse_bytes_eq(name, "guarded_by"))    return PARSE_SC_ATTR_GUARDED_BY;
    if (parse_bytes_eq(name, "requires_lock")) return PARSE_SC_ATTR_REQUIRES_LOCK;
    if (parse_bytes_eq(name, "drop"))          return PARSE_SC_ATTR_DROP;
    if (parse_bytes_eq(name, "drop_ptr"))      return PARSE_SC_ATTR_DROP_PTR;
    if (parse_bytes_eq(name, "tagged_by"))     return PARSE_SC_ATTR_TAGGED_BY;
    if (parse_bytes_eq(name, "when"))          return PARSE_SC_ATTR_WHEN;
    if (parse_bytes_eq(name, "counted_by"))    return PARSE_SC_ATTR_COUNTED_BY;
    if (parse_bytes_eq(name, "sized_by"))      return PARSE_SC_ATTR_SIZED_BY;
    return PARSE_SC_ATTR_UNKNOWN;
}

/* ---- Type-specifier resolution & _BitInt(N) bounds ---- */

struct ParsePrimResult parse_resolve_prim(struct ParsePrimFlags f) {
    if (f.saw_void)   return (struct ParsePrimResult){ .prim = PARSE_PRIM_VOID, .found = true };
    if (f.saw_bool)   return (struct ParsePrimResult){ .prim = PARSE_PRIM_BOOL, .found = true };
    if (f.saw_float)  return (struct ParsePrimResult){ .prim = PARSE_PRIM_F32, .found = true };
    if (f.saw_double) return (struct ParsePrimResult){ .prim = PARSE_PRIM_F64, .found = true };
    if (f.saw_char) {
        enum ParsePrimKind p = f.saw_unsigned ? PARSE_PRIM_U8 : (f.saw_signed ? PARSE_PRIM_I8 : PARSE_PRIM_CHAR);
        return (struct ParsePrimResult){ .prim = p, .found = true };
    }
    if (f.saw_short) {
        return (struct ParsePrimResult){ .prim = f.saw_unsigned ? PARSE_PRIM_U16 : PARSE_PRIM_I16, .found = true };
    }
    if (f.long_count >= 2U) {
        return (struct ParsePrimResult){ .prim = f.saw_unsigned ? PARSE_PRIM_ULLONG : PARSE_PRIM_LLONG, .found = true };
    }
    if (f.long_count == 1U) {
        return (struct ParsePrimResult){ .prim = f.saw_unsigned ? PARSE_PRIM_ULONG : PARSE_PRIM_LONG, .found = true };
    }
    if (f.saw_unsigned) return (struct ParsePrimResult){ .prim = PARSE_PRIM_U32, .found = true };
    if (f.saw_int || f.saw_signed) return (struct ParsePrimResult){ .prim = PARSE_PRIM_I32, .found = true };
    return (struct ParsePrimResult){ .prim = PARSE_PRIM_VOID, .found = false };
}

bool parse_bitint_valid(uint64_t width, bool is_unsigned) {
    uint64_t min_bits = is_unsigned ? 1ULL : 2ULL;
    return width >= min_bits && width <= (uint64_t)PARSE_U32_MAX;
}

/* ---- Attribute placement & limit checks ---- */

enum ParseMisplacedAttr parse_check_misplaced_attrs(bool has_cell, bool has_guarded_by,
                                                    uint8_t requires_lock_count, bool has_filc_extern,
                                                    bool allow_cell, bool allow_guarded_by,
                                                    bool allow_requires_lock, bool allow_filc_extern) {
    if (!allow_cell && has_cell) return PARSE_ATTR_BAD_CELL;
    if (!allow_guarded_by && has_guarded_by) return PARSE_ATTR_BAD_GUARDED_BY;
    if (!allow_requires_lock && requires_lock_count > 0U) return PARSE_ATTR_BAD_REQUIRES_LOCK;
    if (!allow_filc_extern && has_filc_extern) return PARSE_ATTR_BAD_FILC_EXTERN;
    return PARSE_ATTR_OK;
}

bool parse_check_lock_limit(uint8_t current_count) {
    return current_count < PARSE_MAX_FUNC_LOCKS;
}

bool parse_lock_list_contains(const uint32_t[_Slice] locks, uint8_t count, uint32_t sym) {
    for (uint8_t k = 0U; k < count; ++k) {
        if (locks[(size_t)k] == sym) return true;
    }
    return false;
}

bool parse_check_lifetime_limit(size_t current_count) {
    return current_count < PARSE_MAX_LIFETIMES;
}

/* ---- Signed-64-bit enum arithmetic without stdckdint ---- */

struct ParseEnumVal parse_enum_literal_val(uint64_t magnitude, bool neg) {
    uint64_t limit = neg ? PARSE_I64_MIN_MAG : PARSE_I64_MAX_U64;
    if (magnitude > limit) {
        return (struct ParseEnumVal){ .value = 0, .ok = false };
    }
    uint64_t bits = neg ? ((uint64_t)0ULL - magnitude) : magnitude;
    return (struct ParseEnumVal){ .value = (int64_t)bits, .ok = true };
}

struct ParseEnumVal parse_enum_diff_val(int64_t lhs, uint64_t lhs_raw, uint8_t lhs_long_count, bool lhs_unsigned,
                                        int64_t rhs, uint64_t rhs_raw, uint8_t rhs_long_count, bool rhs_unsigned) {
    if (lhs_unsigned || rhs_unsigned) {
        return (struct ParseEnumVal){ .value = 0, .ok = false };
    }
    uint64_t lu = (uint64_t)lhs;
    uint64_t ru = (uint64_t)rhs;
    uint64_t du = lu - ru;
    bool overflow = (((lu ^ ru) & (lu ^ du)) & PARSE_I64_MIN_MAG) != 0ULL;
    if (overflow) {
        return (struct ParseEnumVal){ .value = 0, .ok = false };
    }
    int64_t diff = (int64_t)du;
    bool is_int = lhs_long_count == 0U && lhs_raw <= PARSE_I32_MAX_U64 &&
                  rhs_long_count == 0U && rhs_raw <= PARSE_I32_MAX_U64;
    int64_t i32_min = (int64_t)((uint64_t)0ULL - PARSE_I32_MIN_MAG);
    int64_t i32_max = (int64_t)PARSE_I32_MAX_U64;
    if (is_int && (diff < i32_min || diff > i32_max)) {
        return (struct ParseEnumVal){ .value = 0, .ok = false };
    }
    return (struct ParseEnumVal){ .value = diff, .ok = true };
}

struct ParseEnumVal parse_enum_next_val(int64_t val) {
    if ((uint64_t)val == PARSE_I64_MAX_U64) {
        return (struct ParseEnumVal){ .value = (int64_t)PARSE_I64_MIN_MAG, .ok = false };
    }
    uint64_t next_u = (uint64_t)val + 1ULL;
    return (struct ParseEnumVal){ .value = (int64_t)next_u, .ok = true };
}

/* ---- Trailing comma, _Generic, and record-declaration helpers ---- */

enum ParseTrailingCommaKind parse_check_trailing_comma(enum ParseTokKind next_kind, bool is_call_args) {
    if (next_kind != PARSE_TOK_RPAREN) return PARSE_COMMA_OK;
    return is_call_args ? PARSE_COMMA_CALL_ARG : PARSE_COMMA_PARAM;
}

bool parse_generic_bare_init_rejected(bool is_init_list, bool has_cast_type) {
    return is_init_list && !has_cast_type;
}

bool parse_is_local_record_fwd(enum ParseTokKind t0, enum ParseTokKind t1, enum ParseTokKind t2) {
    return (t0 == PARSE_TOK_KW_STRUCT || t0 == PARSE_TOK_KW_UNION) &&
           t1 == PARSE_TOK_IDENT &&
           t2 == PARSE_TOK_SEMI;
}

bool parse_is_top_record_start(enum ParseTokKind t0, enum ParseTokKind t1,
                               enum ParseTokKind t2, enum ParseTokKind t3) {
    return (t0 == PARSE_TOK_KW_STRUCT || t0 == PARSE_TOK_KW_UNION) &&
           t1 == PARSE_TOK_IDENT &&
           (t2 == PARSE_TOK_LBRACE || t2 == PARSE_TOK_SEMI ||
            (t2 == PARSE_TOK_LT && t3 == PARSE_TOK_LIFETIME));
}

bool parse_record_fwd_attrs_ok(bool is_cell, bool is_packed, bool has_tagged_by,
                               bool has_drop_fn, bool has_drop_ptr_fn, size_t lt_count) {
    return !(is_cell || is_packed || has_tagged_by || has_drop_fn || has_drop_ptr_fn || lt_count != 0U);
}

bool parse_is_standalone_enum_start(enum ParseTokKind t0, enum ParseTokKind t1, enum ParseTokKind t2) {
    return t0 == PARSE_TOK_KW_ENUM &&
           t1 == PARSE_TOK_IDENT &&
           (t2 == PARSE_TOK_LBRACE || t2 == PARSE_TOK_COLON);
}

/* ---- Checked local-tag unique-name formatter ---- */

/* Writes `_sc_local_tag_<file_id>_<count>\0` directly into `out`; caller
 * ensures `out.len` is large enough (traps on under-sized slice). */
size_t parse_write_local_tag_exact(uint32_t file_id, size_t count, uint8_t[_Slice] out) {
    const uint8_t[_Slice] prefix = "_sc_local_tag_";
    size_t pos = 0U;
    for (size_t i = 0U; i < prefix.len; ++i) {
        out[pos] = prefix[i];
        ++pos;
    }
    uint8_t d1[10] = {};
    size_t n1 = 0U;
    uint64_t r1 = (uint64_t)file_id;
    do {
        d1[n1] = (uint8_t)('0' + (r1 % 10ULL));
        ++n1;
        r1 /= 10ULL;
    } while (r1 != 0ULL);
    for (size_t i = 0U; i < n1; ++i) {
        out[pos] = d1[n1 - 1U - i];
        ++pos;
    }
    out[pos] = (uint8_t)'_';
    ++pos;
    uint8_t d2[20] = {};
    size_t n2 = 0U;
    uint64_t r2 = (uint64_t)count;
    do {
        d2[n2] = (uint8_t)('0' + (r2 % 10ULL));
        ++n2;
        r2 /= 10ULL;
    } while (r2 != 0ULL);
    for (size_t i = 0U; i < n2; ++i) {
        out[pos] = d2[n2 - 1U - i];
        ++pos;
    }
    out[pos] = 0U;
    return pos;
}

struct ParseFormatResult parse_format_local_tag(uint32_t file_id, size_t count, uint8_t[_Slice] out) {
    size_t need = 14U + parse_u64_digits((uint64_t)file_id) + 1U + parse_u64_digits((uint64_t)count);
    if (out.len <= need) {
        return (struct ParseFormatResult){ .len = 0U, .ok = false };
    }
    size_t written = parse_write_local_tag_exact(file_id, count, out);
    return (struct ParseFormatResult){ .len = written, .ok = true };
}

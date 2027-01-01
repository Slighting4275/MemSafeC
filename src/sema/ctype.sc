/*
 * Pure target-aware C23 scalar conversions, type equality / _Generic
 * compatibility, reference reachability, and expression C-type evaluation.
 *
 * The bootstrap emits this unit with `emit-c --lib`; ctype_host.c owns
 * ScType/ScExpr pointer flattening, field lookups, sc_recursion_enter/leave
 * diagnostics, the verbatim gd3-verified sc_address_calls, and the C API in
 * sema/ctype.h.
 *
 * Stage 0 links src/sema/ctype.c instead, which build/safec23 does not link.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t CT_NONE = 4294967295U;
static constexpr size_t CT_MAX_SEEN_RECORDS = 128U;
static constexpr size_t CT_MAX_MATCH_DEPTH = 512U;

/* Same values as ScOs in common/target.h; ctype_host.c checks that. */
enum CtOs : uint8_t {
    CT_OS_LINUX = 0,
    CT_OS_WINDOWS = 1,
    CT_OS_MACOS = 2,
};

/* Same values as ScCKind in sema/ctype.h; ctype_host.c checks that. */
enum CtKind : uint8_t {
    CT_OTHER = 0,
    CT_INT = 1,
    CT_BOOL = 2,
    CT_FLOAT = 3,
};

/* Same values as ScPrimKind in front/ast.h; ctype_host.c checks that. */
enum CtPrimKind : uint8_t {
    CT_PRIM_VOID = 0,
    CT_PRIM_BOOL = 1,
    CT_PRIM_CHAR = 2,
    CT_PRIM_I8 = 3,
    CT_PRIM_U8 = 4,
    CT_PRIM_I16 = 5,
    CT_PRIM_U16 = 6,
    CT_PRIM_I32 = 7,
    CT_PRIM_U32 = 8,
    CT_PRIM_LONG = 9,
    CT_PRIM_ULONG = 10,
    CT_PRIM_LLONG = 11,
    CT_PRIM_ULLONG = 12,
    CT_PRIM_I64 = 13,
    CT_PRIM_U64 = 14,
    CT_PRIM_ISIZE = 15,
    CT_PRIM_USIZE = 16,
    CT_PRIM_F32 = 17,
    CT_PRIM_F64 = 18,
};

/* Same values as ScTypeKind in sema/type.h; ctype_host.c checks that. */
enum CtTypeKind : uint8_t {
    CT_TY_ERROR = 0,
    CT_TY_PRIM = 1,
    CT_TY_STRUCT = 2,
    CT_TY_ENUM = 3,
    CT_TY_PTR = 4,
    CT_TY_ARRAY = 5,
    CT_TY_SLICE = 6,
    CT_TY_BITINT = 7,
    CT_TY_NULLPTR = 8,
    CT_TY_FUNC = 9,
};

enum CtExprOp : uint8_t {
    CT_EOP_LEAF = 0,
    CT_EOP_CMP_OR_LOGICAL = 1,
    CT_EOP_ARITH_FLOAT = 2,
    CT_EOP_ARITH_INT = 3,
    CT_EOP_SHIFT = 4,
    CT_EOP_UNARY_PROMOTE = 5,
    CT_EOP_TERNARY = 6,
    CT_EOP_ERROR = 7,
};

enum CtValSource : uint8_t {
    CT_VAL_NODE = 0,
    CT_VAL_PRIM = 1,
    CT_VAL_NODE_PRIM = 2,
    CT_VAL_NODE_BITINT_U = 3,
    CT_VAL_ERROR = 4,
};

struct CtTarget {
    uint8_t os;
    uint32_t long_size;
    uint32_t llong_size;
    uint32_t ptr_size;
    bool char_is_signed;
};

struct CtScalar {
    enum CtKind kind;
    uint32_t bits;
    bool is_u;
    bool bit_precise;
};

struct CtMatchRules {
    struct CtTarget target;
    bool use_target;
    bool check_outer_quals;
    bool return_quals;
    bool param_quals;
};

struct CtRefRelation {
    bool copied;
    bool derived;
};

struct CtTypeNode {
    enum CtTypeKind kind;
    enum CtPrimKind prim;
    bool is_const;
    bool is_volatile;
    bool is_restrict;
    uint32_t record_id;
    uint32_t enum_id;
    bool has_enum_info;
    uint32_t bitint_bits;
    bool bitint_is_unsigned;
    uint32_t child;
    bool ptr_is_owned;
    bool ptr_is_nullable;
    bool ptr_is_static_lt;
    bool ptr_is_noescape;
    uint64_t array_len;
    bool slice_is_const_elem;
    bool slice_is_owned;
    uint32_t param_start;
    uint32_t param_count;
    bool func_is_variadic;
    bool func_is_unsafe;
    uint32_t lock_start;
    uint8_t lock_count;
};

struct CtParamNode {
    uint32_t type_idx;
};

struct CtRecordNode {
    uint32_t record_id;
    uint32_t field_start;
    uint32_t field_count;
    bool is_cell;
    bool is_opaque;
};

struct CtFieldNode {
    uint32_t type_idx;
};

struct CtExprNode {
    enum CtExprOp op;
    uint32_t lhs;
    uint32_t rhs;
    enum CtTypeKind ty_kind;
    enum CtPrimKind ty_prim;
    bool has_enum_info;
    enum CtPrimKind enum_underlying;
    uint32_t bitint_bits;
    bool bitint_is_unsigned;
    bool is_bitfield;
    uint8_t bit_width;
};

struct CtValResult {
    enum CtValSource source;
    uint32_t source_node;
    enum CtTypeKind kind;
    enum CtPrimKind prim;
    bool has_enum_info;
    enum CtPrimKind enum_underlying;
    uint32_t bitint_bits;
    bool bitint_is_unsigned;
};

/* Private helper types (never exported in ctype_sc.h). */
struct CtQuals {
    bool is_const;
    bool is_volatile;
    bool is_restrict;
};

struct CtMatchFrame {
    uint32_t a;
    uint32_t b;
    uint32_t next_param;
};

struct CtPartFrame {
    uint32_t rec_idx;
    uint32_t next_field;
};

struct CtSeenRecords {
    uint32_t ids[CT_MAX_SEEN_RECORDS];
    size_t count;
};

bool ct_is_int(struct CtScalar c) {
    return c.kind == CT_INT || c.kind == CT_BOOL;
}

static bool ct_prim_is_unsigned(struct CtTarget target, enum CtPrimKind prim) {
    switch (prim) {
        case CT_PRIM_BOOL:
        case CT_PRIM_U8:
        case CT_PRIM_U16:
        case CT_PRIM_U32:
        case CT_PRIM_ULONG:
        case CT_PRIM_ULLONG:
        case CT_PRIM_U64:
        case CT_PRIM_USIZE:
            return true;
        case CT_PRIM_CHAR:
            return !target.char_is_signed;
        default:
            return false;
    }
}

bool ct_is_unsigned(struct CtTarget target, enum CtTypeKind kind, enum CtPrimKind prim,
                    bool has_enum_info, enum CtPrimKind enum_underlying,
                    bool bitint_is_unsigned) {
    if (kind == CT_TY_BITINT) return bitint_is_unsigned;
    if (kind == CT_TY_ENUM) {
        if (!has_enum_info) return false;
        return ct_prim_is_unsigned(target, enum_underlying);
    }
    if (kind != CT_TY_PRIM) return false;
    return ct_prim_is_unsigned(target, prim);
}

static uint32_t ct_scalar_size_clamp(uint32_t sz) {
    if (sz == 1U || sz == 2U || sz == 4U || sz == 8U) return sz;
    return 8U;
}

static uint32_t ct_prim_scalar_bytes(struct CtTarget target, enum CtPrimKind prim) {
    switch (prim) {
        case CT_PRIM_BOOL:
        case CT_PRIM_CHAR:
        case CT_PRIM_I8:
        case CT_PRIM_U8:
            return 1U;
        case CT_PRIM_I16:
        case CT_PRIM_U16:
            return 2U;
        case CT_PRIM_I32:
        case CT_PRIM_U32:
        case CT_PRIM_F32:
            return 4U;
        case CT_PRIM_LONG:
        case CT_PRIM_ULONG:
            return ct_scalar_size_clamp(target.long_size);
        case CT_PRIM_LLONG:
        case CT_PRIM_ULLONG:
            return ct_scalar_size_clamp(target.llong_size);
        case CT_PRIM_I64:
        case CT_PRIM_U64:
        case CT_PRIM_F64:
            return 8U;
        case CT_PRIM_ISIZE:
        case CT_PRIM_USIZE:
            return ct_scalar_size_clamp(target.ptr_size);
        default:
            return 8U;
    }
}

struct CtScalar ct_of_prim_or_bitint(struct CtTarget target, enum CtTypeKind kind,
                                     enum CtPrimKind prim, bool has_enum_info,
                                     enum CtPrimKind enum_underlying,
                                     uint32_t bitint_bits, bool bitint_is_unsigned) {
    if (kind == CT_TY_PRIM && (prim == CT_PRIM_F32 || prim == CT_PRIM_F64)) {
        return (struct CtScalar){
            .kind = CT_FLOAT,
            .bits = prim == CT_PRIM_F32 ? 32U : 64U,
            .is_u = false,
            .bit_precise = false,
        };
    }
    if (kind == CT_TY_PRIM && prim == CT_PRIM_BOOL) {
        return (struct CtScalar){
            .kind = CT_BOOL,
            .bits = 8U,
            .is_u = true,
            .bit_precise = false,
        };
    }
    if (kind == CT_TY_BITINT) {
        return (struct CtScalar){
            .kind = CT_INT,
            .bits = bitint_bits,
            .is_u = bitint_is_unsigned,
            .bit_precise = true,
        };
    }
    if (kind == CT_TY_ENUM) {
        uint32_t bytes = has_enum_info ? ct_prim_scalar_bytes(target, enum_underlying) : 8U;
        bool is_u = has_enum_info ? ct_prim_is_unsigned(target, enum_underlying) : false;
        return (struct CtScalar){
            .kind = CT_INT,
            .bits = bytes * 8U,
            .is_u = is_u,
            .bit_precise = false,
        };
    }
    if (kind == CT_TY_PRIM && prim != CT_PRIM_F32 && prim != CT_PRIM_F64 && prim != CT_PRIM_VOID) {
        uint32_t bytes = ct_prim_scalar_bytes(target, prim);
        return (struct CtScalar){
            .kind = CT_INT,
            .bits = bytes * 8U,
            .is_u = ct_prim_is_unsigned(target, prim),
            .bit_precise = false,
        };
    }
    return (struct CtScalar){
        .kind = CT_OTHER,
        .bits = 64U,
        .is_u = (kind == CT_TY_PTR),
        .bit_precise = false,
    };
}

struct CtScalar ct_promote(struct CtScalar t) {
    if (!ct_is_int(t)) return t;
    if (t.bits < 32U && !t.bit_precise) {
        return (struct CtScalar){
            .kind = CT_INT,
            .bits = 32U,
            .is_u = false,
            .bit_precise = false,
        };
    }
    t.kind = CT_INT;
    return t;
}

struct CtScalar ct_common(struct CtScalar a, struct CtScalar b) {
    if (!ct_is_int(a) || !ct_is_int(b) || a.bits == 0U || b.bits == 0U) {
        return (struct CtScalar){
            .kind = CT_OTHER,
            .bits = 0U,
            .is_u = false,
            .bit_precise = false,
        };
    }
    a = ct_promote(a);
    b = ct_promote(b);
    if (a.bits == b.bits) {
        return (struct CtScalar){
            .kind = CT_INT,
            .bits = a.bits,
            .is_u = a.is_u || b.is_u,
            .bit_precise = a.bit_precise && b.bit_precise,
        };
    }
    return a.bits > b.bits ? a : b;
}

struct CtScalar ct_common_float(struct CtScalar a, struct CtScalar b) {
    bool af = (a.kind == CT_FLOAT);
    bool bf = (b.kind == CT_FLOAT);
    if ((af && (bf || ct_is_int(b))) || (bf && ct_is_int(a))) {
        bool wide = (af && a.bits == 64U) || (bf && b.bits == 64U);
        return (struct CtScalar){
            .kind = CT_FLOAT,
            .bits = wide ? 64U : 32U,
            .is_u = false,
            .bit_precise = false,
        };
    }
    return (struct CtScalar){
        .kind = CT_OTHER,
        .bits = 0U,
        .is_u = false,
        .bit_precise = false,
    };
}

struct CtScalar ct_bitfield_place_type(struct CtScalar declared, bool is_bitfield, uint8_t bit_width) {
    if (is_bitfield && declared.kind == CT_INT && declared.bits <= 32U &&
        (uint32_t)bit_width < declared.bits) {
        return (struct CtScalar){
            .kind = CT_INT,
            .bits = (uint32_t)bit_width,
            .is_u = declared.is_u,
            .bit_precise = false,
        };
    }
    return declared;
}

enum CtPrimKind ct_generic_primitive(struct CtTarget target, enum CtPrimKind prim) {
    bool int64_is_long = (target.os == (uint8_t)CT_OS_LINUX);
    bool size_is_long = (target.long_size == target.ptr_size);
    switch (prim) {
        case CT_PRIM_I64: return int64_is_long ? CT_PRIM_LONG : CT_PRIM_LLONG;
        case CT_PRIM_U64: return int64_is_long ? CT_PRIM_ULONG : CT_PRIM_ULLONG;
        case CT_PRIM_ISIZE: return size_is_long ? CT_PRIM_LONG : CT_PRIM_LLONG;
        case CT_PRIM_USIZE: return size_is_long ? CT_PRIM_ULONG : CT_PRIM_ULLONG;
        default: return prim;
    }
}

uint64_t ct_integer_rank(struct CtTarget target, enum CtTypeKind kind,
                         enum CtPrimKind prim, struct CtScalar ctype) {
    uint64_t rank = (uint64_t)ctype.bits * 4ULL;
    if (kind == CT_TY_BITINT) return rank;
    switch (ct_generic_primitive(target, prim)) {
        case CT_PRIM_LONG:
        case CT_PRIM_ULONG:
            return rank + 2ULL;
        case CT_PRIM_LLONG:
        case CT_PRIM_ULLONG:
            return rank + 3ULL;
        default:
            return rank + 1ULL;
    }
}

enum CtPrimKind ct_common_arithmetic_prim(struct CtTarget target, enum CtPrimKind prim) {
    switch (ct_generic_primitive(target, prim)) {
        case CT_PRIM_LONG: return CT_PRIM_ULONG;
        case CT_PRIM_LLONG: return CT_PRIM_ULLONG;
        default: return CT_PRIM_U32;
    }
}

bool ct_func_locks_equal(const uint32_t[_Slice] a, const uint32_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        bool found = false;
        for (size_t j = 0; j < b.len; ++j) {
            if (a[i] == b[j]) {
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

static bool ct_quals_equal(struct CtQuals a, struct CtQuals b) {
    return a.is_const == b.is_const && a.is_volatile == b.is_volatile && a.is_restrict == b.is_restrict;
}

static struct CtQuals ct_type_quals(const struct CtTypeNode[_Slice] nodes, uint32_t idx) {
    struct CtQuals q = {};
    if (idx == CT_NONE) return q;
    uint32_t cur = idx;
    for (size_t steps = 0; steps <= nodes.len; ++steps) {
        struct CtTypeNode n = nodes[cur];
        if (n.is_const) q.is_const = true;
        if (n.is_volatile && n.kind != CT_TY_SLICE) q.is_volatile = true;
        if (n.is_restrict) q.is_restrict = true;
        if (n.kind != CT_TY_ARRAY || n.child == CT_NONE) return q;
        cur = n.child;
    }
    return q;
}

static struct CtQuals ct_slice_elem_quals(const struct CtTypeNode[_Slice] nodes, uint32_t idx) {
    struct CtTypeNode s = nodes[idx];
    struct CtQuals q = ct_type_quals(nodes, s.child);
    if (s.slice_is_const_elem) q.is_const = true;
    if (s.is_volatile) q.is_volatile = true;
    return q;
}

bool ct_types_match(struct CtMatchRules rules,
                    const struct CtTypeNode[_Slice] nodes,
                    const struct CtParamNode[_Slice] params,
                    const uint32_t[_Slice] locks,
                    uint32_t a, uint32_t b) {
    struct CtMatchFrame stack[CT_MAX_MATCH_DEPTH] = {};
    size_t stack_len = 0;
    uint32_t cur_a = a;
    uint32_t cur_b = b;
    bool check_quals = rules.check_outer_quals;

    for (;;) {
        bool leaf_done = false;

        if (cur_a == cur_b) {
            leaf_done = true;
        } else if (cur_a == CT_NONE || cur_b == CT_NONE) {
            return false;
        } else {
            struct CtTypeNode na = nodes[cur_a];
            struct CtTypeNode nb = nodes[cur_b];
            if (na.kind == CT_TY_ERROR || nb.kind == CT_TY_ERROR) {
                leaf_done = true;
            } else {
                if (check_quals) {
                    if (!ct_quals_equal(ct_type_quals(nodes, cur_a), ct_type_quals(nodes, cur_b))) {
                        return false;
                    }
                }
                if (na.kind != nb.kind) {
                    if (!rules.use_target) return false;
                    if (nb.kind == CT_TY_ENUM) {
                        struct CtTypeNode tmp = na;
                        na = nb;
                        nb = tmp;
                    }
                    if (!(na.kind == CT_TY_ENUM && nb.kind == CT_TY_PRIM && na.has_enum_info &&
                          ct_generic_primitive(rules.target, na.prim) ==
                              ct_generic_primitive(rules.target, nb.prim))) {
                        return false;
                    }
                    leaf_done = true;
                } else {
                    switch (na.kind) {
                        case CT_TY_ERROR:
                        case CT_TY_NULLPTR:
                            leaf_done = true;
                            break;
                        case CT_TY_PRIM:
                            if (!rules.use_target) {
                                if (na.prim != nb.prim) return false;
                            } else {
                                if (ct_generic_primitive(rules.target, na.prim) !=
                                    ct_generic_primitive(rules.target, nb.prim)) {
                                    return false;
                                }
                            }
                            leaf_done = true;
                            break;
                        case CT_TY_STRUCT:
                            if (na.record_id != nb.record_id) return false;
                            leaf_done = true;
                            break;
                        case CT_TY_ENUM:
                            if (na.enum_id != nb.enum_id) return false;
                            leaf_done = true;
                            break;
                        case CT_TY_BITINT:
                            if (na.bitint_bits != nb.bitint_bits ||
                                na.bitint_is_unsigned != nb.bitint_is_unsigned) {
                                return false;
                            }
                            leaf_done = true;
                            break;
                        case CT_TY_PTR:
                            if (na.ptr_is_owned != nb.ptr_is_owned ||
                                na.ptr_is_nullable != nb.ptr_is_nullable ||
                                na.ptr_is_static_lt != nb.ptr_is_static_lt ||
                                na.ptr_is_noescape != nb.ptr_is_noescape) {
                                return false;
                            }
                            cur_a = na.child;
                            cur_b = nb.child;
                            check_quals = true;
                            break;
                        case CT_TY_ARRAY:
                            if (na.array_len != nb.array_len) return false;
                            cur_a = na.child;
                            cur_b = nb.child;
                            check_quals = false;
                            break;
                        case CT_TY_SLICE:
                            if (na.slice_is_owned != nb.slice_is_owned) return false;
                            if (!ct_quals_equal(ct_slice_elem_quals(nodes, cur_a),
                                                ct_slice_elem_quals(nodes, cur_b))) {
                                return false;
                            }
                            cur_a = na.child;
                            cur_b = nb.child;
                            check_quals = false;
                            break;
                        case CT_TY_FUNC: {
                            if (na.param_count != nb.param_count ||
                                na.func_is_variadic != nb.func_is_variadic ||
                                na.func_is_unsafe != nb.func_is_unsafe) {
                                return false;
                            }
                            size_t a_ls = (size_t)na.lock_start;
                            size_t a_le = a_ls + (size_t)na.lock_count;
                            size_t b_ls = (size_t)nb.lock_start;
                            size_t b_le = b_ls + (size_t)nb.lock_count;
                            if (!ct_func_locks_equal(locks[a_ls..a_le], locks[b_ls..b_le])) {
                                return false;
                            }
                            if (na.param_count > 0U) {
                                if (stack_len >= CT_MAX_MATCH_DEPTH) return false;
                                stack[stack_len] = (struct CtMatchFrame){
                                    .a = cur_a,
                                    .b = cur_b,
                                    .next_param = 0U,
                                };
                                ++stack_len;
                            }
                            bool ret_is_arr = (na.child != CT_NONE && nodes[na.child].kind == CT_TY_ARRAY);
                            cur_a = na.child;
                            cur_b = nb.child;
                            check_quals = rules.return_quals || ret_is_arr;
                            break;
                        }
                        default:
                            return false;
                    }
                }
            }
        }

        if (leaf_done) {
            if (stack_len == 0) return true;
            struct CtMatchFrame top = stack[stack_len - 1];
            struct CtTypeNode fa = nodes[top.a];
            struct CtTypeNode fb = nodes[top.b];
            size_t pa_off = (size_t)fa.param_start + (size_t)top.next_param;
            size_t pb_off = (size_t)fb.param_start + (size_t)top.next_param;
            uint32_t pa = params[pa_off].type_idx;
            uint32_t pb = params[pb_off].type_idx;
            ++top.next_param;
            if (top.next_param >= fa.param_count) {
                --stack_len;
            } else {
                stack[stack_len - 1] = top;
            }
            bool param_is_arr = (pa != CT_NONE && nodes[pa].kind == CT_TY_ARRAY);
            cur_a = pa;
            cur_b = pb;
            check_quals = rules.param_quals || param_is_arr;
        }
    }
}

static uint32_t ct_type_element(const struct CtTypeNode[_Slice] nodes, uint32_t idx) {
    uint32_t cur = idx;
    for (size_t steps = 0; steps <= nodes.len && cur != CT_NONE; ++steps) {
        if (nodes[cur].kind != CT_TY_ARRAY) return cur;
        cur = nodes[cur].child;
    }
    return cur;
}

static bool ct_type_part_is(struct CtSeenRecords *seen,
                            const struct CtTypeNode[_Slice] nodes,
                            const struct CtParamNode[_Slice] params,
                            const uint32_t[_Slice] locks,
                            const struct CtRecordNode[_Slice] records,
                            const struct CtFieldNode[_Slice] fields,
                            uint32_t start_part, uint32_t want) {
    struct CtMatchRules eq_rules = {};
    struct CtPartFrame stack[CT_MAX_SEEN_RECORDS + 1U] = {};
    size_t stack_len = 0;
    uint32_t part = start_part;

    for (;;) {
        bool backtrack = false;

        /* Unwrap arrays and owned pointer/slice indirections (tail-call loop). */
        for (size_t steps = 0; steps <= nodes.len; ++steps) {
            part = ct_type_element(nodes, part);
            if (part == CT_NONE) return true;
            if (ct_types_match(eq_rules, nodes, params, locks, part, want)) return true;
            struct CtTypeNode pn = nodes[part];
            if (pn.kind == CT_TY_PTR && pn.ptr_is_owned && pn.child != CT_NONE) {
                part = pn.child;
                continue;
            }
            if (pn.kind == CT_TY_SLICE && pn.slice_is_owned && pn.child != CT_NONE) {
                part = pn.child;
                continue;
            }
            break;
        }

        struct CtTypeNode pn = nodes[part];
        if (pn.kind == CT_TY_PRIM) {
            if (pn.prim == CT_PRIM_VOID) return true;
            backtrack = true;
        } else if (pn.kind != CT_TY_STRUCT) {
            backtrack = true;
        } else {
            uint32_t rec_idx = pn.record_id;
            if (rec_idx == CT_NONE) {
                backtrack = true;
            } else {
                struct CtRecordNode rec = records[rec_idx];
                if (rec.is_cell || rec.is_opaque) return true;

                bool already_seen = false;
                for (size_t i = 0; i < seen->count; ++i) {
                    if (seen->ids[i] == rec.record_id) {
                        already_seen = true;
                        break;
                    }
                }
                if (already_seen) {
                    backtrack = true;
                } else if (seen->count == CT_MAX_SEEN_RECORDS) {
                    return true;
                } else {
                    seen->ids[seen->count] = rec.record_id;
                    ++seen->count;
                    if (rec.field_count == 0U) {
                        backtrack = true;
                    } else {
                        stack[stack_len] = (struct CtPartFrame){
                            .rec_idx = rec_idx,
                            .next_field = 1U,
                        };
                        ++stack_len;
                        part = fields[(size_t)rec.field_start].type_idx;
                    }
                }
            }
        }

        if (backtrack) {
            bool resumed = false;
            while (stack_len > 0) {
                struct CtPartFrame top = stack[stack_len - 1];
                struct CtRecordNode parent = records[top.rec_idx];
                if (top.next_field < parent.field_count) {
                    size_t fi = (size_t)parent.field_start + (size_t)top.next_field;
                    ++top.next_field;
                    stack[stack_len - 1] = top;
                    part = fields[fi].type_idx;
                    resumed = true;
                    break;
                }
                --stack_len;
            }
            if (!resumed) return false;
        }
    }
}

struct CtRefRelation ct_ref_relation(const struct CtTypeNode[_Slice] nodes,
                                     const struct CtParamNode[_Slice] params,
                                     const uint32_t[_Slice] locks,
                                     const struct CtRecordNode[_Slice] records,
                                     const struct CtFieldNode[_Slice] fields,
                                     uint32_t from, uint32_t to) {
    from = ct_type_element(nodes, from);
    to = ct_type_element(nodes, to);
    if (from == CT_NONE || to == CT_NONE ||
        (nodes[to].kind == CT_TY_PRIM && nodes[to].prim == CT_PRIM_VOID)) {
        return (struct CtRefRelation){ .copied = true, .derived = true };
    }

    struct CtMatchRules eq_rules = {};
    struct CtSeenRecords seen = {};
    if (!ct_types_match(eq_rules, nodes, params, locks, from, to)) {
        return (struct CtRefRelation){
            .copied = false,
            .derived = ct_type_part_is(&seen, nodes, params, locks, records, fields, from, to),
        };
    }

    struct CtRefRelation rel = { .copied = true, .derived = false };
    struct CtTypeNode fn = nodes[from];
    if (fn.kind == CT_TY_STRUCT) {
        if (fn.record_id != CT_NONE) {
            struct CtRecordNode rec = records[fn.record_id];
            for (uint32_t i = 0; i < rec.field_count && !rel.derived; ++i) {
                size_t fi = (size_t)rec.field_start + (size_t)i;
                rel.derived = ct_type_part_is(&seen, nodes, params, locks, records, fields,
                                              fields[fi].type_idx, to);
            }
        }
    } else if ((fn.kind == CT_TY_PTR && fn.ptr_is_owned) ||
               (fn.kind == CT_TY_SLICE && fn.slice_is_owned)) {
        rel.derived = ct_type_part_is(&seen, nodes, params, locks, records, fields, fn.child, to);
    }
    return rel;
}

static struct CtScalar ct_scalar_of_val(struct CtTarget target, struct CtValResult v) {
    return ct_of_prim_or_bitint(target, v.kind, v.prim, v.has_enum_info,
                                v.enum_underlying, v.bitint_bits, v.bitint_is_unsigned);
}

static struct CtValResult ct_val_from_prim(enum CtPrimKind prim) {
    return (struct CtValResult){
        .source = CT_VAL_PRIM,
        .source_node = CT_NONE,
        .kind = CT_TY_PRIM,
        .prim = prim,
        .has_enum_info = false,
        .enum_underlying = CT_PRIM_VOID,
        .bitint_bits = 0U,
        .bitint_is_unsigned = false,
    };
}

static struct CtValResult ct_val_from_node(struct CtExprNode n, uint32_t idx) {
    return (struct CtValResult){
        .source = CT_VAL_NODE,
        .source_node = idx,
        .kind = n.ty_kind,
        .prim = n.ty_prim,
        .has_enum_info = n.has_enum_info,
        .enum_underlying = n.enum_underlying,
        .bitint_bits = n.bitint_bits,
        .bitint_is_unsigned = n.bitint_is_unsigned,
    };
}

static struct CtValResult ct_val_error(void) {
    return (struct CtValResult){
        .source = CT_VAL_ERROR,
        .source_node = CT_NONE,
        .kind = CT_TY_ERROR,
        .prim = CT_PRIM_VOID,
        .has_enum_info = false,
        .enum_underlying = CT_PRIM_VOID,
        .bitint_bits = 0U,
        .bitint_is_unsigned = false,
    };
}

static struct CtValResult ct_promote_operand_val(struct CtTarget target,
                                                 struct CtExprNode node,
                                                 struct CtValResult val) {
    if (val.kind == CT_TY_ENUM && val.has_enum_info) {
        val = ct_val_from_prim(val.enum_underlying);
    }
    struct CtScalar declared = ct_scalar_of_val(target, val);
    struct CtScalar place = ct_bitfield_place_type(declared, node.is_bitfield, node.bit_width);
    if (ct_is_int(place) && !place.bit_precise && place.bits < 32U) {
        return ct_val_from_prim(CT_PRIM_I32);
    }
    return val;
}

static struct CtValResult ct_common_arith_val(struct CtTarget target,
                                              struct CtExprNode lhs_node,
                                              struct CtValResult lhs_val,
                                              struct CtExprNode rhs_node,
                                              struct CtValResult rhs_val,
                                              struct CtValResult fallback,
                                              bool permits_float) {
    struct CtValResult lhs = ct_promote_operand_val(target, lhs_node, lhs_val);
    struct CtValResult rhs = ct_promote_operand_val(target, rhs_node, rhs_val);
    struct CtScalar l = ct_scalar_of_val(target, lhs);
    struct CtScalar r = ct_scalar_of_val(target, rhs);
    if (l.kind == CT_OTHER || r.kind == CT_OTHER) return fallback;

    struct CtScalar floating = ct_common_float(l, r);
    if (floating.kind == CT_FLOAT) {
        return ct_val_from_prim(permits_float && floating.bits == 32U ? CT_PRIM_F32 : CT_PRIM_F64);
    }

    uint64_t r_rank = ct_integer_rank(target, rhs.kind, rhs.prim, r);
    uint64_t l_rank = ct_integer_rank(target, lhs.kind, lhs.prim, l);
    bool right_higher = (r_rank > l_rank);
    struct CtValResult higher = right_higher ? rhs : lhs;
    struct CtScalar high = right_higher ? r : l;
    struct CtScalar common = ct_common(l, r);
    if (!common.is_u || high.is_u) return higher;

    if (higher.kind == CT_TY_BITINT) {
        higher.bitint_is_unsigned = true;
        if (higher.source == CT_VAL_NODE) {
            higher.source = CT_VAL_NODE_BITINT_U;
        }
    } else {
        enum CtPrimKind np = ct_common_arithmetic_prim(target, higher.prim);
        higher.prim = np;
        if (higher.source == CT_VAL_NODE) {
            higher.source = CT_VAL_NODE_PRIM;
        }
    }
    return higher;
}

/*
 * Evaluates a post-order flattened expression DAG (every child index < parent
 * index). Caller supplies `scratch` of length >= `nodes.len`.
 */
struct CtValResult ct_eval_expr_type(struct CtTarget target,
                                     const struct CtExprNode[_Slice] nodes,
                                     uint32_t root,
                                     struct CtValResult[_Slice] scratch) {
    for (size_t i = 0; i < nodes.len; ++i) {
        struct CtExprNode n = nodes[i];
        struct CtValResult fallback = ct_val_from_node(n, (uint32_t)i);
        struct CtValResult out = fallback;

        switch (n.op) {
            case CT_EOP_ERROR:
                out = ct_val_error();
                break;
            case CT_EOP_LEAF:
                out = fallback;
                break;
            case CT_EOP_CMP_OR_LOGICAL:
                out = ct_val_from_prim(CT_PRIM_I32);
                break;
            case CT_EOP_ARITH_FLOAT:
                if ((size_t)n.lhs < i && (size_t)n.rhs < i) {
                    out = ct_common_arith_val(target,
                                              nodes[(size_t)n.lhs], scratch[(size_t)n.lhs],
                                              nodes[(size_t)n.rhs], scratch[(size_t)n.rhs],
                                              fallback, true);
                } else {
                    out = ct_val_error();
                }
                break;
            case CT_EOP_ARITH_INT:
                if ((size_t)n.lhs < i && (size_t)n.rhs < i) {
                    out = ct_common_arith_val(target,
                                              nodes[(size_t)n.lhs], scratch[(size_t)n.lhs],
                                              nodes[(size_t)n.rhs], scratch[(size_t)n.rhs],
                                              fallback, false);
                } else {
                    out = ct_val_error();
                }
                break;
            case CT_EOP_SHIFT:
            case CT_EOP_UNARY_PROMOTE:
                if ((size_t)n.lhs < i) {
                    out = ct_promote_operand_val(target, nodes[(size_t)n.lhs], scratch[(size_t)n.lhs]);
                } else {
                    out = ct_val_error();
                }
                break;
            case CT_EOP_TERNARY:
                if ((size_t)n.lhs < i && (size_t)n.rhs < i) {
                    out = ct_common_arith_val(target,
                                              nodes[(size_t)n.lhs], scratch[(size_t)n.lhs],
                                              nodes[(size_t)n.rhs], scratch[(size_t)n.rhs],
                                              fallback, true);
                } else {
                    out = ct_val_error();
                }
                break;
            default:
                out = fallback;
                break;
        }
        scratch[i] = out;
    }

    return scratch[(size_t)root];
}

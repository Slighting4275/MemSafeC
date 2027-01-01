/*
 * The C API of sema/ctype.h over the Safe C23 type-rule engine in ctype.sc.
 * This host owns ScType/ScExpr pointer flattening, field lookups,
 * sc_recursion_enter/leave diagnostics, and the gd3-verified sc_address_calls,
 * while delegating all scalar conversions, type equality / _Generic
 * compatibility, reference reachability, and expression C-type decisions to
 * ctype.sc.
 *
 * build/safec23 links this file with selfhost/ctype_sc.o. Stage 0 links ctype.c.
 */

#include "sema/ctype.h"
#include "ctype_sc.h" /* Generated from ctype.sc by the bootstrap. */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static_assert((uint8_t)SC_OS_LINUX == 0U &&
              (uint8_t)SC_OS_WINDOWS == 1U &&
              (uint8_t)SC_OS_MACOS == 2U);

static_assert((int)CT_OTHER == SC_C_OTHER &&
              (int)CT_INT == SC_C_INT &&
              (int)CT_BOOL == SC_C_BOOL &&
              (int)CT_FLOAT == SC_C_FLOAT);

static_assert((int)CT_PRIM_VOID == SC_PRIM_VOID);
static_assert((int)CT_PRIM_BOOL == SC_PRIM_BOOL);
static_assert((int)CT_PRIM_CHAR == SC_PRIM_CHAR);
static_assert((int)CT_PRIM_I8 == SC_PRIM_I8);
static_assert((int)CT_PRIM_U8 == SC_PRIM_U8);
static_assert((int)CT_PRIM_I16 == SC_PRIM_I16);
static_assert((int)CT_PRIM_U16 == SC_PRIM_U16);
static_assert((int)CT_PRIM_I32 == SC_PRIM_I32);
static_assert((int)CT_PRIM_U32 == SC_PRIM_U32);
static_assert((int)CT_PRIM_LONG == SC_PRIM_LONG);
static_assert((int)CT_PRIM_ULONG == SC_PRIM_ULONG);
static_assert((int)CT_PRIM_LLONG == SC_PRIM_LLONG);
static_assert((int)CT_PRIM_ULLONG == SC_PRIM_ULLONG);
static_assert((int)CT_PRIM_I64 == SC_PRIM_I64);
static_assert((int)CT_PRIM_U64 == SC_PRIM_U64);
static_assert((int)CT_PRIM_ISIZE == SC_PRIM_ISIZE);
static_assert((int)CT_PRIM_USIZE == SC_PRIM_USIZE);
static_assert((int)CT_PRIM_F32 == SC_PRIM_F32);
static_assert((int)CT_PRIM_F64 == SC_PRIM_F64);

static_assert((int)CT_TY_ERROR == SC_TY_ERROR);
static_assert((int)CT_TY_PRIM == SC_TY_PRIM);
static_assert((int)CT_TY_STRUCT == SC_TY_STRUCT);
static_assert((int)CT_TY_ENUM == SC_TY_ENUM);
static_assert((int)CT_TY_PTR == SC_TY_PTR);
static_assert((int)CT_TY_ARRAY == SC_TY_ARRAY);
static_assert((int)CT_TY_SLICE == SC_TY_SLICE);
static_assert((int)CT_TY_BITINT == SC_TY_BITINT);
static_assert((int)CT_TY_NULLPTR == SC_TY_NULLPTR);
static_assert((int)CT_TY_FUNC == SC_TY_FUNC);

static_assert(sizeof(ScCType) == sizeof(struct CtScalar));
static_assert(offsetof(ScCType, kind) == offsetof(struct CtScalar, kind));
static_assert(offsetof(ScCType, bits) == offsetof(struct CtScalar, bits));
static_assert(offsetof(ScCType, is_u) == offsetof(struct CtScalar, is_u));
static_assert(offsetof(ScCType, bit_precise) == offsetof(struct CtScalar, bit_precise));

static_assert(sizeof(ScRefRelation) == sizeof(struct CtRefRelation));
static_assert(offsetof(ScRefRelation, copied) == offsetof(struct CtRefRelation, copied));
static_assert(offsetof(ScRefRelation, derived) == offsetof(struct CtRefRelation, derived));

static_assert(sizeof(ScSymId) == sizeof(uint32_t));

static constexpr uint32_t CT_HOST_NONE = 4294967295U;
static constexpr size_t CT_STACK_NODES = 64;
static constexpr size_t CT_STACK_PARAMS = 32;
static constexpr size_t CT_STACK_LOCKS = 32;
static constexpr size_t CT_STACK_RECORDS = 32;
static constexpr size_t CT_STACK_FIELDS = 64;
static constexpr size_t CT_STACK_EXPRS = 64;

[[noreturn]] static void sc_ctype_oom(void) {
    fputs("safec23: fatal: out of memory in ctype engine\n", stderr);
    abort();
}

/* Checked expression trees are depth limited. Inspect only the address
 * computation, including calls below arithmetic and conditional indices. */
bool sc_address_calls(const ScExpr *e) {
    while (e) {
        switch (e->kind) {
            case SC_EXPR_CALL: return true;
            case SC_EXPR_TAKE: e = e->take.place; break;
            case SC_EXPR_INIT_LIST:
                for (size_t i = 0; i < e->init_list.count; ++i) {
                    if (sc_address_calls(e->init_list.items[i].value)) return true;
                }
                return false;
            case SC_EXPR_BIT_CAST:
            case SC_EXPR_CAST: e = e->cast.expr; break;
            case SC_EXPR_UNARY: e = e->unary.operand; break;
            case SC_EXPR_MEMBER: e = e->member.base; break;
            case SC_EXPR_SUBSLICE:
                if (sc_address_calls(e->subslice.base) || sc_address_calls(e->subslice.lo)) return true;
                e = e->subslice.hi;
                break;
            case SC_EXPR_INDEX:
                if (sc_address_calls(e->index.index)) return true;
                e = e->index.base;
                break;
            case SC_EXPR_BINARY:
                if (sc_address_calls(e->binary.lhs)) return true;
                e = e->binary.rhs;
                break;
            case SC_EXPR_TERNARY:
                if (sc_address_calls(e->ternary.cond) ||
                    sc_address_calls(e->ternary.then_expr)) return true;
                e = e->ternary.else_expr;
                break;
            case SC_EXPR_INT: case SC_EXPR_FLOAT: case SC_EXPR_BOOL:
            case SC_EXPR_CHAR: case SC_EXPR_STR: case SC_EXPR_NULLPTR:
            case SC_EXPR_IDENT: case SC_EXPR_TYPE_QUERY: case SC_EXPR_SIZEOF_EXPR:
            case SC_EXPR_ARENA_ALLOC: case SC_EXPR_DROP_FREE: case SC_EXPR_GENERIC:
                return false;
        }
    }
    return false;
}

static struct CtTarget ct_from_target(const ScTargetInfo *target) {
    if (target == nullptr) {
        return (struct CtTarget){
            .os = (uint8_t)SC_OS_LINUX,
            .long_size = 8U,
            .llong_size = 8U,
            .ptr_size = 8U,
            .char_is_signed = true,
        };
    }
    return (struct CtTarget){
        .os = (uint8_t)target->os,
        .long_size = target->long_size,
        .llong_size = target->llong_size,
        .ptr_size = target->ptr_size,
        .char_is_signed = target->char_is_signed,
    };
}

static ScCType sc_from_ct_scalar(struct CtScalar s) {
    return (ScCType){
        .kind = (ScCKind)s.kind,
        .bits = s.bits,
        .is_u = s.is_u,
        .bit_precise = s.bit_precise,
    };
}

static struct CtScalar ct_from_sc_scalar(ScCType c) {
    return (struct CtScalar){
        .kind = (enum CtKind)c.kind,
        .bits = c.bits,
        .is_u = c.is_u,
        .bit_precise = c.bit_precise,
    };
}

bool sc_ctype_is_unsigned(const ScTargetInfo *target, const ScType *ty) {
    if (ty == nullptr) return false;
    bool has_enum_info = (ty->kind == SC_TY_ENUM && ty->enum_info != nullptr);
    enum CtPrimKind enum_u = has_enum_info ? (enum CtPrimKind)ty->enum_info->underlying : CT_PRIM_VOID;
    enum CtPrimKind prim = (ty->kind == SC_TY_PRIM) ? (enum CtPrimKind)ty->prim : CT_PRIM_VOID;
    bool bi_u = (ty->kind == SC_TY_BITINT) ? ty->bitint.is_unsigned : false;
    return ct_is_unsigned(ct_from_target(target), (enum CtTypeKind)ty->kind, prim,
                          has_enum_info, enum_u, bi_u);
}

ScCType sc_ctype_of_type(const ScTargetInfo *target, const ScType *ty) {
    if (ty == nullptr) return (ScCType){ SC_C_OTHER, 64, false, false };
    bool has_enum_info = (ty->kind == SC_TY_ENUM && ty->enum_info != nullptr);
    enum CtPrimKind enum_u = has_enum_info ? (enum CtPrimKind)ty->enum_info->underlying : CT_PRIM_VOID;
    enum CtPrimKind prim = (ty->kind == SC_TY_PRIM) ? (enum CtPrimKind)ty->prim : CT_PRIM_VOID;
    uint32_t bi_bits = (ty->kind == SC_TY_BITINT) ? ty->bitint.bits : 0U;
    bool bi_u = (ty->kind == SC_TY_BITINT) ? ty->bitint.is_unsigned : false;
    return sc_from_ct_scalar(ct_of_prim_or_bitint(ct_from_target(target),
                                                  (enum CtTypeKind)ty->kind, prim,
                                                  has_enum_info, enum_u, bi_bits, bi_u));
}

ScCType sc_ctype_promote(ScCType t) {
    return sc_from_ct_scalar(ct_promote(ct_from_sc_scalar(t)));
}

ScCType sc_ctype_common(ScCType a, ScCType b) {
    return sc_from_ct_scalar(ct_common(ct_from_sc_scalar(a), ct_from_sc_scalar(b)));
}

ScCType sc_ctype_common_float(ScCType a, ScCType b) {
    return sc_from_ct_scalar(ct_common_float(ct_from_sc_scalar(a), ct_from_sc_scalar(b)));
}

static const ScStructInfo *sc_member_record(const ScExpr *e) {
    if (e == nullptr || e->kind != SC_EXPR_MEMBER) return nullptr;
    const ScType *bt = e->member.base->ty;
    if (bt != nullptr && e->member.is_arrow && bt->kind == SC_TY_PTR) bt = bt->ptr.inner;
    return bt != nullptr && bt->kind == SC_TY_STRUCT ? bt->record : nullptr;
}

bool sc_expr_packed_member(const ScExpr *e) {
    const ScStructInfo *record = sc_member_record(e);
    return record != nullptr && record->is_packed;
}

const ScStructField *sc_expr_bitfield(const ScExpr *e) {
    const ScStructInfo *record = sc_member_record(e);
    if (record == nullptr) return nullptr;
    for (size_t i = 0; i < record->field_count; ++i) {
        if (record->fields[i].name == e->member.field) {
            return record->fields[i].is_bitfield ? &record->fields[i] : nullptr;
        }
    }
    return nullptr;
}

bool sc_func_locks_equal(const ScSymId *a, uint8_t ac, const ScSymId *b, uint8_t bc) {
    return ct_func_locks_equal((sc_slice_c_uint32_t){ .ptr = a, .len = ac },
                               (sc_slice_c_uint32_t){ .ptr = b, .len = bc });
}

/* ------------------------------------------------------------------------- */
/* Flat arena builders (stack buffer with heap fallback + guaranteed cleanup) */
/* ------------------------------------------------------------------------- */

typedef struct CtTypeFlat {
    struct CtTypeNode stack_nodes[CT_STACK_NODES];
    struct CtTypeNode *nodes;
    size_t node_len, node_cap;

    struct CtParamNode stack_params[CT_STACK_PARAMS];
    struct CtParamNode *params;
    size_t param_len, param_cap;

    uint32_t stack_locks[CT_STACK_LOCKS];
    uint32_t *locks;
    size_t lock_len, lock_cap;

    const ScStructInfo *stack_rec_ptrs[CT_STACK_RECORDS];
    const ScStructInfo **rec_ptrs;
    struct CtRecordNode stack_records[CT_STACK_RECORDS];
    struct CtRecordNode *records;
    size_t rec_len, rec_cap;

    struct CtFieldNode stack_fields[CT_STACK_FIELDS];
    struct CtFieldNode *fields;
    size_t field_len, field_cap;

    const ScEnumInfo *stack_enum_ptrs[CT_STACK_RECORDS];
    const ScEnumInfo **enum_ptrs;
    size_t enum_len, enum_cap;
} CtTypeFlat;

static void ct_flat_init(CtTypeFlat *f) {
    f->nodes = f->stack_nodes;
    f->node_len = 0;
    f->node_cap = CT_STACK_NODES;
    f->params = f->stack_params;
    f->param_len = 0;
    f->param_cap = CT_STACK_PARAMS;
    f->locks = f->stack_locks;
    f->lock_len = 0;
    f->lock_cap = CT_STACK_LOCKS;
    f->rec_ptrs = f->stack_rec_ptrs;
    f->records = f->stack_records;
    f->rec_len = 0;
    f->rec_cap = CT_STACK_RECORDS;
    f->fields = f->stack_fields;
    f->field_len = 0;
    f->field_cap = CT_STACK_FIELDS;
    f->enum_ptrs = f->stack_enum_ptrs;
    f->enum_len = 0;
    f->enum_cap = CT_STACK_RECORDS;
}

static void ct_flat_destroy(CtTypeFlat *f) {
    if (f->nodes != f->stack_nodes) free(f->nodes);
    if (f->params != f->stack_params) free(f->params);
    if (f->locks != f->stack_locks) free(f->locks);
    if (f->rec_ptrs != f->stack_rec_ptrs) free(f->rec_ptrs);
    if (f->records != f->stack_records) free(f->records);
    if (f->fields != f->stack_fields) free(f->fields);
    if (f->enum_ptrs != f->stack_enum_ptrs) free(f->enum_ptrs);
}

static void *ct_grow_buf(void *cur, void *stack_buf, size_t len, size_t *cap,
                         size_t need, size_t elem_size) {
    size_t new_cap = *cap;
    while (new_cap < need) {
        if (new_cap > SIZE_MAX / 2) sc_ctype_oom();
        new_cap *= 2;
    }
    if (new_cap > SIZE_MAX / elem_size) sc_ctype_oom();
    void *next = nullptr;
    if (cur == stack_buf) {
        next = malloc(new_cap * elem_size);
        if (next == nullptr) sc_ctype_oom();
        if (len > 0) memcpy(next, cur, len * elem_size);
    } else {
        next = realloc(cur, new_cap * elem_size);
        if (next == nullptr) sc_ctype_oom();
    }
    *cap = new_cap;
    return next;
}

static uint32_t ct_flat_intern_record(CtTypeFlat *f, const ScStructInfo *rec) {
    if (rec == nullptr) return CT_HOST_NONE;
    for (size_t i = 0; i < f->rec_len; ++i) {
        if (f->rec_ptrs[i] == rec) return (uint32_t)i;
    }
    if (f->rec_len >= (size_t)CT_HOST_NONE) sc_ctype_oom();
    if (f->rec_len == f->rec_cap) {
        size_t old_cap = f->rec_cap;
        f->rec_ptrs = ct_grow_buf(f->rec_ptrs, f->stack_rec_ptrs, f->rec_len, &f->rec_cap,
                                  f->rec_len + 1, sizeof(*f->rec_ptrs));
        size_t rec_cap = old_cap;
        f->records = ct_grow_buf(f->records, f->stack_records, f->rec_len, &rec_cap,
                                 f->rec_len + 1, sizeof(*f->records));
    }
    uint32_t id = (uint32_t)f->rec_len;
    f->rec_ptrs[id] = rec;
    f->records[id] = (struct CtRecordNode){
        .record_id = id,
        .field_start = 0U,
        .field_count = 0U,
        .is_cell = rec->is_cell,
        .is_opaque = (rec->field_count == 0 && rec->completion_order == SIZE_MAX),
    };
    ++f->rec_len;
    return id;
}

static uint32_t ct_flat_intern_enum(CtTypeFlat *f, const ScEnumInfo *ei) {
    if (ei == nullptr) return CT_HOST_NONE;
    for (size_t i = 0; i < f->enum_len; ++i) {
        if (f->enum_ptrs[i] == ei) return (uint32_t)i;
    }
    if (f->enum_len >= (size_t)CT_HOST_NONE) sc_ctype_oom();
    if (f->enum_len == f->enum_cap) {
        f->enum_ptrs = ct_grow_buf(f->enum_ptrs, f->stack_enum_ptrs, f->enum_len, &f->enum_cap,
                                   f->enum_len + 1, sizeof(*f->enum_ptrs));
    }
    uint32_t id = (uint32_t)f->enum_len;
    f->enum_ptrs[id] = ei;
    ++f->enum_len;
    return id;
}

static uint32_t ct_flat_add_type(CtTypeFlat *f, const ScType *ty) {
    if (ty == nullptr) return CT_HOST_NONE;
    if (f->node_len >= (size_t)CT_HOST_NONE) sc_ctype_oom();
    if (f->node_len == f->node_cap) {
        f->nodes = ct_grow_buf(f->nodes, f->stack_nodes, f->node_len, &f->node_cap,
                               f->node_len + 1, sizeof(*f->nodes));
    }
    uint32_t idx = (uint32_t)f->node_len;
    ++f->node_len;

    struct CtTypeNode node = {
        .kind = (enum CtTypeKind)ty->kind,
        .prim = CT_PRIM_VOID,
        .is_const = ty->is_const,
        .is_volatile = ty->is_volatile,
        .is_restrict = ty->is_restrict,
        .record_id = CT_HOST_NONE,
        .enum_id = CT_HOST_NONE,
        .has_enum_info = false,
        .bitint_bits = 0U,
        .bitint_is_unsigned = false,
        .child = CT_HOST_NONE,
        .ptr_is_owned = false,
        .ptr_is_nullable = false,
        .ptr_is_static_lt = false,
        .ptr_is_noescape = false,
        .array_len = 0ULL,
        .slice_is_const_elem = false,
        .slice_is_owned = false,
        .param_start = 0U,
        .param_count = 0U,
        .func_is_variadic = false,
        .func_is_unsafe = false,
        .lock_start = 0U,
        .lock_count = 0U,
    };

    switch (ty->kind) {
        case SC_TY_ERROR:
        case SC_TY_NULLPTR:
            break;
        case SC_TY_PRIM:
            node.prim = (enum CtPrimKind)ty->prim;
            break;
        case SC_TY_STRUCT:
            node.record_id = ct_flat_intern_record(f, ty->record);
            break;
        case SC_TY_ENUM:
            node.enum_id = ct_flat_intern_enum(f, ty->enum_info);
            node.has_enum_info = (ty->enum_info != nullptr);
            node.prim = node.has_enum_info ? (enum CtPrimKind)ty->enum_info->underlying : CT_PRIM_VOID;
            break;
        case SC_TY_BITINT:
            node.bitint_bits = ty->bitint.bits;
            node.bitint_is_unsigned = ty->bitint.is_unsigned;
            break;
        case SC_TY_PTR:
            node.ptr_is_owned = ty->ptr.is_owned;
            node.ptr_is_nullable = ty->ptr.is_nullable;
            node.ptr_is_static_lt = ty->ptr.is_static_lt;
            node.ptr_is_noescape = ty->ptr.is_noescape;
            node.child = ct_flat_add_type(f, ty->ptr.inner);
            break;
        case SC_TY_ARRAY:
            node.array_len = ty->array.len;
            node.child = ct_flat_add_type(f, ty->array.elem);
            break;
        case SC_TY_SLICE:
            node.slice_is_const_elem = ty->slice.is_const_elem;
            node.slice_is_owned = ty->slice.is_owned;
            node.child = ct_flat_add_type(f, ty->slice.elem);
            break;
        case SC_TY_FUNC: {
            node.func_is_variadic = ty->func.is_variadic;
            node.func_is_unsafe = ty->func.is_unsafe;
            node.child = ct_flat_add_type(f, ty->func.ret);

            size_t pc = ty->func.param_count;
            if (pc > (size_t)CT_HOST_NONE || f->param_len > (size_t)CT_HOST_NONE - pc) sc_ctype_oom();
            uint32_t pstart = (uint32_t)f->param_len;
            if (pc > 0) {
                if (f->param_len + pc > f->param_cap) {
                    f->params = ct_grow_buf(f->params, f->stack_params, f->param_len, &f->param_cap,
                                            f->param_len + pc, sizeof(*f->params));
                }
                f->param_len += pc;
                for (size_t i = 0; i < pc; ++i) {
                    f->params[pstart + i].type_idx = CT_HOST_NONE;
                }
                for (size_t i = 0; i < pc; ++i) {
                    uint32_t pt = ct_flat_add_type(f, ty->func.params[i]);
                    f->params[pstart + i].type_idx = pt;
                }
            }
            node.param_start = pstart;
            node.param_count = (uint32_t)pc;

            uint8_t lc = ty->func.requires_lock_count;
            if (f->lock_len > (size_t)CT_HOST_NONE - (size_t)lc) sc_ctype_oom();
            uint32_t lstart = (uint32_t)f->lock_len;
            if (lc > 0) {
                if (f->lock_len + (size_t)lc > f->lock_cap) {
                    f->locks = ct_grow_buf(f->locks, f->stack_locks, f->lock_len, &f->lock_cap,
                                           f->lock_len + (size_t)lc, sizeof(*f->locks));
                }
                for (uint8_t i = 0; i < lc; ++i) {
                    f->locks[lstart + i] = ty->func.requires_locks[i];
                }
                f->lock_len += (size_t)lc;
            }
            node.lock_start = lstart;
            node.lock_count = lc;
            break;
        }
    }

    f->nodes[idx] = node;
    return idx;
}

static void ct_flat_expand_records(CtTypeFlat *f) {
    /* BFS over discovered ScStructInfo records; cycles terminate because
     * ct_flat_intern_record deduplicates by pointer identity. */
    for (size_t ri = 0; ri < f->rec_len; ++ri) {
        const ScStructInfo *rec = f->rec_ptrs[ri];
        size_t fc = rec->field_count;
        if (fc == 0) continue;
        if (fc > (size_t)CT_HOST_NONE || f->field_len > (size_t)CT_HOST_NONE - fc) sc_ctype_oom();
        uint32_t fstart = (uint32_t)f->field_len;
        if (f->field_len + fc > f->field_cap) {
            f->fields = ct_grow_buf(f->fields, f->stack_fields, f->field_len, &f->field_cap,
                                    f->field_len + fc, sizeof(*f->fields));
        }
        f->field_len += fc;
        for (size_t i = 0; i < fc; ++i) {
            f->fields[fstart + i].type_idx = CT_HOST_NONE;
        }
        for (size_t i = 0; i < fc; ++i) {
            uint32_t ft = ct_flat_add_type(f, rec->fields[i].type);
            f->fields[fstart + i].type_idx = ft;
        }
        f->records[ri].field_start = fstart;
        f->records[ri].field_count = (uint32_t)fc;
    }
}

static bool ct_run_types_match(struct CtMatchRules rules, const ScType *a, const ScType *b) {
    if (a == b) return true;
    if (a == nullptr || b == nullptr) return false;
    CtTypeFlat flat;
    ct_flat_init(&flat);
    uint32_t ia = ct_flat_add_type(&flat, a);
    uint32_t ib = ct_flat_add_type(&flat, b);
    bool ok = ct_types_match(
        rules,
        (sc_slice_c_struct_CtTypeNode){ .ptr = flat.nodes, .len = flat.node_len },
        (sc_slice_c_struct_CtParamNode){ .ptr = flat.params, .len = flat.param_len },
        (sc_slice_c_uint32_t){ .ptr = flat.locks, .len = flat.lock_len },
        ia, ib
    );
    ct_flat_destroy(&flat);
    return ok;
}

bool sc_types_equal(const ScType *a, const ScType *b) {
    struct CtMatchRules rules = {
        .target = ct_from_target(nullptr),
        .use_target = false,
        .check_outer_quals = false,
        .return_quals = false,
        .param_quals = false,
    };
    return ct_run_types_match(rules, a, b);
}

bool sc_typedef_types_same(const ScType *a, const ScType *b) {
    struct CtMatchRules rules = {
        .target = ct_from_target(nullptr),
        .use_target = false,
        .check_outer_quals = true,
        .return_quals = true,
        .param_quals = true,
    };
    return ct_run_types_match(rules, a, b);
}

bool sc_ctype_generic_compatible(const ScTargetInfo *target, const ScType *a, const ScType *b) {
    if (a == nullptr || b == nullptr) return a == b;
    /* _Static and _Noescape on the value itself describe where it came from,
     * so a string literal still selects `const char *`. */
    ScType left = *a, right = *b;
    if (left.kind == SC_TY_PTR) left.ptr.is_static_lt = left.ptr.is_noescape = false;
    if (right.kind == SC_TY_PTR) right.ptr.is_static_lt = right.ptr.is_noescape = false;
    struct CtMatchRules rules = {
        .target = ct_from_target(target),
        .use_target = (target != nullptr),
        .check_outer_quals = true,
        .return_quals = true,
        .param_quals = false,
    };
    return ct_run_types_match(rules, &left, &right);
}

ScRefRelation sc_type_ref_relation(const ScType *from, const ScType *to) {
    CtTypeFlat flat;
    ct_flat_init(&flat);
    uint32_t ifrom = ct_flat_add_type(&flat, from);
    uint32_t ito = ct_flat_add_type(&flat, to);
    ct_flat_expand_records(&flat);
    struct CtRefRelation r = ct_ref_relation(
        (sc_slice_c_struct_CtTypeNode){ .ptr = flat.nodes, .len = flat.node_len },
        (sc_slice_c_struct_CtParamNode){ .ptr = flat.params, .len = flat.param_len },
        (sc_slice_c_uint32_t){ .ptr = flat.locks, .len = flat.lock_len },
        (sc_slice_c_struct_CtRecordNode){ .ptr = flat.records, .len = flat.rec_len },
        (sc_slice_c_struct_CtFieldNode){ .ptr = flat.fields, .len = flat.field_len },
        ifrom, ito
    );
    ct_flat_destroy(&flat);
    return (ScRefRelation){ .copied = r.copied, .derived = r.derived };
}

/* ------------------------------------------------------------------------- */
/* Expression flattening (preserving exact recursion_enter/leave diagnostics) */
/* ------------------------------------------------------------------------- */

typedef struct CtExprFlat {
    struct CtExprNode stack_nodes[CT_STACK_EXPRS];
    struct CtExprNode *nodes;
    const ScType *stack_types[CT_STACK_EXPRS];
    const ScType **types;
    size_t len, cap;
} CtExprFlat;

static void ct_eflat_init(CtExprFlat *f) {
    f->nodes = f->stack_nodes;
    f->types = f->stack_types;
    f->len = 0;
    f->cap = CT_STACK_EXPRS;
}

static void ct_eflat_destroy(CtExprFlat *f) {
    if (f->nodes != f->stack_nodes) free(f->nodes);
    if (f->types != f->stack_types) free(f->types);
}

static uint32_t ct_eflat_push(CtExprFlat *f, struct CtExprNode node, const ScType *ty) {
    if (f->len >= (size_t)CT_HOST_NONE) sc_ctype_oom();
    if (f->len == f->cap) {
        size_t old_cap = f->cap;
        f->nodes = ct_grow_buf(f->nodes, f->stack_nodes, f->len, &f->cap,
                               f->len + 1, sizeof(*f->nodes));
        size_t tcap = old_cap;
        f->types = ct_grow_buf(f->types, f->stack_types, f->len, &tcap,
                               f->len + 1, sizeof(*f->types));
    }
    uint32_t idx = (uint32_t)f->len;
    f->nodes[idx] = node;
    f->types[idx] = ty;
    ++f->len;
    return idx;
}

static uint32_t ct_eflat_add_expr(CtExprFlat *f, ScDiagEngine *diag, const ScExpr *expr) {
    if (expr == nullptr || expr->ty == nullptr || !sc_recursion_enter(diag, expr->span)) {
        struct CtExprNode err = {
            .op = CT_EOP_ERROR,
            .lhs = CT_HOST_NONE,
            .rhs = CT_HOST_NONE,
            .ty_kind = CT_TY_ERROR,
            .ty_prim = CT_PRIM_VOID,
            .has_enum_info = false,
            .enum_underlying = CT_PRIM_VOID,
            .bitint_bits = 0U,
            .bitint_is_unsigned = false,
            .is_bitfield = false,
            .bit_width = 0U,
        };
        return ct_eflat_push(f, err, nullptr);
    }

    enum CtExprOp op = CT_EOP_LEAF;
    uint32_t lhs_idx = CT_HOST_NONE;
    uint32_t rhs_idx = CT_HOST_NONE;

    if (expr->kind == SC_EXPR_BINARY) {
        switch (expr->binary.op) {
            case SC_TOK_EQEQ: case SC_TOK_BANG_EQ: case SC_TOK_LT: case SC_TOK_LT_EQ:
            case SC_TOK_GT: case SC_TOK_GT_EQ: case SC_TOK_AMPAMP: case SC_TOK_PIPEPIPE:
                op = CT_EOP_CMP_OR_LOGICAL;
                break;
            case SC_TOK_PLUS: case SC_TOK_MINUS: case SC_TOK_STAR: case SC_TOK_SLASH:
                op = CT_EOP_ARITH_FLOAT;
                lhs_idx = ct_eflat_add_expr(f, diag, expr->binary.lhs);
                rhs_idx = ct_eflat_add_expr(f, diag, expr->binary.rhs);
                break;
            case SC_TOK_PERCENT: case SC_TOK_AMP: case SC_TOK_PIPE: case SC_TOK_CARET:
                op = CT_EOP_ARITH_INT;
                lhs_idx = ct_eflat_add_expr(f, diag, expr->binary.lhs);
                rhs_idx = ct_eflat_add_expr(f, diag, expr->binary.rhs);
                break;
            case SC_TOK_LSHIFT: case SC_TOK_RSHIFT:
                op = CT_EOP_SHIFT;
                lhs_idx = ct_eflat_add_expr(f, diag, expr->binary.lhs);
                break;
            default:
                break;
        }
    } else if (expr->kind == SC_EXPR_UNARY) {
        switch (expr->unary.op) {
            case SC_TOK_BANG:
                op = CT_EOP_CMP_OR_LOGICAL;
                break;
            case SC_TOK_PLUS: case SC_TOK_MINUS: case SC_TOK_TILDE:
                op = CT_EOP_UNARY_PROMOTE;
                lhs_idx = ct_eflat_add_expr(f, diag, expr->unary.operand);
                break;
            default:
                break;
        }
    } else if (expr->kind == SC_EXPR_TERNARY) {
        op = CT_EOP_TERNARY;
        lhs_idx = ct_eflat_add_expr(f, diag, expr->ternary.then_expr);
        rhs_idx = ct_eflat_add_expr(f, diag, expr->ternary.else_expr);
    }

    sc_recursion_leave(diag);

    const ScType *ty = expr->ty;
    const ScStructField *bf = sc_expr_bitfield(expr);
    struct CtExprNode node = {
        .op = op,
        .lhs = lhs_idx,
        .rhs = rhs_idx,
        .ty_kind = (enum CtTypeKind)ty->kind,
        .ty_prim = (ty->kind == SC_TY_PRIM) ? (enum CtPrimKind)ty->prim : CT_PRIM_VOID,
        .has_enum_info = (ty->kind == SC_TY_ENUM && ty->enum_info != nullptr),
        .enum_underlying = (ty->kind == SC_TY_ENUM && ty->enum_info != nullptr)
                               ? (enum CtPrimKind)ty->enum_info->underlying
                               : CT_PRIM_VOID,
        .bitint_bits = (ty->kind == SC_TY_BITINT) ? ty->bitint.bits : 0U,
        .bitint_is_unsigned = (ty->kind == SC_TY_BITINT) ? ty->bitint.is_unsigned : false,
        .is_bitfield = (bf != nullptr),
        .bit_width = (bf != nullptr) ? bf->bit_width : 0U,
    };
    return ct_eflat_push(f, node, ty);
}

ScType sc_ctype_value_type(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *expr) {
    CtExprFlat flat;
    ct_eflat_init(&flat);
    uint32_t root = ct_eflat_add_expr(&flat, diag, expr);

    struct CtValResult stack_scratch[CT_STACK_EXPRS];
    struct CtValResult *scratch = stack_scratch;
    if (flat.len > CT_STACK_EXPRS) {
        if (flat.len > SIZE_MAX / sizeof(*scratch)) sc_ctype_oom();
        scratch = malloc(flat.len * sizeof(*scratch));
        if (scratch == nullptr) sc_ctype_oom();
    }

    struct CtValResult res = ct_eval_expr_type(
        ct_from_target(target),
        (sc_slice_c_struct_CtExprNode){ .ptr = flat.nodes, .len = flat.len },
        root,
        (sc_slice_struct_CtValResult){ .ptr = scratch, .len = flat.len }
    );

    ScType out = { .kind = SC_TY_ERROR };
    switch (res.source) {
        case CT_VAL_NODE:
            if (res.source_node < flat.len && flat.types[res.source_node] != nullptr) {
                out = *flat.types[res.source_node];
            }
            break;
        case CT_VAL_PRIM:
            out = (ScType){ .kind = SC_TY_PRIM, .prim = (ScPrimKind)res.prim };
            break;
        case CT_VAL_NODE_PRIM:
            if (res.source_node < flat.len && flat.types[res.source_node] != nullptr) {
                out = *flat.types[res.source_node];
                out.prim = (ScPrimKind)res.prim;
            }
            break;
        case CT_VAL_NODE_BITINT_U:
            if (res.source_node < flat.len && flat.types[res.source_node] != nullptr) {
                out = *flat.types[res.source_node];
                out.bitint.is_unsigned = true;
            }
            break;
        case CT_VAL_ERROR:
            out = (ScType){ .kind = SC_TY_ERROR };
            break;
    }

    if (scratch != stack_scratch) free(scratch);
    ct_eflat_destroy(&flat);
    return out;
}

ScCType sc_ctype_of_expr(const ScTargetInfo *target, ScDiagEngine *diag, const ScExpr *expr) {
    ScType type = sc_ctype_value_type(target, diag, expr);
    ScCType declared = sc_ctype_of_type(target, &type);
    const ScStructField *field = sc_expr_bitfield(expr);
    return sc_from_ct_scalar(ct_bitfield_place_type(
        ct_from_sc_scalar(declared),
        field != nullptr,
        field != nullptr ? field->bit_width : 0U
    ));
}

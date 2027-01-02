#include "sema/typeck.h"
#include "sema/ast_query.h"
#include "sema/builtins.h"
#include "sema/checks.h"
#include "sema/layout.h"
#include "sema/ctype.h"
#include "sema/exits.h"
#include "typeck_sc.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static_assert((unsigned)SC_C_OTHER == (unsigned)TC_C_OTHER);
static_assert((unsigned)SC_C_INT == (unsigned)TC_C_INT);
static_assert((unsigned)SC_C_BOOL == (unsigned)TC_C_BOOL);
static_assert((unsigned)SC_C_FLOAT == (unsigned)TC_C_FLOAT);

static_assert((unsigned)SC_PRIM_VOID == (unsigned)TC_PRIM_VOID);
static_assert((unsigned)SC_PRIM_BOOL == (unsigned)TC_PRIM_BOOL);
static_assert((unsigned)SC_PRIM_CHAR == (unsigned)TC_PRIM_CHAR);
static_assert((unsigned)SC_PRIM_I8 == (unsigned)TC_PRIM_I8);
static_assert((unsigned)SC_PRIM_U8 == (unsigned)TC_PRIM_U8);
static_assert((unsigned)SC_PRIM_I16 == (unsigned)TC_PRIM_I16);
static_assert((unsigned)SC_PRIM_U16 == (unsigned)TC_PRIM_U16);
static_assert((unsigned)SC_PRIM_I32 == (unsigned)TC_PRIM_I32);
static_assert((unsigned)SC_PRIM_U32 == (unsigned)TC_PRIM_U32);
static_assert((unsigned)SC_PRIM_LONG == (unsigned)TC_PRIM_LONG);
static_assert((unsigned)SC_PRIM_ULONG == (unsigned)TC_PRIM_ULONG);
static_assert((unsigned)SC_PRIM_LLONG == (unsigned)TC_PRIM_LLONG);
static_assert((unsigned)SC_PRIM_ULLONG == (unsigned)TC_PRIM_ULLONG);
static_assert((unsigned)SC_PRIM_I64 == (unsigned)TC_PRIM_I64);
static_assert((unsigned)SC_PRIM_U64 == (unsigned)TC_PRIM_U64);
static_assert((unsigned)SC_PRIM_ISIZE == (unsigned)TC_PRIM_ISIZE);
static_assert((unsigned)SC_PRIM_USIZE == (unsigned)TC_PRIM_USIZE);
static_assert((unsigned)SC_PRIM_F32 == (unsigned)TC_PRIM_F32);
static_assert((unsigned)SC_PRIM_F64 == (unsigned)TC_PRIM_F64);

static_assert((unsigned)SC_TY_ERROR == (unsigned)TC_TY_ERROR);
static_assert((unsigned)SC_TY_PRIM == (unsigned)TC_TY_PRIM);
static_assert((unsigned)SC_TY_STRUCT == (unsigned)TC_TY_STRUCT);
static_assert((unsigned)SC_TY_ENUM == (unsigned)TC_TY_ENUM);
static_assert((unsigned)SC_TY_PTR == (unsigned)TC_TY_PTR);
static_assert((unsigned)SC_TY_ARRAY == (unsigned)TC_TY_ARRAY);
static_assert((unsigned)SC_TY_SLICE == (unsigned)TC_TY_SLICE);
static_assert((unsigned)SC_TY_BITINT == (unsigned)TC_TY_BITINT);
static_assert((unsigned)SC_TY_NULLPTR == (unsigned)TC_TY_NULLPTR);
static_assert((unsigned)SC_TY_FUNC == (unsigned)TC_TY_FUNC);

static_assert(sizeof(size_t) == 8U);
static_assert(SC_SYM_NONE == 0U);
static_assert((uint8_t)TC_TMF_KEEP == 0U && (uint8_t)TC_TMF_DROP_REPEATED == 1U &&
              (uint8_t)TC_TMF_SET_HAS_FORWARD == 2U && (uint8_t)TC_TMF_DROP_AND_FORWARD == 3U);
static_assert((unsigned)SC_TOK_EOF <= UINT16_MAX);

static struct TcQuals tc_quals_from_sc(ScQuals q) {
    return (struct TcQuals){
        .is_const = q.is_const,
        .is_volatile = q.is_volatile,
        .is_restrict = q.is_restrict,
    };
}

static struct TcTypeDesc tc_type_desc(const ScType *t) {
    struct TcTypeDesc d = {};
    if (t == nullptr) {
        d.kind = TC_TY_ERROR;
        return d;
    }
    d.kind = (enum TcTypeKind)t->kind;
    d.prim = t->kind == SC_TY_PRIM ? (enum TcPrimKind)t->prim : TC_PRIM_VOID;
    d.quals = tc_quals_from_sc(sc_type_quals(t));
    if (t->kind == SC_TY_PTR) {
        d.is_owned = t->ptr.is_owned;
        d.is_nullable = t->ptr.is_nullable;
        d.is_noescape = t->ptr.is_noescape;
        d.is_static_lt = t->ptr.is_static_lt;
        if (t->ptr.inner != nullptr) {
            d.has_inner = true;
            d.inner_kind = (enum TcTypeKind)t->ptr.inner->kind;
            d.inner_prim = t->ptr.inner->kind == SC_TY_PRIM ? (enum TcPrimKind)t->ptr.inner->prim : TC_PRIM_VOID;
            d.inner_quals = tc_quals_from_sc(sc_type_quals(t->ptr.inner));
        }
    } else if (t->kind == SC_TY_SLICE) {
        d.is_owned = t->slice.is_owned;
        if (t->slice.elem != nullptr) {
            d.has_inner = true;
            d.inner_kind = (enum TcTypeKind)t->slice.elem->kind;
            d.inner_prim = t->slice.elem->kind == SC_TY_PRIM ? (enum TcPrimKind)t->slice.elem->prim : TC_PRIM_VOID;
            d.inner_quals = tc_quals_from_sc(sc_slice_elem_quals(t));
        }
    } else if (t->kind == SC_TY_ARRAY && t->array.elem != nullptr) {
        ScType elem = *t->array.elem;
        elem.is_const |= t->is_const;
        elem.is_volatile |= t->is_volatile;
        d.has_inner = true;
        d.inner_kind = (enum TcTypeKind)elem.kind;
        d.inner_prim = elem.kind == SC_TY_PRIM ? (enum TcPrimKind)elem.prim : TC_PRIM_VOID;
        d.inner_quals = tc_quals_from_sc(sc_type_quals(&elem));
    }
    return d;
}

static struct TcAssignIn tc_assign_in(const ScType *dst, const ScType *src,
                                      bool ignore_null, bool allow_array_decay) {
    bool inner_eq = false;
    if (allow_array_decay && dst->kind == SC_TY_PTR && src->kind == SC_TY_ARRAY && src->array.elem != nullptr) {
        ScType elem = *src->array.elem;
        elem.is_const |= src->is_const;
        elem.is_volatile |= src->is_volatile;
        inner_eq = dst->ptr.inner != nullptr && sc_types_equal(dst->ptr.inner, &elem);
    } else if (dst->kind == SC_TY_PTR && dst->ptr.inner != nullptr &&
               dst->ptr.inner->kind == SC_TY_FUNC && src->kind == SC_TY_FUNC) {
        inner_eq = sc_types_equal(dst->ptr.inner, src);
    } else if (dst->kind == SC_TY_PTR && src->kind == SC_TY_PTR) {
        inner_eq = sc_types_equal(dst->ptr.inner, src->ptr.inner);
    } else if (dst->kind == SC_TY_SLICE && src->kind == SC_TY_SLICE) {
        inner_eq = sc_types_equal(dst->slice.elem, src->slice.elem);
    }
    bool types_eq = (dst->kind == src->kind) && sc_types_equal(dst, src);
    return (struct TcAssignIn){
        .dst = tc_type_desc(dst),
        .src = tc_type_desc(src),
        .types_equal = types_eq,
        .inner_equal = inner_eq,
        .ignore_null = ignore_null,
        .allow_array_decay = allow_array_decay,
    };
}

static struct TcLvalueNode tc_lvalue_node(const ScExpr *e) {
    struct TcLvalueNode n = {};
    switch (e->kind) {
        case SC_EXPR_IDENT:
            n.kind = TC_LVK_IDENT;
            break;
        case SC_EXPR_MEMBER:
            n.kind = TC_LVK_MEMBER;
            n.member_is_arrow = e->member.is_arrow;
            break;
        case SC_EXPR_INDEX:
            n.kind = TC_LVK_INDEX;
            n.index_base_is_array = e->index.base->ty != nullptr && e->index.base->ty->kind == SC_TY_ARRAY;
            n.index_has_crt_argc = e->index.crt_argc != nullptr;
            n.index_is_cstr_bytes = e->index.cstr_bytes;
            break;
        case SC_EXPR_INIT_LIST:
            n.kind = TC_LVK_INIT_LIST;
            n.init_has_type = e->init_list.type != nullptr;
            break;
        case SC_EXPR_UNARY:
            n.kind = e->unary.op == SC_TOK_STAR ? TC_LVK_DEREF : TC_LVK_OTHER;
            break;
        case SC_EXPR_TERNARY:
            n.kind = TC_LVK_TERNARY;
            break;
        default:
            n.kind = TC_LVK_OTHER;
            break;
    }
    return n;
}

static struct TcTagTok tc_tag_tok_from_sc(const ScToken *x) {
    bool is_float = x->kind == SC_TOK_FLOAT_LIT;
    bool is_int_or_char = x->kind == SC_TOK_INT_LIT || x->kind == SC_TOK_CHAR_LIT;
    return (struct TcTagTok){
        .kind = (uint16_t)x->kind,
        .sym = x->sym,
        .int_val = is_int_or_char ? x->int_val : 0ULL,
        .float_val = is_float ? x->float_val : 0.0,
        .is_float_lit = is_float,
        .is_int_or_char_lit = is_int_or_char,
        .int_is_unsigned = x->int_is_unsigned,
        .int_long_count = x->int_long_count,
        .int_is_decimal = x->int_is_decimal,
        .float_is_f32 = x->float_is_f32,
    };
}

static struct TcScalar tc_scalar_from_ctype(ScCType t) {
    return (struct TcScalar){
        .kind = (enum TcCKind)t.kind,
        .bits = t.bits,
        .is_u = t.is_u,
        .bit_precise = t.bit_precise,
    };
}

static ScCType tc_scalar_to_ctype(struct TcScalar s) {
    return (ScCType){
        .kind = (ScCKind)s.kind,
        .bits = s.bits,
        .is_u = s.is_u,
        .bit_precise = s.bit_precise,
    };
}

static enum TcUnaryOp tc_unaryop_from_tok(ScTokKind op) {
    switch (op) {
        case SC_TOK_PLUS:  return TC_UOP_PLUS;
        case SC_TOK_MINUS: return TC_UOP_MINUS;
        case SC_TOK_TILDE: return TC_UOP_TILDE;
        case SC_TOK_BANG:  return TC_UOP_BANG;
        default:           return TC_UOP_OTHER;
    }
}

static enum TcBinOp tc_binop_from_tok(ScTokKind op) {
    switch (op) {
        case SC_TOK_PLUS:    return TC_BOP_PLUS;
        case SC_TOK_MINUS:   return TC_BOP_MINUS;
        case SC_TOK_STAR:    return TC_BOP_STAR;
        case SC_TOK_SLASH:   return TC_BOP_SLASH;
        case SC_TOK_PERCENT: return TC_BOP_PERCENT;
        case SC_TOK_AMP:     return TC_BOP_AMP;
        case SC_TOK_PIPE:    return TC_BOP_PIPE;
        case SC_TOK_CARET:   return TC_BOP_CARET;
        case SC_TOK_LSHIFT:  return TC_BOP_LSHIFT;
        case SC_TOK_RSHIFT:  return TC_BOP_RSHIFT;
        case SC_TOK_EQEQ:    return TC_BOP_EQEQ;
        case SC_TOK_BANG_EQ: return TC_BOP_BANG_EQ;
        case SC_TOK_LT:      return TC_BOP_LT;
        case SC_TOK_LT_EQ:   return TC_BOP_LT_EQ;
        case SC_TOK_GT:      return TC_BOP_GT;
        case SC_TOK_GT_EQ:   return TC_BOP_GT_EQ;
        case SC_TOK_TILDE:   return TC_BOP_TILDE;
        default:             return TC_BOP_OTHER;
    }
}

typedef struct ScCstrProof {
    uint32_t decl_id;
    bool from_crt;
    const struct ScCstrProof *source;
} ScCstrProof;

typedef struct ScCstrUse {
    const ScCstrProof *proof;
    ScSpan span;
    struct ScCstrUse *next;
} ScCstrUse;

typedef struct ScSymEntry {
    ScSymId name;
    ScSymId orig_name;
    ScSymId emitted_name;
    ScType *type;
    bool is_const;
    uint32_t scope_depth;
    uint32_t tu_id;
    bool is_tu_private;
    uint32_t decl_id;  /* M5c: unique per declaration, indexes ScTypeChecker.decl_mutated */
    const ScCstrProof *cstr_proof;
    ScStmt *local_decl;
    uint64_t int_constant;
    bool has_int_constant;
    uint64_t static_bits; /* Value of an initialized const scalar, for later static initializers. */
    bool has_static_bits;
    bool is_array_param;
    bool is_static_storage;
    bool is_atomic;
    bool is_thread_local;
    ScVrpBinding *vrp_binding;
    ScSymId required_guard;
} ScSymEntry;

typedef struct ScTypedefEntry {
    ScSymId name;
    ScType *type;
} ScTypedefEntry;

typedef struct ScEarlyConstant {
    uint64_t bits;
    bool checked;
    bool known;
} ScEarlyConstant;

typedef struct ScOwnedLifetime {
    uint32_t scope_depth;
    const struct ScOwnedLifetime *prev;
} ScOwnedLifetime;

/* Depth alone cannot distinguish two sibling blocks. Keep paths alive
 * until forward jumps have been resolved at function completion. */
typedef struct ScJumpScope {
    const struct ScJumpScope *parent;
    uint32_t depth;
} ScJumpScope;

typedef struct ScJumpSite {
    const ScJumpScope *scope;
    ScStmt *stmt;
    const ScStmt *arena;
    uint32_t scope_depth;
    ScExitStack exits; /* goto: the cleanup stack at the jump */
    const ScOwnedLifetime *owned_lifetime;
    struct ScJumpSite *next;
} ScJumpSite;

typedef struct ScTemporaryGlue {
    ScDropGlue glue;
    struct ScTemporaryGlue *next;
} ScTemporaryGlue;

typedef struct ScTypeChecker {
    ScSemaContext *ctx;
    const ScTranslationUnit *tu;

    ScSymEntry *syms;
    size_t sym_count;
    size_t global_sym_count;
    size_t sym_cap;
    uint32_t scope_depth;
    uint32_t current_tu_id;

    ScTypedefEntry *typedefs;
    size_t td_count;
    size_t td_cap;
    ScDecl **earlier_decls;
    size_t earlier_decl_count;
    size_t decl_order;
    ScEarlyConstant *earlier_constants;

    ScType *current_ret_type;
    const ScStmt *current_arena;
    ScJumpSite *labels;
    const ScJumpScope *jump_scope;
    ScJumpSite *gotos;
    const ScOwnedLifetime *owned_lifetime;
    ScDecl *function;
    bool in_defer;
    ScExpr *full_expr;
    size_t temporary_count;
    size_t owner_count; /* Temporaries dropped whole, which need no glue of their own. */
    ScTemporaryGlue *temporary_glue;
    size_t call_sequence_count;

    /* Cleanup actions of the scopes entered so far, and where a break and a
     * continue would land (UINT32_MAX outside any loop or switch). */
    ScExitStack exits;
    uint32_t break_depth;
    uint32_t continue_depth;
    uint32_t param_depth;

    /* M5c: provenance of NUL-terminated string arguments to sc_* built-ins */
    uint32_t next_decl_id;
    bool *decl_mutated;
    size_t decl_cap;
    ScCstrUse *cstr_uses;
    bool checking_callee;
    bool unevaluated;
    const ScType *stdout_type;
    const ScType *stderr_type;
    ScSymId initializing_name;
    bool initializing_static;
    bool checking_array_bound;
    ScExpr *crt_argc;
    uint32_t crt_argc_decl, crt_argv_decl;
    const ScExpr *crt_argv_subscript_base;
    const ScExpr *crt_argv_escape;
    const ScExpr *crt_main_reference;
    bool crt_main_uses_argv;
    bool crt_argv_checked;
} ScTypeChecker;

static ScType *sc_make_prim(ScArena *a, ScPrimKind pk, bool is_const) {
    ScType *t = sc_arena_alloc(a, ScType);
    t->kind = SC_TY_PRIM;
    t->is_const = is_const;
    t->prim = pk;
    return t;
}

static ScType *sc_make_ptr(ScArena *a, ScType *inner, bool is_owned, bool is_nullable) {
    ScType *t = sc_arena_alloc(a, ScType);
    t->kind = SC_TY_PTR;
    t->ptr.inner = inner;
    t->ptr.is_owned = is_owned;
    t->ptr.is_nullable = is_nullable;
    return t;
}

static ScType *sc_runtime_type(ScArena *arena, ScStructInfo *record) {
    ScType *t = sc_arena_alloc(arena, ScType);
    t->kind = SC_TY_STRUCT;
    t->record = record;
    return t;
}

/* A pointer that the callee does not keep. */
static ScType *sc_make_lent_ptr(ScArena *arena, ScType *inner) {
    ScType *t = sc_make_ptr(arena, inner, false, false);
    t->ptr.is_noescape = true;
    return t;
}

/* Some type of the row depends on the arguments, so each call has its own. */
static bool sc_builtin_is_generic(const ScBuiltin *row) {
    for (uint8_t i = 0; i < row->sig.param_count; ++i) {
        if (row->sig.params[i] == SC_BT_ANY) return true;
    }
    return false;
}

/* The checker's type for one slot of a built-in row's prototype. */
static ScType *sc_builtin_ctype(ScArena *arena, const ScSemaContext *ctx, ScBuiltinType t) {
    switch (t) {
    case SC_BT_VOID: return ctx->ty_void;
    case SC_BT_BOOL: return ctx->ty_bool;
    case SC_BT_U8: return sc_make_prim(arena, SC_PRIM_U8, false);
    case SC_BT_I32: return ctx->ty_i32;
    case SC_BT_I64: return ctx->ty_i64;
    case SC_BT_U64: return ctx->ty_u64;
    case SC_BT_USIZE: return ctx->ty_usize;
    case SC_BT_F64: return ctx->ty_f64;
    case SC_BT_U8_PTR: return sc_make_ptr(arena, sc_make_prim(arena, SC_PRIM_U8, false), false, false);
    case SC_BT_CU8_PTR: return sc_make_ptr(arena, sc_make_prim(arena, SC_PRIM_U8, true), false, false);
    case SC_BT_CSTR: return sc_make_ptr(arena, sc_make_prim(arena, SC_PRIM_CHAR, true), false, false);
    case SC_BT_MUTEX_PTR: return sc_make_ptr(arena, sc_runtime_type(arena, ctx->mutex_record), false, false);
    case SC_BT_GUARD: return sc_runtime_type(arena, ctx->lock_guard_record);
    case SC_BT_GUARD_PTR: return sc_make_lent_ptr(arena, sc_runtime_type(arena, ctx->lock_guard_record));
    case SC_BT_HANDLE: return sc_runtime_type(arena, ctx->join_handle_record);
    case SC_BT_HANDLE_PTR: return sc_make_ptr(arena, sc_runtime_type(arena, ctx->join_handle_record), false, false);
    case SC_BT_SCOPE: return sc_runtime_type(arena, ctx->thread_scope_record);
    case SC_BT_SCOPE_PTR: return sc_make_lent_ptr(arena, sc_runtime_type(arena, ctx->thread_scope_record));
    case SC_BT_ANY: break;
    }
    abort(); /* a call of such a row has its own type */
}

/* A qualifier on an array is one on its elements too (C 6.7.4.1p10), which
 * is where a write through an index looks for it. */
static ScType *sc_clone_with_const(ScArena *a, const ScType *t, bool is_const) {
    ScType *c = sc_arena_alloc(a, ScType);
    *c = *t;
    c->is_const = is_const;
    ScType *at = c;
    while (at->kind == SC_TY_ARRAY && at->array.elem != nullptr) {
        ScType *elem = sc_arena_alloc(a, ScType);
        *elem = *at->array.elem;
        elem->is_const = is_const;
        at->array.elem = elem;
        at = elem;
    }
    return c;
}

static ScType *sc_with_volatile(ScArena *a, const ScType *t, bool is_volatile) {
    ScType *c = sc_arena_alloc(a, ScType);
    *c = *t;
    c->is_volatile = is_volatile;
    ScType *at = c;
    while (at->kind == SC_TY_ARRAY && at->array.elem != nullptr) {
        ScType *elem = sc_arena_alloc(a, ScType);
        *elem = *at->array.elem;
        elem->is_volatile = is_volatile;
        at->array.elem = elem;
        at = elem;
    }
    return c;
}

static ScType *sc_qualify_volatile(ScArena *a, ScType *type) {
    return type == nullptr || type->is_volatile ? type : sc_with_volatile(a, type, true);
}

/* The type of a value: qualifiers belong to the object it was read from. A
 * slice's `volatile` describes its elements, so it stays. */
static ScType *sc_unqualified(ScArena *a, ScType *t) {
    bool drop_volatile = t->is_volatile && t->kind != SC_TY_SLICE;
    if (!t->is_const && !drop_volatile && !t->is_restrict) return t;
    ScType *plain = sc_clone_with_const(a, t, false);
    if (drop_volatile) plain = sc_with_volatile(a, plain, false);
    plain->is_restrict = false;
    return plain;
}

static ScSymEntry *sc_push_sym(ScTypeChecker *tc, ScSymId name, ScType *type, bool is_const) {
    if (tc->sym_count >= tc->sym_cap) {
        struct TcGrowPlan g = tc_plan_grow(tc->sym_count, tc->sym_cap, 64U, sizeof(ScSymEntry));
        if (!g.ok) abort();
        ScSymEntry *ns = realloc(tc->syms, g.bytes);
        if (ns == nullptr) abort();
        tc->syms = ns;
        tc->sym_cap = g.new_cap;
    }
    tc->syms[tc->sym_count++] = (ScSymEntry){
        .name = name,
        .type = type,
        .is_const = is_const,
        .scope_depth = tc->scope_depth,
        .decl_id = tc->next_decl_id,
    };
    if (tc->next_decl_id >= tc->decl_cap) {
        struct TcGrowPlan g = tc_plan_grow(tc->next_decl_id, tc->decl_cap, 256U, sizeof(bool));
        if (!g.ok) abort();
        bool *nm = realloc(tc->decl_mutated, g.bytes);
        if (nm == nullptr) abort();
        memset(nm + tc->decl_cap, 0, (g.new_cap - tc->decl_cap) * sizeof(bool));
        tc->decl_mutated = nm;
        tc->decl_cap = g.new_cap;
    }
    tc->next_decl_id++;
    return &tc->syms[tc->sym_count - 1];
}

static ScVrpBinding *sc_record_vrp_binding(ScTypeChecker *tc, const ScType *type) {
    if (type == nullptr || (type->kind != SC_TY_SLICE &&
        !(type->kind == SC_TY_PRIM && (sc_type_is_integer(type) || type->prim == SC_PRIM_BOOL ||
                                      type->prim == SC_PRIM_F32 || type->prim == SC_PRIM_F64)))) {
        return nullptr;
    }
    ScVrpBinding *binding = sc_arena_alloc(tc->ctx->arena, ScVrpBinding);
    *binding = (ScVrpBinding){ .type = type, .id = tc->function->func.vrp_binding_count++,
                               .next = tc->function->func.vrp_bindings };
    tc->function->func.vrp_bindings = binding;
    tc->syms[tc->sym_count - 1].vrp_binding = binding;
    return binding;
}

static const ScSymEntry *sc_lookup_sym_scoped(const ScTypeChecker *tc, ScSymId name);

/* M5c: an identifier place is reassigned or has its address taken. */
static void sc_mark_mutated(ScTypeChecker *tc, const ScExpr *place, bool address_taken) {
    if (place == nullptr || tc->unevaluated) return;
    const ScExpr *object = place;
    if (place->kind == SC_EXPR_MEMBER && !place->member.is_arrow && place->member.base->ty != nullptr &&
        place->member.base->ty->kind == SC_TY_SLICE) {
        object = place->member.base;
    }
    ScVrpBinding *binding = object->vrp_binding;
    if (binding != nullptr) {
        if (address_taken) binding->address_taken = true;
        else if (tc->in_defer) binding->written_in_defer = true;
    }
    if (place->kind != SC_EXPR_IDENT) return;
    const ScSymEntry *sym = sc_lookup_sym_scoped(tc, place->ident);
    if (sym != nullptr) {
        tc->decl_mutated[sym->decl_id] = true;
    }
}

static void sc_pop_scope(ScTypeChecker *tc) {
    sc_exits_pop(&tc->exits, tc->scope_depth);
    while (tc->owned_lifetime != nullptr && tc->owned_lifetime->scope_depth == tc->scope_depth) {
        tc->owned_lifetime = tc->owned_lifetime->prev;
    }
    while (tc->sym_count > 0 && tc->syms[tc->sym_count - 1].scope_depth == tc->scope_depth) {
        tc->sym_count--;
    }
    if (tc->scope_depth > 0) {
        tc->scope_depth--;
    }
}

static const ScSymEntry *sc_lookup_sym(const ScTypeChecker *tc, ScSymId name) {
    for (size_t i = tc->sym_count; i > 0; --i) {
        if (tc->syms[i - 1].name == name ||
            (tc->syms[i - 1].local_decl && tc->syms[i - 1].local_decl->var.name == name)) {
            return &tc->syms[i - 1];
        }
    }
    return nullptr;
}

static bool sc_tu_allows_filc_extern(const ScTranslationUnit *tu, uint32_t tu_id, const char *name) {
    if (tu == nullptr || tu->tu_filc_externs == nullptr || tu_id >= tu->tu_count || name == nullptr) {
        return false;
    }
    const ScTuFilcExtern *allow = &tu->tu_filc_externs[tu_id];
    for (size_t i = 0; i < allow->count; ++i) {
        if (allow->symbols[i] != nullptr && strcmp(allow->symbols[i], name) == 0) {
            return true;
        }
    }
    return false;
}

/* TU-aware symbol resolution: locals shadow TU-private statics of the current
 * TU, which in turn shadow non-static external/builtin symbols. A static symbol
 * from another TU is never visible. */
static const ScSymEntry *sc_lookup_sym_scoped(const ScTypeChecker *tc, ScSymId name) {
    size_t n = tc->sym_count;
    if (n == 0U) return nullptr;
    struct TcSymKey stack[128];
    struct TcSymKey *keys = n <= 128U ? stack : malloc(n * sizeof(*keys));
    if (keys == nullptr) abort();
    for (size_t i = 0U; i < n; ++i) {
        const ScSymEntry *e = &tc->syms[i];
        keys[i] = (struct TcSymKey){
            .name = e->name,
            .orig_name = e->orig_name,
            .local_decl_name = e->local_decl != nullptr ? e->local_decl->var.name : 0U,
            .scope_depth = e->scope_depth,
            .tu_id = e->tu_id,
            .is_tu_private = e->is_tu_private,
            .has_local_decl = e->local_decl != nullptr,
        };
    }
    size_t idx = tc_lookup_sym_scoped((sc_slice_c_struct_TcSymKey){ .ptr = keys, .len = n },
                                      name, tc->current_tu_id);
    if (keys != stack) free(keys);
    return idx == SIZE_MAX ? nullptr : &tc->syms[idx];
}

static ScSymId sc_mangle_tu_sym(ScSemaContext *ctx, const ScTranslationUnit *tu, const ScDecl *d) {
    ScInterner *intern = ctx->intern;
    ScSymId name = d->name;
    uint32_t tu_id = d->tu_id;
    const char *raw = sc_intern_str(intern, name);
    size_t raw_len = sc_intern_len(intern, name);
    if (tu->module_ids) {
        const char *module = tu->module_ids[tu_id];
        size_t length = strlen(module);
        struct TcLenPlan lp = tc_mangle_mod_len(length, raw_len);
        if (!lp.ok) abort();
        uint8_t *buf = malloc(lp.len + 1U);
        if (buf == nullptr) abort();
        size_t written = tc_format_mangle_mod(
            (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)module, .len = length },
            (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)raw, .len = raw_len },
            (sc_slice_uint8_t){ .ptr = buf, .len = lp.len });
        buf[written] = '\0';
        ScSymId id = sc_intern_n(intern, (const char *)buf, written);
        free(buf);
        if (id < tu->source_identifier_capacity && tu->source_identifiers[id]) {
            sc_diag_error(ctx->diag, "SC0016", d->span, "private module symbol collides with a source identifier");
        }
        return id;
    }
    struct TcLenPlan lp = tc_mangle_tu_len(tu_id, raw_len);
    if (!lp.ok) abort();
    uint8_t stack_buf[256];
    uint8_t *buf = lp.len < sizeof(stack_buf) ? stack_buf : malloc(lp.len + 1U);
    if (buf == nullptr) abort();
    size_t written = tc_format_mangle_tu(
        tu_id,
        (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)raw, .len = raw_len },
        (sc_slice_uint8_t){ .ptr = buf, .len = lp.len });
    buf[written] = '\0';
    ScSymId id = sc_intern_n(intern, (const char *)buf, written);
    if (buf != stack_buf) free(buf);
    return id;
}

/* ---- Drop glue (ADR 0001) -------------------------------------------------
 * The type checker builds every compiler-generated drop as AST, once: the
 * drop an exit plan runs for one variable, and the body of each struct type's
 * glue function. Backend A emits it as C; native code lowers it. Native code
 * has no free (SPEC Q5, ADR 0001 decision 7), so it gets a second build with
 * the destructor calls alone, and nothing for types that reach no destructor. */

static ScExpr *sc_glue_new_expr(ScTypeChecker *tc, ScExprKind kind, ScType *ty, ScSpan span) {
    ScExpr *e = sc_arena_alloc(tc->ctx->arena, ScExpr);
    *e = (ScExpr){ .kind = kind, .span = span, .ty = ty };
    return e;
}

static ScExpr *sc_glue_ident(ScTypeChecker *tc, ScSymId name, ScType *ty, ScSpan span) {
    ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_IDENT, ty, span);
    e->ident = name;
    return e;
}

static ScExpr *sc_glue_address_of(ScTypeChecker *tc, ScExpr *place) {
    ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_UNARY, sc_make_ptr(tc->ctx->arena, place->ty, false, false), place->span);
    e->unary = (typeof(e->unary)){ .op = SC_TOK_AMP, .operand = place };
    return e;
}

static ScExpr *sc_glue_member(ScTypeChecker *tc, ScExpr *base, const char *field, ScType *ty) {
    ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_MEMBER, ty, base->span);
    e->member = (typeof(e->member)){ .base = base, .field = sc_intern(tc->ctx->intern, field) };
    return e;
}

static ScExpr *sc_glue_binary(ScTypeChecker *tc, ScTokKind op, ScExpr *lhs, ScExpr *rhs, ScType *ty) {
    ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_BINARY, ty, lhs->span);
    e->binary = (typeof(e->binary)){ .op = op, .lhs = lhs, .rhs = rhs };
    return e;
}

static ScExpr *sc_glue_int(ScTypeChecker *tc, int64_t value, ScType *ty, ScSpan span) {
    ScExpr *e = sc_glue_new_expr(tc, SC_EXPR_INT, ty, span);
    e->int_lit = (typeof(e->int_lit)){ .val = (uint64_t)value, .is_unsigned = sc_type_is_unsigned_int(ty) };
    return e;
}

static ScExpr *sc_glue_not_null(ScTypeChecker *tc, ScExpr *pointer) {
    return sc_glue_binary(tc, SC_TOK_BANG_EQ, pointer,
                          sc_glue_new_expr(tc, SC_EXPR_NULLPTR, tc->ctx->ty_nullptr, pointer->span), tc->ctx->ty_bool);
}

static ScExpr *sc_glue_call(ScTypeChecker *tc, ScSymId fn, ScType *fn_type, ScExpr *arg) {
    ScExpr **args = sc_arena_alloc_array(tc->ctx->arena, ScExpr *, 1);
    args[0] = arg;
    ScExpr *call = sc_glue_new_expr(tc, SC_EXPR_CALL, fn_type->func.ret, arg->span);
    call->call = (typeof(call->call)){ .callee = sc_glue_ident(tc, fn, fn_type, arg->span), .args = args, .arg_count = 1 };
    return call;
}

/* `place` seen as a plain pointer: what drop glue passes to a destructor or to
 * other glue. An owned argument would read as a move, which Backend A writes
 * as _Take(place), nulling the pointer before the free that follows. */
static ScExpr *sc_glue_borrow(ScTypeChecker *tc, ScExpr *place) {
    if (place->ty->kind != SC_TY_PTR || !place->ty->ptr.is_owned) return place;
    ScExpr *view = sc_arena_alloc(tc->ctx->arena, ScExpr);
    *view = *place;
    view->ty = sc_make_ptr(tc->ctx->arena, place->ty->ptr.inner, false, place->ty->ptr.is_nullable);
    return view;
}

/* `fn(arg)` for a custom destructor, or nullptr when `fn` names no function. */
static ScExpr *sc_glue_destructor_call(ScTypeChecker *tc, ScSymId fn, ScExpr *arg) {
    const ScSymEntry *fn_sym = sc_lookup_sym(tc, fn);
    if (fn_sym == nullptr || fn_sym->type->kind != SC_TY_FUNC) return nullptr;
    if (!fn_sym->type->func.has_body || fn_sym->type->func.is_unsafe) {
        sc_diag_error(tc->ctx->diag, "SC0226", arg->span, "a custom destructor must be a checked Safe C23 function");
        return nullptr;
    }
    if (fn_sym->type->func.requires_lock_count > 0) {
        /* The calls are the compiler's, at places where no one took the lock. */
        sc_diag_error(tc->ctx->diag, "SC0703", arg->span,
                      "a custom destructor cannot require a lock; take the lock inside it");
        return nullptr;
    }
    return sc_glue_call(tc, fn, fn_sym->type, arg);
}

static ScType *sc_glue_record_type(ScTypeChecker *tc, const ScStructInfo *record) {
    ScType *t = sc_arena_alloc(tc->ctx->arena, ScType);
    t->kind = SC_TY_STRUCT;
    t->record = (ScStructInfo *)record;
    return t;
}

/* `void glue_name(struct T *)` */
static ScType *sc_glue_fn_type(ScTypeChecker *tc, const ScStructInfo *record) {
    ScType *ft = sc_arena_alloc(tc->ctx->arena, ScType);
    ft->kind = SC_TY_FUNC;
    ft->func.ret = tc->ctx->ty_void;
    ft->func.param_count = 1;
    ft->func.params = sc_arena_alloc_array(tc->ctx->arena, ScType *, 1);
    ft->func.params[0] = sc_make_ptr(tc->ctx->arena, sc_glue_record_type(tc, record), false, false);
    return ft;
}

static ScStmt *sc_glue_new_stmt(ScTypeChecker *tc, ScStmtKind kind, ScSpan span) {
    ScStmt *s = sc_arena_alloc(tc->ctx->arena, ScStmt);
    s->kind = kind;
    s->span = span;
    return s;
}

static ScStmt *sc_glue_expr_stmt(ScTypeChecker *tc, ScExpr *e) {
    if (e == nullptr) return nullptr;
    ScStmt *s = sc_glue_new_stmt(tc, SC_STMT_EXPR, e->span);
    s->expr.expr = e;
    return s;
}

static ScStmt *sc_glue_block(ScTypeChecker *tc, ScStmt **stmts, size_t count, ScSpan span) {
    ScStmt *s = sc_glue_new_stmt(tc, SC_STMT_BLOCK, span);
    s->block.stmts = sc_arena_alloc_array(tc->ctx->arena, ScStmt *, count > 0 ? count : 1);
    for (size_t i = 0; i < count; ++i) s->block.stmts[i] = stmts[i];
    s->block.count = count;
    s->block.is_unsafe = true;
    return s;
}

static ScStmt *sc_glue_if(ScTypeChecker *tc, ScExpr *cond, ScStmt *then_br) {
    ScStmt *s = sc_glue_new_stmt(tc, SC_STMT_IF, cond->span);
    s->if_s.cond = cond;
    s->if_s.then_br = then_br;
    return s;
}

bool sc_type_reaches_destructor(const ScType *t) {
    if (t->kind == SC_TY_ARRAY) {
        return sc_type_needs_drop(t) && sc_type_reaches_destructor(t->array.elem);
    }
    if (t->kind == SC_TY_STRUCT) {
        const ScStructInfo *r = t->record;
        return r->drop_fn != SC_SYM_NONE || r->drop_ptr_fn != SC_SYM_NONE ||
               (sc_struct_has_glue(r) && r->reaches_destructor);
    }
    if (t->kind == SC_TY_PTR && t->ptr.is_owned && t->ptr.inner->kind == SC_TY_STRUCT) {
        return sc_type_reaches_destructor(t->ptr.inner);
    }
    if (t->kind == SC_TY_SLICE && t->slice.is_owned) return sc_type_reaches_destructor(t->slice.elem);
    return false;
}

/* Settle reaches_destructor for every struct. Iterating to a fixpoint handles
 * recursive types: a cycle reaches a destructor when any type on it does. */
static void sc_glue_settle_destructors(ScSemaContext *ctx) {
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < ctx->struct_count; ++i) {
            ScStructInfo *r = ctx->structs[i];
            if (r->reaches_destructor || !sc_struct_has_glue(r)) continue;
            for (size_t f = 0; f < r->field_count; ++f) {
                if (sc_type_is_owned(r->fields[f].type) && sc_type_reaches_destructor(r->fields[f].type)) {
                    r->reaches_destructor = changed = true;
                    break;
                }
            }
        }
    }
}

/* Mark every struct type whose glue function a drop of `t` runs, directly or
 * through the glue of another. A custom destructor stops the walk. */
static void sc_glue_mark(ScTypeChecker *tc, const ScType *t) {
    if (t->kind == SC_TY_ARRAY) {
        sc_glue_mark(tc, t->array.elem);
    } else if (t->kind == SC_TY_PTR && t->ptr.is_owned) {
        sc_glue_mark(tc, t->ptr.inner);
    } else if (t->kind == SC_TY_SLICE && t->slice.is_owned) {
        sc_glue_mark(tc, t->slice.elem);
    } else if (t->kind == SC_TY_STRUCT && sc_struct_has_glue(t->record) && !t->record->needs_glue) {
        ScStructInfo *r = t->record;
        r->needs_glue = true;
        /* Sized to the tag: a fixed buffer would cut long tags short and give
         * two types the same glue function. */
        static constexpr char prefix[] = "_sc_drop_struct_";
        const char *tag = sc_intern_str(tc->ctx->intern, r->name);
        size_t tag_len = strlen(tag);
        char *name = sc_arena_alloc_array(tc->ctx->arena, char, sizeof prefix - 1 + tag_len);
        memcpy(name, prefix, sizeof prefix - 1);
        memcpy(name + sizeof prefix - 1, tag, tag_len);
        r->glue_name = sc_intern_n(tc->ctx->intern, name, sizeof prefix - 1 + tag_len);
        for (size_t f = 0; f < r->field_count; ++f) sc_glue_mark(tc, r->fields[f].type);
    }
}

static ScStmt *sc_drop_place(ScTypeChecker *tc, ScExpr *place, ScType *ty, bool frees, unsigned depth);

/* Initialize the counter to the extent, then decrement before each access. */
static size_t sc_drop_elements(ScTypeChecker *tc, ScExpr *place, ScType *elem, ScExpr *extent,
                               bool frees, unsigned depth, ScStmt **body) {
    ScSpan span = place->span;
    ScType *usize = tc->ctx->ty_usize;
    char counter[32];
    snprintf(counter, sizeof counter, "_sc_i%u", depth);
    ScSymId name = sc_intern(tc->ctx->intern, counter);
    ScExpr *element = sc_glue_new_expr(tc, SC_EXPR_INDEX, elem, span);
    element->index.base = place;
    element->index.index = sc_glue_ident(tc, name, usize, span);
    element->index.bounds_elided = true;
    ScStmt *drop = sc_drop_place(tc, element, elem, frees, depth + 1);
    if (drop == nullptr) return 0;

    ScStmt *decl = sc_glue_new_stmt(tc, SC_STMT_VAR, span);
    decl->var.name = name;
    decl->var.resolved_type = usize;
    decl->var.init = extent;
    ScStmt *step[] = {
        sc_glue_expr_stmt(tc, sc_glue_binary(tc, SC_TOK_MINUS_EQ, sc_glue_ident(tc, name, usize, span),
                                             sc_glue_int(tc, 1, usize, span), usize)),
        drop,
    };
    ScStmt *loop = sc_glue_new_stmt(tc, SC_STMT_WHILE, span);
    loop->while_s.cond = sc_glue_binary(tc, SC_TOK_GT, sc_glue_ident(tc, name, usize, span),
                                        sc_glue_int(tc, 0, usize, span), tc->ctx->ty_bool);
    loop->while_s.body = sc_glue_block(tc, step, 2, span);
    body[0] = decl;
    body[1] = loop;
    return 2;
}

/* The drop of the value at `place`, with heap frees when `frees`, otherwise
 * only destructor calls. `depth` keeps nested loop counters apart. */
static ScStmt *sc_drop_place(ScTypeChecker *tc, ScExpr *place, ScType *ty, bool frees, unsigned depth) {
    ScSpan span = place->span;
    if (ty->kind == SC_TY_ARRAY) {
        ScStmt *body[2];
        ScExpr *extent = sc_glue_int(tc, ty->array.len, tc->ctx->ty_usize, span);
        size_t n = sc_drop_elements(tc, place, ty->array.elem, extent, frees, depth, body);
        return n == 0 ? nullptr : sc_glue_block(tc, body, n, span);
    }
    if (ty->kind == SC_TY_STRUCT) {
        const ScStructInfo *r = ty->record;
        if (r->drop_fn != SC_SYM_NONE) {
            return sc_glue_expr_stmt(tc, sc_glue_destructor_call(tc, r->drop_fn, sc_glue_address_of(tc, place)));
        }
        if (!sc_struct_has_glue(r) || (!frees && !r->reaches_destructor)) return nullptr;
        sc_glue_mark(tc, ty);
        return sc_glue_expr_stmt(tc, sc_glue_call(tc, r->glue_name, sc_glue_fn_type(tc, r), sc_glue_address_of(tc, place)));
    }
    if (ty->kind == SC_TY_PTR && ty->ptr.is_owned) {
        ScStmt *body[2];
        size_t n = 0;
        bool handle = false;
        const ScType *inner = ty->ptr.inner;
        if (inner->kind == SC_TY_STRUCT) {
            const ScStructInfo *r = inner->record;
            ScStmt *pointee = nullptr;
            if (r->drop_ptr_fn != SC_SYM_NONE) {
                handle = true; /* a handle destructor releases the memory too */
                pointee = sc_glue_expr_stmt(tc, sc_glue_destructor_call(tc, r->drop_ptr_fn, sc_glue_borrow(tc, place)));
            } else if (r->drop_fn != SC_SYM_NONE) {
                pointee = sc_glue_expr_stmt(tc, sc_glue_destructor_call(tc, r->drop_fn, sc_glue_borrow(tc, place)));
            } else if (sc_struct_has_glue(r) && (frees || r->reaches_destructor)) {
                sc_glue_mark(tc, inner);
                pointee = sc_glue_expr_stmt(tc, sc_glue_call(tc, r->glue_name, sc_glue_fn_type(tc, r), sc_glue_borrow(tc, place)));
            }
            if (pointee != nullptr) body[n++] = pointee;
        }
        if (frees && !handle) {
            ScExpr *release = sc_glue_new_expr(tc, SC_EXPR_DROP_FREE, tc->ctx->ty_void, span);
            release->drop_free.place = place;
            body[n++] = sc_glue_expr_stmt(tc, release);
        }
        if (n == 0) return nullptr;
        return sc_glue_if(tc, sc_glue_not_null(tc, place), sc_glue_block(tc, body, n, span));
    }
    if (ty->kind == SC_TY_SLICE && ty->slice.is_owned) {
        ScStmt *body[3];
        ScExpr *extent = sc_glue_member(tc, place, "len", tc->ctx->ty_usize);
        size_t n = sc_drop_elements(tc, place, ty->slice.elem, extent, frees, depth, body);
        if (frees) {
            ScExpr *release = sc_glue_new_expr(tc, SC_EXPR_DROP_FREE, tc->ctx->ty_void, span);
            release->drop_free.place = place;
            body[n++] = sc_glue_expr_stmt(tc, release);
        }
        if (n == 0) return nullptr;
        ScExpr *data = sc_glue_member(tc, place, "ptr", sc_make_ptr(tc->ctx->arena, ty->slice.elem, false, false));
        return sc_glue_if(tc, sc_glue_not_null(tc, data), sc_glue_block(tc, body, n, span));
    }
    return nullptr;
}

/* Drop fields in reverse order. When a field moves out of a returned record,
 * follow its path inward and drop only the fields beside that path. */
static ScStmt *sc_drop_record_fields(ScTypeChecker *tc, ScExpr *place,
                                     const ScSymId *path, size_t count, bool frees) {
    bool arrow = place->ty->kind == SC_TY_PTR;
    const ScStructInfo *record = arrow ? place->ty->ptr.inner->record : place->ty->record;
    size_t capacity = record->field_count > 0 ? record->field_count : 1;
    ScStmt **drops = sc_arena_alloc_array(tc->ctx->arena, ScStmt *, capacity);
    size_t n = 0;
    for (size_t i = record->field_count; i-- > 0;) {
        const ScStructField *field = &record->fields[i];
        if (!sc_type_is_owned(field->type)) continue;
        bool selected = count > 0 && field->name == path[count - 1];
        if (selected && count == 1) continue;
        ScExpr *member = sc_glue_new_expr(tc, SC_EXPR_MEMBER, field->type, place->span);
        member->member = (typeof(member->member)){ .base = place, .field = field->name, .is_arrow = arrow };
        ScStmt *drop = selected ? sc_drop_record_fields(tc, member, path, count - 1, frees)
                                : sc_drop_place(tc, member, field->type, frees, 0);
        if (drop == nullptr) continue;
        if (field->is_union_variant) {
            const ScStructField *tag = &record->fields[record->tag_field_idx];
            ScExpr *tag_value = sc_glue_new_expr(tc, SC_EXPR_MEMBER, tag->type, place->span);
            tag_value->member = (typeof(tag_value->member)){ .base = place, .field = tag->name, .is_arrow = arrow };
            ScExpr *when = sc_glue_int(tc, field->when_val, tag->type, place->span);
            drop = sc_glue_if(tc, sc_glue_binary(tc, SC_TOK_EQEQ, tag_value, when, tc->ctx->ty_bool), drop);
        }
        drops[n++] = drop;
    }
    return n == 0 && count > 0 ? nullptr : sc_glue_block(tc, drops, n, place->span);
}

static bool sc_is_temporary_record(const ScExpr *e) {
    return e->kind == SC_EXPR_CALL || (e->kind == SC_EXPR_INIT_LIST && e->init_list.type != nullptr) ||
           (e->kind == SC_EXPR_TERNARY && sc_is_temporary_record(e->ternary.then_expr) &&
            sc_is_temporary_record(e->ternary.else_expr));
}

static ScDecl *sc_make_glue_function(ScTypeChecker *tc, ScSymId name, ScSymId self,
                                     ScType *signature, ScStmt *body, ScSpan span) {
    ScDecl *d = sc_arena_alloc(tc->ctx->arena, ScDecl);
    d->kind = SC_DECL_FUNC;
    d->name = name;
    d->span = span;
    d->func.params = sc_arena_alloc(tc->ctx->arena, ScParam);
    d->func.params[0] = (ScParam){ .name = self, .resolved_type = signature->func.params[0], .span = span };
    d->func.param_count = 1;
    d->func.resolved_ret_type = tc->ctx->ty_void;
    d->func.resolved_signature = signature;
    d->func.body = body;
    d->func.is_static = true;
    d->func.is_unsafe = true;
    return d;
}

static void sc_plan_temporary_move_in(ScTypeChecker *tc, ScExpr *e, ScExpr *full) {
    if (e == nullptr || e->ty == nullptr || !sc_type_is_owned(e->ty) || tc->function == nullptr ||
        tc->unevaluated || tc->initializing_static || tc->checking_array_bound) return;
    if (e->kind == SC_EXPR_TERNARY) {
        sc_plan_temporary_move_in(tc, e->ternary.then_expr, full);
        sc_plan_temporary_move_in(tc, e->ternary.else_expr, full);
        return;
    }
    if (e->kind == SC_EXPR_CAST) {
        sc_plan_temporary_move_in(tc, e->cast.expr, full);
        return;
    }

    ScExpr *base = e;
    size_t count = 0;
    bool custom_drop = false;
    while (base->kind == SC_EXPR_MEMBER && !base->member.is_arrow && base->member.base->ty->kind == SC_TY_STRUCT) {
        base = base->member.base;
        const ScStructInfo *record = base->ty->record;
        custom_drop |= record->drop_fn != SC_SYM_NONE || record->drop_ptr_fn != SC_SYM_NONE;
        count++;
    }
    if (count == 0 || base->capture_temporary != nullptr) return;
    if (!sc_is_temporary_record(base)) {
        if (base->kind == SC_EXPR_TERNARY) {
            sc_diag_error(tc->ctx->diag, "SC0306", e->span,
                          "moving an owned field through a conditional requires temporary structs on both branches");
        }
        return;
    }
    if (custom_drop) {
        sc_diag_error(tc->ctx->diag, "SC0306", e->span,
                      "use a named value and _Take to move a field governed by a custom destructor");
        return;
    }

    ScSymId *path = sc_arena_alloc_array(tc->ctx->arena, ScSymId, count);
    ScExpr *member = e;
    for (size_t i = 0; i < count; ++i) {
        path[i] = member->member.field;
        member = member->member.base;
    }
    ScType *type = sc_glue_record_type(tc, base->ty->record);
    ScType *signature = sc_glue_fn_type(tc, type->record);
    ScSymId self = sc_intern(tc->ctx->intern, "_sc_self");
    ScExpr *self_expr = sc_glue_ident(tc, self, signature->func.params[0], base->span);
    /* Define cleanup alongside the other glue and resolve its destructor
     * names at file scope, independently of the expression's local names. */
    ScTypeChecker glue_checker = *tc;
    glue_checker.sym_count = tc->global_sym_count;
    ScStmt *drop = sc_drop_record_fields(&glue_checker, self_expr, path, count, true);
    if (drop == nullptr) return;
    ScStmt *destructors = sc_drop_record_fields(&glue_checker, self_expr, path, count, false);

    char name[48];
    size_t id = tc->temporary_count++;
    snprintf(name, sizeof name, "_sc_drop_temporary_%zu", id);
    ScSymId drop_fn = sc_intern(tc->ctx->intern, name);
    ScTemporaryGlue *glue = sc_arena_alloc(tc->ctx->arena, ScTemporaryGlue);
    *glue = (ScTemporaryGlue){
        .glue = {
            .record = type->record,
            .with_frees = sc_make_glue_function(tc, drop_fn, self, signature, drop, base->span),
            .destructors_only = destructors != nullptr
                ? sc_make_glue_function(tc, drop_fn, self, signature, destructors, base->span) : nullptr,
        },
        .next = tc->temporary_glue,
    };
    tc->temporary_glue = glue;

    snprintf(name, sizeof name, "_sc_tmp_%zu", id);
    ScSymId storage = sc_intern(tc->ctx->intern, name);
    ScExpr *place = sc_glue_ident(tc, storage, type, base->span);
    place->is_drop_temporary = true;
    ScSymId live = sc_drop_flag_name(tc->ctx->intern, storage);
    ScExpr *guard = sc_glue_ident(tc, live, tc->ctx->ty_bool, base->span);
    ScStmt *call = sc_glue_expr_stmt(tc, sc_glue_call(tc, drop_fn, signature, sc_glue_address_of(tc, place)));
    ScTemporaryDrop *plan = sc_arena_alloc(tc->ctx->arena, ScTemporaryDrop);
    *plan = (ScTemporaryDrop){
        .storage = storage, .live = live, .type = type,
        .drop = sc_glue_if(tc, guard, call), .next = full->temporary_drops,
        .moved = path, .moved_depth = count,
    };
    if (destructors != nullptr) plan->drop_destructors = plan->drop;
    base->capture_temporary = plan;
    full->temporary_drops = plan;
}

static void sc_plan_temporary_move(ScTypeChecker *tc, ScExpr *e) {
    sc_plan_temporary_move_in(tc, e, tc->full_expr != nullptr ? tc->full_expr : e);
}

static void sc_plan_call_sequence(ScTypeChecker *tc, ScExpr *call, const ScType *signature) {
    bool indirect = sc_call_target(call) == SC_SYM_NONE;
    if ((call->call.arg_count < 2 && !indirect) || call->call.arg_count != signature->func.param_count ||
        sc_byte_call_plan(call).step_count != 0) return;
    ScCallSequence *plan = sc_arena_alloc(tc->ctx->arena, ScCallSequence);
    *plan = (ScCallSequence){
        .id = tc->call_sequence_count++, .call = call, .signature = signature, .indirect = indirect,
        .next = tc->full_expr->call_sequences,
    };
    tc->full_expr->call_sequences = plan;
    call->call.sequence = plan;
}

/* Whether `e`, of an owned type, creates its value rather than naming a place
 * that holds one. */
static bool sc_creates_owner(const ScExpr *e) {
    switch (e->kind) {
        case SC_EXPR_CALL:
        case SC_EXPR_TAKE:
            return true;
        case SC_EXPR_INIT_LIST:
            return e->init_list.type != nullptr;
        case SC_EXPR_TERNARY:
            return sc_creates_owner(e->ternary.then_expr) && sc_creates_owner(e->ternary.else_expr);
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST:
            return !sc_type_is_owned(e->cast.expr->ty) || sc_creates_owner(e->cast.expr);
        default:
            return false;
    }
}

/* Drop the whole value of `e` where the full expression ends. */
static void sc_plan_owner(ScTypeChecker *tc, ScExpr *e) {
    ScType *type = sc_arena_alloc(tc->ctx->arena, ScType);
    *type = *e->ty;
    type->is_const = type->is_volatile = false;
    char name[48];
    snprintf(name, sizeof name, "_sc_owner_%zu", tc->owner_count++);
    ScSymId storage = sc_intern(tc->ctx->intern, name);
    ScSymId live = sc_drop_flag_name(tc->ctx->intern, storage);
    ScExpr *place = sc_glue_ident(tc, storage, type, e->span);
    place->is_drop_temporary = true;
    /* Destructor names resolve at file scope, whatever is declared here. */
    ScTypeChecker glue_checker = *tc;
    glue_checker.sym_count = tc->global_sym_count;
    ScStmt *drop = sc_drop_place(&glue_checker, place, type, true, 0);
    if (drop == nullptr) return;
    ScStmt *destructors = sc_drop_place(&glue_checker, place, type, false, 0);
    ScExpr *guard = sc_glue_ident(tc, live, tc->ctx->ty_bool, e->span);
    ScTemporaryDrop *plan = sc_arena_alloc(tc->ctx->arena, ScTemporaryDrop);
    *plan = (ScTemporaryDrop){
        .storage = storage, .live = live, .type = type,
        .drop = sc_glue_if(tc, guard, drop),
        .drop_destructors = destructors != nullptr ? sc_glue_if(tc, guard, destructors) : nullptr,
    };
    e->capture_temporary = plan;
}

/* Visit `e` in evaluation order and capture every temporary owner in it that
 * nothing takes over. `moved` says that the context of `e` takes its value. */
static void sc_plan_owners(ScTypeChecker *tc, ScExpr *e, bool moved) {
    if (e == nullptr || e->ty == nullptr || !sc_recursion_enter(tc->ctx->diag, e->span)) return;
    size_t owners = tc->owner_count;
    bool dropped = !moved && e->capture_temporary == nullptr && sc_type_is_owned(e->ty) && sc_creates_owner(e);
    switch (e->kind) {
        case SC_EXPR_UNARY:
            sc_plan_owners(tc, e->unary.operand, false);
            break;
        case SC_EXPR_BINARY: {
            bool takes = e->binary.op == SC_TOK_EQ && sc_type_is_owned(e->binary.lhs->ty);
            bool value_first = sc_is_assign_tok(e->binary.op) && !sc_assign_target_first(e);
            if (!value_first) sc_plan_owners(tc, e->binary.lhs, false);
            sc_plan_owners(tc, e->binary.rhs, takes);
            if (value_first) sc_plan_owners(tc, e->binary.lhs, false);
            break;
        }
        case SC_EXPR_TERNARY:
            sc_plan_owners(tc, e->ternary.cond, false);
            sc_plan_owners(tc, e->ternary.then_expr, moved || dropped);
            sc_plan_owners(tc, e->ternary.else_expr, moved || dropped);
            break;
        case SC_EXPR_CALL: {
            const ScType *fn = sc_call_plan(e).signature;
            sc_plan_owners(tc, e->call.callee, false);
            for (size_t i = 0; i < e->call.arg_count; ++i) {
                /* Without a parameter type the callee is assumed to take it. */
                bool takes = fn == nullptr || i >= fn->func.param_count || sc_type_is_owned(fn->func.params[i]);
                sc_plan_owners(tc, e->call.args[i], takes);
            }
            if (fn != nullptr && tc->owner_count != owners && e->call.sequence == nullptr) sc_plan_call_sequence(tc, e, fn);
            break;
        }
        case SC_EXPR_MEMBER:
            /* A field that moves out takes the record along; what stays behind
             * is already captured, if anything has to be dropped. */
            sc_plan_owners(tc, e->member.base, moved && !e->member.is_arrow && sc_type_is_owned(e->ty));
            break;
        case SC_EXPR_INDEX:
            sc_plan_owners(tc, e->index.base, false);
            sc_plan_owners(tc, e->index.index, false);
            break;
        case SC_EXPR_SUBSLICE: {
            bool base_first = sc_subslice_capture_first(e);
            if (base_first) sc_plan_owners(tc, e->subslice.base, false);
            sc_plan_owners(tc, e->subslice.lo, false);
            sc_plan_owners(tc, e->subslice.hi, false);
            if (!base_first) sc_plan_owners(tc, e->subslice.base, false);
            break;
        }
        case SC_EXPR_TAKE:
            sc_plan_owners(tc, e->take.place, false);
            break;
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST:
            sc_plan_owners(tc, e->cast.expr, sc_type_is_owned(e->ty) && (moved || dropped));
            break;
        case SC_EXPR_INIT_LIST:
            for (size_t i = 0; i < e->init_list.count; ++i) {
                const ScInitItem *item = &e->init_list.items[i];
                sc_plan_owners(tc, item->value, item->destination_type != nullptr && sc_type_is_owned(item->destination_type));
            }
            break;
        default: /* names, literals, and operands that are never evaluated */
            break;
    }
    if (dropped) sc_plan_owner(tc, e);
    ScTemporaryDrop *plan = e->capture_temporary;
    if (plan != nullptr) {
        plan->action = sc_arena_alloc(tc->ctx->arena, ScExitAction);
        *plan->action = (ScExitAction){ .kind = SC_EXIT_DROP, .name = plan->storage, .type = plan->type };
        plan->next = tc->full_expr->temporary_drops;
        tc->full_expr->temporary_drops = plan;
    }
    sc_recursion_leave(tc->ctx->diag);
}

/* The full expression `e` is checked: settle which temporaries it drops, last
 * created first. `moved` when the statement takes ownership of its value. */
static void sc_finish_full_expr(ScTypeChecker *tc, ScExpr *e, bool moved) {
    if (e == nullptr || tc->function == nullptr || tc->unevaluated || sc_diag_has_errors(tc->ctx->diag)) return;
    ScExpr *outer = tc->full_expr;
    tc->full_expr = e;
    e->temporary_drops = nullptr;
    sc_plan_owners(tc, e, moved);
    tc->full_expr = outer;
}

/* The full expressions a statement evaluates itself. */
static void sc_finish_full_exprs(ScTypeChecker *tc, const ScStmt *s) {
    switch (s->kind) {
        case SC_STMT_VAR:
            if (!s->var.is_static) sc_finish_full_expr(tc, s->var.init, sc_type_is_owned(s->var.resolved_type));
            break;
        case SC_STMT_EXPR:
            sc_finish_full_expr(tc, s->expr.expr, false);
            break;
        case SC_STMT_IF:
            sc_finish_full_expr(tc, s->if_s.cond, false);
            break;
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE:
            sc_finish_full_expr(tc, s->while_s.cond, false);
            break;
        case SC_STMT_FOR:
            sc_finish_full_expr(tc, s->for_s.cond, false);
            sc_finish_full_expr(tc, s->for_s.step, false);
            break;
        case SC_STMT_RETURN:
            sc_finish_full_expr(tc, s->ret.expr, tc->current_ret_type != nullptr && sc_type_is_owned(tc->current_ret_type));
            break;
        case SC_STMT_SWITCH:
            sc_finish_full_expr(tc, s->switch_s.cond, false);
            break;
        default: /* statements without an expression of their own */
            break;
    }
}

/* C has no implicit conversion from what is dropped to the pointer that its
 * destructor or free() takes. */
static bool sc_drop_is_qualified(const ScType *ty) {
    if (ty->is_const || ty->is_volatile) return true;
    if (ty->kind == SC_TY_SLICE) return ty->slice.is_const_elem;
    return ty->kind == SC_TY_PTR && (ty->ptr.inner->is_const || ty->ptr.inner->is_volatile);
}

/* A type whose drop is more than one statement Backend A always wrote the
 * same way: it is qualified, or has drop glue somewhere in it. */
static bool sc_drop_is_deep(const ScType *ty) {
    if (sc_drop_is_qualified(ty)) return true;
    if (ty->kind == SC_TY_ARRAY) return true;
    if (ty->kind == SC_TY_STRUCT) return sc_struct_has_glue(ty->record);
    if (ty->kind == SC_TY_PTR && ty->ptr.is_owned && ty->ptr.inner->kind == SC_TY_STRUCT) {
        return sc_struct_has_glue(ty->ptr.inner->record);
    }
    if (ty->kind == SC_TY_SLICE && ty->slice.is_owned) return sc_type_is_owned(ty->slice.elem);
    return false;
}

/* The one call native code makes to drop an owned variable, null-checked when
 * the variable is a pointer: `fn(&v)` for a struct with [[sc::drop(fn)]] and
 * `glue(&v)` for one with drop glue; `fn(p)` for a pointer to a struct with
 * either custom destructor and `glue(p)` for one with drop glue. Heap frees
 * need libc, which native code links only on request, so nothing else drops. */
static const ScExpr *sc_exit_drop_glue(ScTypeChecker *tc, ScSymId name, ScType *ty, ScSpan span) {
    ScExpr *var = sc_glue_ident(tc, name, ty, span);
    if (ty->kind == SC_TY_STRUCT) {
        const ScStructInfo *r = ty->record;
        if (r->drop_fn != SC_SYM_NONE) return sc_glue_destructor_call(tc, r->drop_fn, sc_glue_address_of(tc, var));
        if (sc_struct_has_glue(r) && r->reaches_destructor) {
            sc_glue_mark(tc, ty);
            return sc_glue_call(tc, r->glue_name, sc_glue_fn_type(tc, r), sc_glue_address_of(tc, var));
        }
    } else if (ty->kind == SC_TY_PTR && ty->ptr.is_owned && ty->ptr.inner->kind == SC_TY_STRUCT) {
        const ScStructInfo *r = ty->ptr.inner->record;
        if (r->drop_ptr_fn != SC_SYM_NONE) return sc_glue_destructor_call(tc, r->drop_ptr_fn, var);
        if (r->drop_fn != SC_SYM_NONE) return sc_glue_destructor_call(tc, r->drop_fn, var);
        if (sc_struct_has_glue(r) && r->reaches_destructor) {
            sc_glue_mark(tc, ty->ptr.inner);
            return sc_glue_call(tc, r->glue_name, sc_glue_fn_type(tc, r), var);
        }
    }
    return nullptr;
}

static ScExitAction sc_make_drop_action(ScTypeChecker *tc, ScSymId name, ScType *ty, ScSpan span) {
    ScExitAction action = {
        .kind = SC_EXIT_DROP, .name = name, .type = ty, .depth = tc->scope_depth,
        .glue = sc_exit_drop_glue(tc, name, ty, span),
    };
    if (sc_drop_is_deep(ty)) {
        action.drop = sc_drop_place(tc, sc_glue_ident(tc, name, ty, span), ty, true, 0);
        if (ty->kind == SC_TY_ARRAY || ty->kind == SC_TY_SLICE) {
            action.drop_destructors = sc_drop_place(tc, sc_glue_ident(tc, name, ty, span), ty, false, 0);
        }
    }
    return action;
}

/* Record that leaving the current scope drops `name` (a no-op for types
 * without ownership). `decl` is its ScStmt or ScParam. */
static void sc_exit_push_drop(ScTypeChecker *tc, ScSymId name, ScType *ty, const void *decl, ScSpan span) {
    if (!sc_type_is_owned(ty)) return;
    ScExitAction action = sc_make_drop_action(tc, name, ty, span);
    action.decl = decl;
    sc_exits_push(&tc->exits, action);
}

/* ---- Drop on overwrite (ADR 0002) ----------------------------------------- */

/* Whether `place` is reached through a pointer or an index (`p->a`, `*pp`,
 * `(*p).a`, `s.q->a`, `xs[i]`): memory no variable the move checker tracks
 * holds. */
static bool sc_place_behind_pointer(const ScExpr *e) {
    while (e->kind == SC_EXPR_MEMBER && !e->member.is_arrow) e = e->member.base;
    return e->kind == SC_EXPR_MEMBER || e->kind == SC_EXPR_INDEX ||
           (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_STAR);
}

static void sc_check_array_storage(ScTypeChecker *tc, const ScType *ty, ScSpan span) {
    if (tc_check_array_storage(sc_type_contains_owning_array(ty))) {
        sc_diag_error(tc->ctx->diag, "SC0207", span,
                      "an owning array requires automatic storage, including when held by a struct");
    }
}

static void sc_check_const_array_owner(ScTypeChecker *tc, const ScType *ty, bool qualified, ScSpan span) {
    bool contains = sc_type_contains_owning_array(ty);
    if (!contains) return;
    while (ty != nullptr && ty->kind == SC_TY_ARRAY) {
        qualified |= ty->is_const;
        ty = ty->array.elem;
    }
    if (tc_check_const_array_owner(contains,
                                   ty != nullptr ? (enum TcTypeKind)ty->kind : TC_TY_ERROR,
                                   qualified, ty != nullptr && ty->is_const,
                                   ty != nullptr && sc_type_needs_drop(ty))) {
        sc_diag_error(tc->ctx->diag, "SC0229", span, "a droppable value with array storage must be mutable for its destructor");
    }
}

static void sc_check_array_indirection(ScTypeChecker *tc, const ScType *elem, bool owned, ScSpan span) {
    if (tc_check_array_indirection(owned,
                                   elem != nullptr ? (enum TcTypeKind)elem->kind : TC_TY_ERROR,
                                   elem != nullptr && sc_type_needs_drop(elem))) {
        sc_diag_error(tc->ctx->diag, "SC0214", span,
                      "an owned pointer or slice cannot own fixed arrays of droppable elements");
    }
}

/* The drop of the value an assignment of type `ty` replaces, aimed at the
 * `_sc_old` temporary the overwrite block holds it in. It is built like a
 * scope exit's drop, so each backend drops it as it drops a variable. */
static ScExitAction *sc_overwrite_action(ScTypeChecker *tc, ScType *ty, ScSpan span) {
    ScSymId old = sc_intern(tc->ctx->intern, "_sc_old");
    ScExitAction *a = sc_arena_alloc(tc->ctx->arena, ScExitAction);
    *a = sc_make_drop_action(tc, old, ty, span);
    a->overwrite = true;
    a->in_value = true;
    return a;
}

static ScStmt *sc_glue_var(ScTypeChecker *tc, ScSymId name, ScType *ty, ScExpr *init) {
    ScStmt *s = sc_glue_new_stmt(tc, SC_STMT_VAR, init->span);
    s->var.name = name;
    s->var.resolved_type = ty;
    s->var.init = init;
    return s;
}

/* What the backends run for `lhs = rhs;` when the place owns a value (ADR 0002
 * decision 2): the right-hand side first, then the place, evaluated once, then
 * the drop of the old value, which the block's exit plan holds.
 *   a variable or a field path:  new = rhs; old = lhs;   lhs = new;   drop(old);
 *   through a pointer or index:  new = rhs; slot = &lhs; old = *slot; *slot = new; drop(old);
 * The temporary is `_sc_new`, not `_sc_tmp`: `_Take` declares `_sc_tmp`. */
static ScStmt *sc_overwrite_block(ScTypeChecker *tc, ScExpr *assign) {
    ScExpr *lhs = assign->binary.lhs;
    ScType *ty = lhs->ty;
    ScSpan span = assign->span;
    ScSymId tmp = sc_intern(tc->ctx->intern, "_sc_new");
    ScSymId old = sc_intern(tc->ctx->intern, "_sc_old");
    ScStmt *stmts[4];
    size_t n = 0;
    stmts[n++] = sc_glue_var(tc, tmp, ty, assign->binary.rhs);
    ScExpr *place = lhs;
    if (sc_place_behind_pointer(lhs)) {
        ScSymId slot = sc_intern(tc->ctx->intern, "_sc_slot");
        ScExpr *address = sc_glue_address_of(tc, lhs);
        stmts[n++] = sc_glue_var(tc, slot, address->ty, address);
        place = sc_glue_new_expr(tc, SC_EXPR_UNARY, ty, span);
        place->unary = (typeof(place->unary)){ .op = SC_TOK_STAR, .operand = sc_glue_ident(tc, slot, address->ty, span) };
    }
    stmts[n++] = sc_glue_var(tc, old, ty, place);
    ScExpr *store = sc_glue_binary(tc, SC_TOK_EQ, place, sc_glue_ident(tc, tmp, ty, span), ty);
    ScExitAction *drop = assign->binary.overwrite;
    drop->overwrite_store = store;
    stmts[n++] = sc_glue_expr_stmt(tc, store);
    ScStmt *block = sc_glue_block(tc, stmts, n, span);
    block->exit = (ScExitPlan){ .actions = drop, .count = 1 };
    if (lhs->kind == SC_EXPR_IDENT) {
        /* ADR 0004: the RHS can move from the destination. Capture the
         * flag after evaluating it, then copy out the old value without
         * changing the destination. Both blocks share the final store. */
        ScType *flag_type = tc->ctx->ty_bool;
        ScSymId flag = sc_drop_flag_name(tc->ctx->intern, lhs->ident);
        drop->overwrite_guard = sc_intern(tc->ctx->intern, "_sc_was_live");
        ScStmt *guarded[] = {
            stmts[0],
            sc_glue_var(tc, drop->overwrite_guard, flag_type, sc_glue_ident(tc, flag, flag_type, span)),
            sc_glue_var(tc, old, ty, sc_glue_borrow(tc, place)),
            stmts[n - 1],
        };
        drop->guarded_overwrite = sc_glue_block(tc, guarded, sizeof guarded / sizeof guarded[0], span);
        drop->guarded_overwrite->exit = block->exit;
    }
    return block;
}

/* The body of a struct's glue function: drop each owned field of `*_sc_self`,
 * last declared first; a tagged-union variant only while it is active. */
static ScDecl *sc_glue_function(ScTypeChecker *tc, const ScStructInfo *r, bool frees) {
    ScSpan span = r->decl_span;
    ScType *signature = sc_glue_fn_type(tc, r);
    ScSymId self = sc_intern(tc->ctx->intern, "_sc_self");
    ScExpr *place = sc_glue_ident(tc, self, signature->func.params[0], span);
    ScStmt *body = sc_drop_record_fields(tc, place, nullptr, 0, frees);
    return sc_make_glue_function(tc, r->glue_name, self, signature, body, span);
}

/* Build the glue functions the program's drops run, in type declaration
 * order. Building a body can only mark types already marked: marking walks
 * every field. */
static void sc_glue_build_functions(ScTypeChecker *tc) {
    ScSemaContext *ctx = tc->ctx;
    size_t count = tc->temporary_count;
    for (size_t i = 0; i < ctx->struct_count; ++i) count += ctx->structs[i]->needs_glue;
    if (count == 0) return;
    ctx->glue = sc_arena_alloc_array(ctx->arena, ScDropGlue, count);
    for (size_t i = 0; i < ctx->struct_count; ++i) {
        const ScStructInfo *r = ctx->structs[i];
        if (!r->needs_glue) continue;
        ctx->glue[ctx->glue_count++] = (ScDropGlue){
            .record = r,
            .with_frees = sc_glue_function(tc, r, true),
            .destructors_only = r->reaches_destructor ? sc_glue_function(tc, r, false) : nullptr,
        };
    }
    ctx->glue_count = count;
    for (const ScTemporaryGlue *glue = tc->temporary_glue; glue != nullptr; glue = glue->next) {
        ctx->glue[--count] = glue->glue;
    }
}

/* Mark the drops of a plan whose variable another one hides at this point:
 * no backend could name it there. */
static void sc_exit_mark_shadowed(const ScTypeChecker *tc, ScExitAction *actions, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (actions[i].kind != SC_EXIT_DROP) continue;
        const ScSymEntry *sym = sc_lookup_sym(tc, actions[i].name);
        /* Hidden-owner admission still uses the source spelling. */
        if (sym != nullptr && sym->name != actions[i].name) sym = sc_lookup_sym(tc, sym->name);
        actions[i].shadowed = sym == nullptr || sym->scope_depth != actions[i].depth;
    }
}

/* Reject a plan that would drop a hidden variable. */
static void sc_exit_check_plan(ScTypeChecker *tc, ScExitPlan plan, ScSpan span) {
    for (uint32_t i = 0; i < plan.count; ++i) {
        if (plan.actions[i].kind != SC_EXIT_DROP || !plan.actions[i].shadowed) continue;
        char msg[160];
        snprintf(msg, sizeof msg,
                 "leaving these scopes drops `%s`, which an inner variable of the same name hides here; rename one",
                 sc_intern_str(tc->ctx->intern, plan.actions[i].name));
        sc_diag_error(tc->ctx->diag, "SC0235", span, msg);
        return;
    }
}

/* The plan for an exit here that leaves every scope deeper than `target`. */
static ScExitPlan sc_exit_plan_here(ScTypeChecker *tc, uint32_t target, bool jump, ScSpan span) {
    ScExitPlan plan = sc_exits_plan(&tc->exits, tc->ctx->arena, target, jump);
    sc_exit_mark_shadowed(tc, plan.actions, plan.count);
    sc_exit_check_plan(tc, plan, span);
    return plan;
}

static ScStructInfo *sc_lookup_struct(const ScSemaContext *ctx, ScSymId name) {
    size_t n = ctx->struct_count;
    uint32_t stack[128];
    uint32_t *names = n <= 128U ? stack : malloc(n * sizeof(*names));
    if (n > 0U && names == nullptr) abort();
    for (size_t i = 0U; i < n; ++i) {
        names[i] = ctx->structs[i]->name;
    }
    size_t idx = tc_lookup_struct_idx(
        (sc_slice_c_uint32_t){ .ptr = names, .len = n },
        ctx->mutex_record != nullptr,
        ctx->mutex_record != nullptr ? ctx->mutex_record->name : 0U,
        ctx->lock_guard_record != nullptr,
        ctx->lock_guard_record != nullptr ? ctx->lock_guard_record->name : 0U,
        name);
    if (names != stack) free(names);
    if (idx < n) return ctx->structs[idx];
    if (idx == n) return ctx->mutex_record;
    if (idx == n + 1U) return ctx->lock_guard_record;
    return nullptr;
}

static ScEnumInfo *sc_lookup_enum(const ScSemaContext *ctx, ScSymId name) {
    size_t n = ctx->enum_count;
    if (n == 0U) return nullptr;
    uint32_t stack[128];
    uint32_t *names = n <= 128U ? stack : malloc(n * sizeof(*names));
    if (names == nullptr) abort();
    for (size_t i = 0U; i < n; ++i) {
        names[i] = ctx->enums[i]->name;
    }
    size_t idx = tc_lookup_name_first((sc_slice_c_uint32_t){ .ptr = names, .len = n }, name);
    if (names != stack) free(names);
    return idx == SIZE_MAX ? nullptr : ctx->enums[idx];
}

static bool sc_lookup_enum_val(const ScSemaContext *ctx, ScSymId name, int64_t *out_val) {
    size_t total = 0U;
    for (size_t i = 0U; i < ctx->enum_count; ++i) {
        total += ctx->enums[i]->variant_count;
    }
    if (total == 0U) return false;
    struct TcEnumVarKey stack[128];
    struct TcEnumVarKey *vars = total <= 128U ? stack : malloc(total * sizeof(*vars));
    if (vars == nullptr) abort();
    size_t pos = 0U;
    for (size_t i = 0U; i < ctx->enum_count; ++i) {
        const ScEnumInfo *ei = ctx->enums[i];
        for (size_t v = 0U; v < ei->variant_count; ++v) {
            vars[pos++] = (struct TcEnumVarKey){
                .name = ei->variants[v].name,
                .value = ei->variants[v].value,
            };
        }
    }
    struct TcEnumValOut res = tc_lookup_enum_val(
        (sc_slice_c_struct_TcEnumVarKey){ .ptr = vars, .len = total }, name);
    if (vars != stack) free(vars);
    if (!res.found) return false;
    *out_val = res.value;
    return true;
}

static ScType *sc_lookup_typedef(const ScTypeChecker *tc, ScSymId name) {
    size_t n = tc->td_count;
    if (n == 0U) return nullptr;
    uint32_t stack[128];
    uint32_t *names = n <= 128U ? stack : malloc(n * sizeof(*names));
    if (names == nullptr) abort();
    for (size_t i = 0U; i < n; ++i) {
        names[i] = tc->typedefs[i].name;
    }
    size_t idx = tc_lookup_name_first((sc_slice_c_uint32_t){ .ptr = names, .len = n }, name);
    if (names != stack) free(names);
    return idx == SIZE_MAX ? nullptr : tc->typedefs[idx].type;
}

static bool sc_is_banned_unsafe_libc(const char *name) {
    return tc_is_banned_unsafe_libc((sc_slice_c_uint8_t){ .ptr = (const uint8_t *)name, .len = strlen(name) });
}

static ScType *sc_check_expr(ScTypeChecker *tc, ScExpr *e);
static ScType *sc_check_unevaluated(ScTypeChecker *tc, ScExpr *expr);
static ScType *sc_check_builtin_call(ScTypeChecker *tc, ScExpr *e, const ScBuiltin *row);

/* Count derived type layers even when they came from separate typedefs or
 * expressions. Record tags are leaves here, so pointers can name themselves. */
static uint32_t sc_type_nesting(ScType *type, uint32_t remaining) {
    if (type == nullptr) return 0;
    if (type->nesting_depth != 0) return type->nesting_depth;
    if (remaining == 0) return SC_MAX_RECURSION_LIMIT + 1;

    uint32_t child_depth = 0;
    switch (type->kind) {
        case SC_TY_PTR:
            child_depth = sc_type_nesting(type->ptr.inner, remaining - 1);
            break;
        case SC_TY_ARRAY:
            child_depth = sc_type_nesting(type->array.elem, remaining - 1);
            break;
        case SC_TY_SLICE:
            child_depth = sc_type_nesting(type->slice.elem, remaining - 1);
            break;
        case SC_TY_FUNC:
            child_depth = sc_type_nesting(type->func.ret, remaining - 1);
            for (size_t i = 0; i < type->func.param_count && child_depth < remaining; ++i) {
                uint32_t depth = sc_type_nesting(type->func.params[i], remaining - 1);
                if (depth > child_depth) child_depth = depth;
            }
            break;
        default:
            break;
    }
    uint32_t depth = child_depth + 1;
    if (depth <= remaining) type->nesting_depth = depth;
    return depth;
}

/* Layout and bit-cast validation descend through arrays and by-value fields.
 * A zero depth means the record at the end of the array chain is incomplete. */
static uint32_t sc_value_type_nesting(const ScType *type) {
    uint32_t arrays = 0;
    while (type != nullptr && type->kind == SC_TY_ARRAY) {
        ++arrays;
        type = type->array.elem;
    }
    if (type != nullptr && type->kind == SC_TY_STRUCT) {
        uint32_t depth = type->record->value_nesting_depth;
        return depth == 0 ? 0 : arrays + depth;
    }
    return arrays + 1;
}

static bool sc_incomplete_record(const ScTypeChecker *tc, const ScType *type) {
    return type != nullptr && type->kind == SC_TY_STRUCT &&
           (type->record->value_nesting_depth == 0 || type->record->completion_order > tc->decl_order);
}

static bool sc_complete_object_type(const ScTypeChecker *tc, const ScType *type) {
    while (type != nullptr && type->kind == SC_TY_ARRAY) {
        if (type->array.len == 0) return false;
        type = type->array.elem;
    }
    if (type == nullptr || type->kind == SC_TY_ERROR || type->kind == SC_TY_FUNC) return false;
    if (type->kind == SC_TY_PRIM && type->prim == SC_PRIM_VOID) return false;
    return !sc_incomplete_record(tc, type);
}

static bool sc_require_complete_record(ScTypeChecker *tc, const ScType *type, ScSpan span) {
    if (!sc_incomplete_record(tc, type)) return true;
    sc_diag_error(tc->ctx->diag, "SC0233", span, "operation requires a complete record type");
    return false;
}

static ScType *sc_check_resolved_type(ScTypeChecker *tc, ScType *type, ScSpan span) {
    ScDiagEngine *diag = tc->ctx->diag;
    if (diag->recursion_limit_exceeded) return tc->ctx->ty_error;
    if (!tc_check_nesting_depth(sc_type_nesting(type, diag->recursion_limit), diag->recursion_limit) ||
        !tc_check_nesting_depth(sc_value_type_nesting(type), diag->recursion_limit)) {
        sc_diag_recursion_limit(diag, span);
        return tc->ctx->ty_error;
    }
    return type;
}

static ScType *sc_resolve_type_impl(ScTypeChecker *tc, const ScAstType *at);
static bool sc_array_bound(ScTypeChecker *tc, ScExpr *expr, ScSpan span, uint64_t *length);

/* Native stack displacements and image data offsets must fit signed 32 bits. */
static constexpr uint64_t sc_max_object_bytes = INT32_MAX;

static ScType *sc_resolve_type(ScTypeChecker *tc, const ScAstType *at) {
    if (at == nullptr) return tc->ctx->ty_error;
    ScDiagEngine *diag = tc->ctx->diag;
    if (!sc_recursion_enter(diag, at->span)) return tc->ctx->ty_error;
    ScType *result = sc_resolve_type_impl(tc, at);
    if (at->is_volatile) result = sc_qualify_volatile(tc->ctx->arena, result);
    if (at->is_restrict && result != nullptr && result->kind != SC_TY_ERROR && !result->is_restrict) {
        ScType *qualified = sc_arena_alloc(tc->ctx->arena, ScType);
        *qualified = *result;
        qualified->is_restrict = true;
        result = qualified;
    }
    sc_recursion_leave(diag);
    return sc_check_resolved_type(tc, result, at->span);
}

static bool sc_resolve_alignment(ScTypeChecker *tc, const ScExpr *query, uint64_t *alignment) {
    ScType *type = sc_resolve_type(tc, query->type_query.target_type);
    if (type != nullptr && type->kind == SC_TY_ERROR) return false;
    if (!sc_complete_object_type(tc, type)) {
        sc_diag_error(tc->ctx->diag, "SC0219", query->span, "alignof requires a complete object type");
        return false;
    }
    *alignment = sc_layout_of(tc->ctx->target, type).align;
    return true;
}

static ScType *sc_resolve_type_impl(ScTypeChecker *tc, const ScAstType *at) {
    ScArena *a = tc->ctx->arena;

    switch (at->kind) {
        case SC_AST_TY_PRIM:
            return sc_make_prim(a, at->prim, at->is_const);
        case SC_AST_TY_NAMED: {
            bool record_tag = at->named.is_struct_tag || at->named.is_union_tag;
            if (!record_tag && !at->named.is_enum_tag) {
                ScType *td = sc_lookup_typedef(tc, at->named.name);
                if (td != nullptr) return at->is_const ? sc_clone_with_const(a, td, true) : td;
            }
            ScStructInfo *si = at->named.is_enum_tag ? nullptr : sc_lookup_struct(tc->ctx, at->named.name);
            if (si != nullptr) {
                if (record_tag && si->is_union != at->named.is_union_tag) {
                    sc_diag_error(tc->ctx->diag, "SC0227", at->span, "record tag uses a different kind");
                    return tc->ctx->ty_error;
                }
                if (si->is_union && si->completion_order != SIZE_MAX) {
                    sc_diag_error(tc->ctx->diag, "SC0201", at->span,
                                  "untagged C union is forbidden in safe mode");
                }
                ScType *t = sc_arena_alloc(a, ScType);
                t->kind = SC_TY_STRUCT;
                t->is_const = at->is_const;
                t->record = si;
                return t;
            }
            ScEnumInfo *ei = record_tag ? nullptr : sc_lookup_enum(tc->ctx, at->named.name);
            if (ei != nullptr) {
                ScType *t = sc_arena_alloc(a, ScType);
                t->kind = SC_TY_ENUM;
                t->is_const = at->is_const;
                t->enum_info = ei;
                return t;
            }
            sc_diag_error(tc->ctx->diag, "SC0211", at->span, "unknown type name");
            return tc->ctx->ty_error;
        }
        case SC_AST_TY_PTR: {
            ScType *inner = sc_resolve_type(tc, at->ptr.inner);
            ScType *t = sc_arena_alloc(a, ScType);
            t->kind = SC_TY_PTR;
            t->is_const = at->is_const;
            t->ptr.inner = inner;
            t->ptr.is_owned = at->is_owned;
            t->ptr.is_nullable = at->is_nullable;
            t->ptr.is_noescape = at->is_noescape;
            t->ptr.is_static_lt = at->is_static_lt;
            t->ptr.lifetime = at->lifetime;
            if (t->ptr.is_owned && inner != nullptr && inner->kind == SC_TY_STRUCT &&
                inner->record->completion_order == SIZE_MAX) {
                sc_require_complete_record(tc, inner, at->span);
                return tc->ctx->ty_error;
            }
            sc_check_array_indirection(tc, inner, t->ptr.is_owned, at->span);
            return t;
        }
        case SC_AST_TY_ARRAY: {
            uint64_t len;
            if (!sc_array_bound(tc, at->array.len_expr, at->span, &len)) return tc->ctx->ty_error;
            ScType *elem = sc_resolve_type(tc, at->array.elem);
            if (elem == tc->ctx->ty_error) return elem;
            if (!sc_complete_object_type(tc, elem)) {
                sc_diag_error(tc->ctx->diag, "SC0233", at->span, "array element must have complete object type");
                return tc->ctx->ty_error;
            }
            uint64_t elem_bytes = sc_layout_of(tc->ctx->target, elem).size;
            if (!tc_array_bytes_fit(len, elem_bytes)) {
                sc_diag_error(tc->ctx->diag, "SC0206", at->array.len_expr->span,
                              "array size exceeds the supported object layout");
                return tc->ctx->ty_error;
            }
            ScType *t = sc_arena_alloc(a, ScType);
            t->kind = SC_TY_ARRAY;
            /* The elements' own const. The parser copies the `const` of `const T[_Slice] a[N]`
             * to the array, but it belongs to what the slices view, and the slots can change. */
            t->is_const = elem->is_const;
            t->is_volatile = at->is_volatile;
            t->array.elem = elem;
            t->array.len = len;
            return t;
        }
        case SC_AST_TY_SLICE: {
            ScType *elem = sc_resolve_type(tc, at->slice.elem);
            if (!sc_require_complete_record(tc, elem, at->span)) return tc->ctx->ty_error;
            ScType *t = sc_arena_alloc(a, ScType);
            t->kind = SC_TY_SLICE;
            t->is_volatile = at->is_volatile || elem->is_volatile;
            t->slice.elem = elem;
            t->slice.is_const_elem = at->is_const || elem->is_const;
            t->slice.is_owned = at->is_owned;
            sc_check_array_indirection(tc, elem, t->slice.is_owned, at->span);
            return t;
        }
        case SC_AST_TY_AUTO:
            /* A variable's own `auto` is inferred by its declaration and never gets here. */
            sc_diag_error(tc->ctx->diag, "SC0228", at->span,
                          "`auto` can only be the whole type of an initialized variable (no array, pointer or slice)");
            return tc->ctx->ty_error;
        case SC_AST_TY_TYPEOF: {
            ScType *t;
            if (at->typeof_t.type != nullptr) {
                t = sc_resolve_type(tc, at->typeof_t.type);
            } else {
                ScExpr *operand = at->typeof_t.expr;
                ScType *recorded = sc_check_unevaluated(tc, operand);
                if (recorded == nullptr || recorded == tc->ctx->ty_error) return tc->ctx->ty_error;
                t = sc_arena_alloc(a, ScType);
                *t = sc_ctype_value_type(tc->ctx->target, tc->ctx->diag, operand);
                if (operand->kind == SC_EXPR_TERNARY && t->kind == SC_TY_ARRAY) {
                    t = sc_make_ptr(a, t->array.elem, false, false); /* C 6.3.2.1p3 */
                }
            }
            if (t == nullptr) return tc->ctx->ty_error;
            if (at->typeof_t.unqual) return sc_unqualified(a, t);
            return at->is_const ? sc_clone_with_const(a, t, true) : t;
        }
        case SC_AST_TY_BITINT: {
            ScType *t = sc_arena_alloc(a, ScType);
            t->kind = SC_TY_BITINT;
            t->is_const = at->is_const;
            t->bitint.bits = at->bitint.bits;
            t->bitint.is_unsigned = at->bitint.is_unsigned;
            return t;
        }
        case SC_AST_TY_FUNC_PTR: {
            ScType *fn = sc_arena_alloc(a, ScType);
            fn->kind = SC_TY_FUNC;
            fn->func.ret = sc_resolve_type(tc, at->func_ptr.ret);
            if (fn->func.ret != nullptr && fn->func.ret->kind == SC_TY_ARRAY) {
                sc_diag_error(tc->ctx->diag, "SC0214", at->span, "a function cannot return an array by value");
            }
            fn->func.param_count = at->func_ptr.param_count;
            if (at->func_ptr.param_count > 0) {
                fn->func.params = sc_arena_alloc_array(a, ScType *, at->func_ptr.param_count);
                for (size_t i = 0; i < at->func_ptr.param_count; ++i) {
                    fn->func.params[i] = sc_resolve_type(tc, at->func_ptr.params[i]);
                }
            }
            ScType *ptr = sc_arena_alloc(a, ScType);
            ptr->kind = SC_TY_PTR;
            ptr->is_const = at->is_const;
            ptr->ptr.inner = fn;
            ptr->ptr.is_nullable = at->is_nullable;
            ptr->ptr.is_noescape = at->is_noescape;
            return ptr;
        }
    }
    return tc->ctx->ty_error;
}

static bool sc_type_is_atomic_scalar(const ScType *t) {
    if (t == nullptr) return false;
    return tc_is_atomic_scalar((enum TcTypeKind)t->kind,
                               t->kind == SC_TY_PRIM ? (enum TcPrimKind)t->prim : TC_PRIM_VOID);
}

static bool sc_is_assignable(const ScType *dst, const ScType *src) {
    if (dst == nullptr || src == nullptr) return false;
    return tc_is_assignable(tc_assign_in(dst, src, false, false));
}

static const ScStmt *sc_lookup_arena(const ScTypeChecker *tc, ScSymId name) {
    for (const ScStmt *arena = tc->current_arena; arena != nullptr; arena = arena->arena_s.parent_arena) {
        if (arena->arena_s.name == name) return arena;
    }
    return nullptr;
}

static bool sc_is_lvalue(const ScExpr *e);

/* The array is an object, or `?:` selects one: its elements outlive the
 * expression. The array in a call's result, for example, does not. */
static bool sc_is_stored_array(const ScExpr *e) {
    if (tc_classify_stored_array_node(tc_lvalue_node(e)) == TC_LV_SPLIT_TERNARY) {
        return sc_is_stored_array(e->ternary.then_expr) && sc_is_stored_array(e->ternary.else_expr);
    }
    return sc_is_lvalue(e);
}

static bool sc_is_lvalue(const ScExpr *e) {
    for (;;) {
        enum TcLvalueStep step = tc_classify_lvalue_node(tc_lvalue_node(e));
        if (step == TC_LV_FOLLOW_MEMBER) {
            e = e->member.base;
            continue;
        }
        if (step == TC_LV_CHECK_STORED_INDEX) {
            return sc_is_stored_array(e->index.base);
        }
        return step == TC_LV_TRUE;
    }
}

static bool sc_is_char_pointer(const ScType *ty) {
    return ty != nullptr && ty->kind == SC_TY_PTR && !ty->ptr.is_owned &&
           ty->ptr.inner->kind == SC_TY_PRIM && ty->ptr.inner->prim == SC_PRIM_CHAR;
}

static bool sc_is_crt_main(const ScTypeChecker *tc, const ScDecl *decl) {
    const ScType *result = decl->func.resolved_ret_type;
    return !decl->func.is_static && !decl->func.is_variadic &&
           decl->func.param_count == 2 && result != nullptr && result->kind == SC_TY_PRIM && result->prim == SC_PRIM_I32 &&
           strcmp(sc_intern_str(tc->ctx->intern, decl->name), "main") == 0;
}

static bool sc_crt_string(const ScExpr *e) {
    return e != nullptr && e->kind == SC_EXPR_INDEX && e->index.crt_argc != nullptr &&
           e->ty != nullptr && e->ty->kind == SC_TY_PTR;
}

static const ScCstrProof *sc_local_cstr(const ScTypeChecker *tc, const ScExpr *e) {
    if (e == nullptr || e->kind != SC_EXPR_IDENT || e->ident == tc->initializing_name) return nullptr;
    const ScSymEntry *entry = sc_lookup_sym_scoped(tc, e->ident);
    return entry != nullptr ? entry->cstr_proof : nullptr;
}

static bool sc_require_cstr(ScTypeChecker *tc, const ScExpr *e, bool crt_only) {
    if (sc_crt_string(e) || (!crt_only && e->kind == SC_EXPR_STR)) return true;
    if (!crt_only && e != nullptr && e->kind == SC_EXPR_TERNARY) {
        return sc_require_cstr(tc, e->ternary.then_expr, false) && sc_require_cstr(tc, e->ternary.else_expr, false);
    }
    const ScCstrProof *proof = sc_local_cstr(tc, e);
    if (proof == nullptr || (crt_only && !proof->from_crt)) return false;
    if (tc->unevaluated) return true;
    ScCstrUse *use = sc_arena_alloc(tc->ctx->arena, ScCstrUse);
    *use = (ScCstrUse){ .proof = proof, .span = e->span, .next = tc->cstr_uses };
    tc->cstr_uses = use;
    return true;
}


/* ADR 0010: a mutex stays where it was initialized. A copy would be a second
 * mutex, or bring a locked state along; a write would release a held one. */
static void sc_mutex_moves(ScTypeChecker *tc, const ScType *type, ScSpan span) {
    if (!sc_type_holds_mutex(type)) return;
    sc_diag_emit(tc->ctx->diag, SC_DIAG_ERROR, "SC0703", span,
                 "a value that holds a ScMutex cannot be copied, moved or overwritten", nullptr, 0,
                 "a mutex protects data only while it stays the same object",
                 "initialize it in place with a brace initializer and pass its address");
}

/* A manual lock or unlock is followed by the name of its mutex (check/lockck.c),
 * so it must be clear here which mutex that is. A field is never the global
 * mutex that a contract names. */
static bool sc_names_mutex(const ScTypeChecker *tc, const ScExpr *arg) {
    bool is_amp = arg->kind == SC_EXPR_UNARY && arg->unary.op == SC_TOK_AMP;
    const ScExpr *mutex = is_amp ? arg->unary.operand : nullptr;
    bool is_member = mutex != nullptr && mutex->kind == SC_EXPR_MEMBER;
    bool is_ident = mutex != nullptr && mutex->kind == SC_EXPR_IDENT;
    bool ident_found = is_ident && sc_lookup_sym_scoped(tc, mutex->ident) != nullptr;
    return tc_names_mutex(is_amp, is_member, is_ident, ident_found);
}

static void sc_check_manual_lock(ScTypeChecker *tc, const ScExpr *call, const ScBuiltin *row) {
    if (call->call.arg_count == 0 || sc_names_mutex(tc, call->call.args[0])) return;
    char msg[128];
    snprintf(msg, sizeof msg, "%s needs the address of a named mutex, such as &mutex or &object.mutex", row->name);
    sc_diag_emit(tc->ctx->diag, SC_DIAG_ERROR, "SC0703", call->call.args[0]->span, msg, nullptr, 0,
                 "through a pointer it could lock or release a mutex that a caller holds",
                 "use `ScLockGuard guard = sc_lock_acquire(pointer);`, which releases only what it acquired");
}

/*
 * M5d: the operand of `=`, every compound assignment and `++`/`--` must be a
 * modifiable lvalue (C 6.5.16p2, 6.5.2.4p1), checked after the operand is
 * typed. Before v5.3.0 none of this was checked for compound assignments or
 * `++`/`--`, and lvalue-ness and const were not checked at all:
 *   - `s.len += 1000` on a slice widened it past its buffer, so the next
 *     index read out of bounds in safe code on Backend A and native (only
 *     the Fil-C oracle stopped it);
 *   - `cb.len += 5` and `v.tag++` bypassed the counted_by (SC0503) and
 *     tagged-union (SC0502) locks that only `=` enforced;
 *   - `(a && b) -= 3`, `3++` and `f() = 2` reached the native back end with
 *     no destination and crashed the encoder (found by the extended fuzz);
 *   - writes to `const` objects compiled natively.
 */
static void sc_check_write_target(ScTypeChecker *tc, const ScExpr *t, ScSpan span) {
    if (t == nullptr || t->ty == nullptr || t->ty == tc->ctx->ty_error) return;
    sc_mutex_moves(tc, t->ty, span);
    struct TcWriteIn in = {
        .target_kind = (enum TcTypeKind)t->ty->kind,
        .target_is_const = sc_type_quals(t->ty).is_const,
        .target_has_const_member = t->ty->kind == SC_TY_STRUCT && t->ty->record->has_const_member,
        .is_lvalue = sc_is_lvalue(t),
        .is_ident = t->kind == SC_EXPR_IDENT,
        .is_index = t->kind == SC_EXPR_INDEX,
        .index_base_is_const_slice = t->kind == SC_EXPR_INDEX &&
                                     t->index.base->ty != nullptr &&
                                     t->index.base->ty->kind == SC_TY_SLICE &&
                                     t->index.base->ty->slice.is_const_elem,
        .is_member = t->kind == SC_EXPR_MEMBER,
        .member_base_kind = TC_TY_ERROR,
    };
    if (t->kind == SC_EXPR_IDENT) {
        const ScSymEntry *sym = sc_lookup_sym_scoped(tc, t->ident);
        in.ident_found = sym != nullptr;
        in.ident_has_type = sym != nullptr && sym->type != nullptr;
        in.ident_type_kind = in.ident_has_type ? (enum TcTypeKind)sym->type->kind : TC_TY_ERROR;
        in.ident_is_const = sym != nullptr && sym->is_const;
        in.ident_is_static_storage = sym != nullptr && sym->is_static_storage;
    }
    if (t->kind == SC_EXPR_MEMBER) {
        const ScType *bt = t->member.base->ty;
        if (bt != nullptr && bt->kind == SC_TY_PTR) bt = bt->ptr.inner;
        if (bt != nullptr) {
            in.member_base_kind = (enum TcTypeKind)bt->kind;
            if (bt->kind == SC_TY_STRUCT) {
                const ScStructInfo *si = bt->record;
                ScSymId fname = t->member.field;
                in.member_is_tagged_tag = si->is_tagged_union && fname == si->tagged_by;
                for (size_t fi = 0; fi < si->field_count; ++fi) {
                    if (si->fields[fi].name == fname && si->fields[fi].is_count_locked) {
                        in.member_is_count_locked = true;
                        break;
                    }
                }
            }
        }
    }
    enum TcWriteErr err = tc_check_write_target(in);
    switch (err) {
        case TC_WRITE_OK:
            return;
        case TC_WRITE_CONST_OBJECT:
            sc_diag_error(tc->ctx->diag, "SC0229", span, "cannot assign to a const object");
            return;
        case TC_WRITE_NOT_LVALUE:
            sc_diag_error(tc->ctx->diag, "SC0229", span, "assignment target is not a modifiable lvalue");
            return;
        case TC_WRITE_CONST_MEMBER:
            sc_diag_error(tc->ctx->diag, "SC0229", span, "cannot assign to a record that has a const member");
            return;
        case TC_WRITE_CONST_SLICE_ELEM:
            sc_diag_error(tc->ctx->diag, "SC0229", span, "cannot assign through a slice of const elements");
            return;
        case TC_WRITE_SLICE_META:
            sc_diag_error(tc->ctx->diag, "SC0230", span,
                          "a slice's length and pointer are read-only; re-slice (`s = s[lo..hi]`) instead");
            return;
        case TC_WRITE_TAGGED_LOCK:
            sc_diag_error(tc->ctx->diag, "SC0502", span,
                          "cannot directly mutate tagged-union tag field; assign the whole struct atomically");
            return;
        case TC_WRITE_COUNT_LOCK:
            sc_diag_error(tc->ctx->diag, "SC0503", span,
                          "cannot independently mutate counted_by/sized_by pointer or length field in Safe C23");
            return;
        case TC_WRITE_TAGGED_AND_COUNT_LOCK:
            sc_diag_error(tc->ctx->diag, "SC0502", span,
                          "cannot directly mutate tagged-union tag field; assign the whole struct atomically");
            sc_diag_error(tc->ctx->diag, "SC0503", span,
                          "cannot independently mutate counted_by/sized_by pointer or length field in Safe C23");
            return;
    }
}

/* A field designator sets the position for the next positional initializer. */
static size_t sc_init_field(const ScStructInfo *record, ScSymId name, size_t *next) {
    size_t n = record->field_count;
    struct TcFieldMeta stack[64];
    struct TcFieldMeta *meta = n <= 64U ? stack : malloc(n * sizeof(*meta));
    if (n > 0U && meta == nullptr) abort();
    for (size_t i = 0U; i < n; ++i) {
        meta[i] = (struct TcFieldMeta){
            .name = record->fields[i].name,
            .is_bitfield = record->fields[i].is_bitfield,
            .is_union_variant = record->fields[i].is_union_variant,
            .zero_invalid = false,
            .when_val = record->fields[i].when_val,
        };
    }
    struct TcInitFieldOut res = tc_init_field(
        (sc_slice_c_struct_TcFieldMeta){ .ptr = meta, .len = n }, name, *next);
    if (meta != stack) free(meta);
    *next = res.next;
    return res.field;
}

/* Materialize implicit braces for subarrays so the checker and native
 * initializer use the same element boundaries. */
static void sc_group_array_items(ScTypeChecker *tc, ScExpr *list, const ScType *array,
                                 ScInitItem *items, size_t count, size_t *pos) {
    ScDiagEngine *diag = tc->ctx->diag;
    if (!sc_recursion_enter(diag, list->span)) return;
    size_t capacity = count - *pos;
    if (capacity > array->array.len) capacity = (size_t)array->array.len;
    const ScType *elem = array->array.elem;
    list->init_list.count = 0;
    if (elem == nullptr || elem->kind != SC_TY_ARRAY) {
        list->init_list.items = items + *pos;
        list->init_list.count = capacity;
        *pos += capacity;
    } else {
        list->init_list.items = sc_arena_alloc_array(tc->ctx->arena, ScInitItem, capacity);
        while (list->init_list.count < capacity && *pos < count && !diag->recursion_limit_exceeded) {
            ScInitItem item = items[*pos];
            if (item.value->kind == SC_EXPR_INIT_LIST) {
                ++*pos;
            } else {
                ScExpr *sub = sc_arena_alloc(tc->ctx->arena, ScExpr);
                sub->kind = SC_EXPR_INIT_LIST;
                sub->span = item.span;
                size_t start = *pos;
                sc_group_array_items(tc, sub, elem, items, count, pos);
                if (*pos == start) break;
                item.value = sub;
            }
            list->init_list.items[list->init_list.count++] = item;
        }
    }
    sc_recursion_leave(diag);
}

static bool sc_check_array_initializer(ScTypeChecker *tc, ScExpr *list, const ScType *type) {
    ScInitItem *items = list->init_list.items;
    size_t count = list->init_list.count;
    size_t accepted = count > type->array.len ? (size_t)type->array.len : count;
    if (type->array.elem->kind == SC_TY_ARRAY) {
        for (size_t i = 0; i < count; ++i) {
            if (items[i].value->kind != SC_EXPR_INIT_LIST) {
                accepted = 0;
                sc_group_array_items(tc, list, type, items, count, &accepted);
                break;
            }
        }
    }
    if (accepted == count) return true;
    sc_diag_error(tc->ctx->diag, "SC0234", items[accepted].span, "too many elements in array initializer");
    return false;
}

static ScType *sc_check_expr_impl(ScTypeChecker *tc, ScExpr *e, ScType *init_type);
static bool sc_eval_const_int(ScTypeChecker *tc, const ScExpr *e, int64_t *out);
static bool sc_fold_tag(ScTypeChecker *tc, const ScExpr *e, int64_t *out);
static bool sc_static_value(ScTypeChecker *tc, const ScType *type, const ScExpr *init, uint64_t *bits, bool *narrows);
static void sc_static_bitfield(const ScTypeChecker *tc, const ScStructField *field, ScExpr *init);

/* Assignable as far as typeck decides: a _Nullable value going into a
 * non-nullable pointer must match in every other way (pointee, const,
 * ownership), and flowck then requires it narrowed (SC0505). With `decay`
 * (a call argument), an array passes as a borrowed, non-null pointer to its
 * first element, whose constness it keeps. */
static bool sc_assignable_but_null(const ScType *dst, const ScType *src, bool decay) {
    if (dst == nullptr || src == nullptr) return false;
    return tc_is_assignable(tc_assign_in(dst, src, true, decay));
}

/* A value initializing a slot of type `dst` (a variable, a
 * global, or one item of a brace initializer at any depth) must be assignable
 * to it. A nullable pointer to the same type is left to flowck, which accepts
 * it once narrowed. */
/* An _Owned pointer or slice going into a borrowed slot of the same kind. */
static bool sc_owner_into_borrow(const ScType *dst, const ScType *src) {
    if (dst == nullptr || src == nullptr) return false;
    return tc_owner_into_borrow(tc_type_desc(dst), tc_type_desc(src));
}

static const char SC_OWNER_INTO_BORROW[] =
    "an _Owned value does not convert to a borrow; lend it with &*p, or s[0..s.len] for a slice";

static void sc_check_init_value(ScTypeChecker *tc, const ScType *dst, const ScType *src, ScSpan span) {
    if (sc_assignable_but_null(dst, src, false)) return;
    sc_diag_error(tc->ctx->diag, "SC0214", span,
                  sc_owner_into_borrow(dst, src) ? SC_OWNER_INTO_BORROW : "incompatible initializer type");
}

/* A call argument initializes its parameter, so it is checked the same way;
 * an array argument decays to a pointer to its first element. Arguments past
 * the parameters of a variadic function are not checked here. */
static bool sc_place_projects_into_cell(const ScExpr *e) {
    for (const ScExpr *cur = e; cur != nullptr;) {
        if (cur->kind == SC_EXPR_MEMBER) {
            const ScType *bt = cur->member.base->ty;
            if (cur->member.is_arrow && bt != nullptr && bt->kind == SC_TY_PTR) {
                bt = bt->ptr.inner;
            }
            if (bt != nullptr && bt->kind == SC_TY_STRUCT &&
                bt->record != nullptr && bt->record->is_cell) {
                return true;
            }
            cur = cur->member.base;
        } else if (cur->kind == SC_EXPR_INDEX) {
            cur = cur->index.base;
        } else {
            break;
        }
    }
    return false;
}

static bool sc_type_holds_pointer(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_ARRAY) return sc_type_holds_pointer(t->array.elem);
    if (t->kind != SC_TY_STRUCT) return t->kind == SC_TY_PTR || t->kind == SC_TY_SLICE;
    for (size_t f = 0; f < t->record->field_count; ++f) {
        if (sc_type_holds_pointer(t->record->fields[f].type)) return true;
    }
    return false;
}

/* The callee could keep a pointer argument, in its result or through another
 * parameter. */
static bool sc_call_may_keep_pointer(const ScType *fty) {
    if (sc_type_holds_pointer(fty->func.ret)) return true;
    for (size_t p = 0; p < fty->func.param_count; ++p) {
        const ScType *t = fty->func.params[p];
        if (t == nullptr) continue;
        if (t->kind == SC_TY_PTR && sc_type_holds_pointer(t->ptr.inner)) return true;
        if (t->kind == SC_TY_ARRAY && sc_type_holds_pointer(t->array.elem)) return true;
        if (t->kind == SC_TY_SLICE && sc_type_holds_pointer(t->slice.elem)) return true;
        if (t->kind == SC_TY_STRUCT && sc_type_holds_pointer(t)) return true;
    }
    return false;
}

static void sc_check_call_args(ScTypeChecker *tc, const ScExpr *call, const ScType *fty) {
    enum TcCallArityErr arity = tc_check_call_arity(fty->func.is_variadic,
                                                    call->call.arg_count,
                                                    fty->func.param_count);
    if (arity != TC_ARITY_OK) {
        sc_diag_error(tc->ctx->diag, "SC0214", call->span,
                      arity == TC_ARITY_TOO_FEW
                          ? "too few arguments in function call"
                          : "too many arguments in function call");
    }
    for (size_t i = 0; i < call->call.arg_count; ++i) {
        const ScType *type = call->call.args[i]->ty;
        if (type != nullptr && type->kind == SC_TY_STRUCT) sc_mutex_moves(tc, type, call->call.args[i]->span);
    }
    bool may_keep = sc_call_may_keep_pointer(fty);
    for (size_t i = 0; i < call->call.arg_count && i < fty->func.param_count; ++i) {
        const ScExpr *arg = call->call.args[i];
        const ScType *param = fty->func.params[i];
        if (arg->ty == nullptr || arg->ty->kind == SC_TY_ERROR || param == nullptr) continue;
        bool stdout_ok = false;
        if (i == 0 && (fty == tc->stdout_type || fty == tc->stderr_type) &&
            call->call.extent_check != nullptr) {
            ScType byte = { .kind = SC_TY_PRIM, .prim = SC_PRIM_U8, .is_const = true };
            ScType bytes = { .kind = SC_TY_PTR, .ptr.inner = &byte };
            stdout_ok = sc_assignable_but_null(&bytes, arg->ty, true);
        }
        bool is_arr = arg->ty->kind == SC_TY_ARRAY;
        enum TcCallArgErr err = tc_check_call_arg((struct TcCallArgIn){
            .assign = tc_assign_in(param, arg->ty, true, true),
            .projects_into_cell = is_arr && sc_place_projects_into_cell(arg),
            .is_stored_array = !is_arr || sc_is_stored_array(arg),
            .call_may_keep_pointer = may_keep,
            .stdout_byte_fallback_ok = stdout_ok,
        });
        switch (err) {
            case TC_CARG_OK:
                break;
            case TC_CARG_CELL_ARRAY_PTR:
                sc_diag_error(tc->ctx->diag, "SC0704", arg->span,
                              "cannot form a pointer into a [[sc::cell]]'s inner array storage");
                break;
            case TC_CARG_RVALUE_ARRAY_ESCAPE:
                sc_diag_error(tc->ctx->diag, "SC0229", arg->span,
                              "this array is an rvalue, and the function could keep a pointer to it");
                break;
            case TC_CARG_STDOUT_BYTE_ARG:
                call->call.extent_check->stdout_byte_arg = true;
                break;
            case TC_CARG_OWNER_INTO_BORROW:
                sc_diag_error(tc->ctx->diag, "SC0214", arg->span, SC_OWNER_INTO_BORROW);
                break;
            case TC_CARG_INCOMPATIBLE:
                sc_diag_error(tc->ctx->diag, "SC0214", arg->span, "incompatible argument type");
                break;
        }
    }
}

/* A value of this type left as all zero bytes would break a promise safe code
 * relies on: it holds a non-nullable pointer by value somewhere. A tagged
 * union's zero tag selects the variants that count; a plain union holds no
 * promise for its members. */
static bool sc_zero_is_invalid(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_PTR) return !t->ptr.is_nullable;
    if (t->kind == SC_TY_ARRAY) return t->array.len > 0 && sc_zero_is_invalid(t->array.elem);
    if (t->kind != SC_TY_STRUCT || t->record->is_union) return false;
    const ScStructInfo *r = t->record;
    for (size_t f = 0; f < r->field_count; ++f) {
        const ScStructField *fd = &r->fields[f];
        if (fd->is_union_variant && (!r->is_tagged_union || fd->when_val != 0)) continue;
        if (sc_zero_is_invalid(fd->type)) return true;
    }
    return false;
}

static void sc_reject_zeroed(ScTypeChecker *tc, const ScType *t, ScSpan span, const char *what) {
    if (!sc_zero_is_invalid(t)) return;
    char msg[192];
    snprintf(msg, sizeof msg, "%s would be left zeroed, but it holds a non-nullable pointer; initialize it", what);
    sc_diag_error(tc->ctx->diag, "SC0214", span, msg);
}

/* A brace initializer leaves no non-nullable pointer zeroed:
 * not an omitted field, an element past the last one given, or the scalar of
 * an empty `{}`. Nested lists are checked as they are typed. A tagged union's
 * variants are sc_check_tagged_init's. */
static void sc_check_init_omissions(ScTypeChecker *tc, const ScExpr *list, const ScType *type, const bool *covered) {
    if (type == nullptr) return;
    size_t count = list->init_list.count;
    bool zero_inv = type->kind == SC_TY_ARRAY
                        ? (type->array.elem != nullptr && sc_zero_is_invalid(type->array.elem))
                        : (type->kind == SC_TY_STRUCT ? false : sc_zero_is_invalid(type));
    enum TcInitOmitKind kind = tc_check_init_omission_kind(
        (enum TcTypeKind)type->kind,
        type->kind == SC_TY_STRUCT && type->record->is_union,
        type->kind == SC_TY_ARRAY && type->array.elem != nullptr,
        type->kind == SC_TY_ARRAY ? type->array.len : 0ULL,
        count, zero_inv);
    if (kind == TC_OMIT_ARRAY_TAIL) {
        sc_reject_zeroed(tc, type->array.elem, list->span, "an array element past the last one given");
        return;
    }
    if (kind == TC_OMIT_EMPTY_SCALAR) {
        sc_reject_zeroed(tc, type, list->span, "the initialized value");
        return;
    }
    if (kind != TC_OMIT_STRUCT_FIELDS) return;

    const ScStructInfo *r = type->record;
    size_t n = r->field_count;
    if (n == 0U) return;
    struct TcFieldMeta meta_stack[64];
    uint8_t cov_stack[64];
    uint8_t rej_stack[64];
    struct TcFieldMeta *meta = n <= 64U ? meta_stack : malloc(n * sizeof(*meta));
    uint8_t *cov = n <= 64U ? cov_stack : malloc(n * sizeof(*cov));
    uint8_t *rej = n <= 64U ? rej_stack : malloc(n * sizeof(*rej));
    if (meta == nullptr || cov == nullptr || rej == nullptr) abort();
    for (size_t f = 0U; f < n; ++f) {
        meta[f] = (struct TcFieldMeta){
            .name = r->fields[f].name,
            .is_bitfield = r->fields[f].is_bitfield,
            .is_union_variant = r->fields[f].is_union_variant,
            .zero_invalid = sc_zero_is_invalid(r->fields[f].type),
            .when_val = r->fields[f].when_val,
        };
        cov[f] = covered[f] ? 1U : 0U;
    }
    size_t rejected = tc_find_omitted_fields(
        (sc_slice_c_struct_TcFieldMeta){ .ptr = meta, .len = n },
        (sc_slice_c_uint8_t){ .ptr = cov, .len = n },
        (sc_slice_uint8_t){ .ptr = rej, .len = n });
    if (rejected > 0U) {
        for (size_t f = 0U; f < n; ++f) {
            if (rej[f] == 0U) continue;
            char what[128];
            snprintf(what, sizeof what, "field `%s`", sc_intern_str(tc->ctx->intern, r->fields[f].name));
            sc_reject_zeroed(tc, r->fields[f].type, list->span, what);
        }
    }
    if (meta != meta_stack) free(meta);
    if (cov != cov_stack) free(cov);
    if (rej != rej_stack) free(rej);
}

/* A tagged union built in Safe C23 names its active variant with a
 * constant tag (0 when none is given) and initializes no other variant, so
 * drop glue and variant checks never dispatch on a forged tag. A variant left
 * zeroed must be able to hold zero: not a non-nullable owned pointer. */
static void sc_check_tagged_init(ScTypeChecker *tc, const ScExpr *list, const ScStructInfo *r) {
    ScDiagEngine *diag = tc->ctx->diag;
    size_t nf = r->field_count;
    size_t ni = list->init_list.count;
    struct TcFieldMeta meta_stack[64];
    struct TcInitItemDesc item_stack[64];
    struct TcFieldMeta *meta = nf <= 64U ? meta_stack : malloc(nf * sizeof(*meta));
    struct TcInitItemDesc *items = ni <= 64U ? item_stack : malloc(ni * sizeof(*items));
    if ((nf > 0U && meta == nullptr) || (ni > 0U && items == nullptr)) abort();
    for (size_t f = 0U; f < nf; ++f) {
        meta[f] = (struct TcFieldMeta){
            .name = r->fields[f].name,
            .is_bitfield = r->fields[f].is_bitfield,
            .is_union_variant = r->fields[f].is_union_variant,
            .zero_invalid = sc_zero_is_invalid(r->fields[f].type),
            .when_val = r->fields[f].when_val,
        };
    }
    for (size_t i = 0U; i < ni; ++i) {
        items[i] = (struct TcInitItemDesc){ .destination = list->init_list.items[i].destination };
    }
    struct TcTaggedScanOut scan = tc_tagged_init_scan(
        (sc_slice_c_struct_TcFieldMeta){ .ptr = meta, .len = nf },
        r->tagged_by,
        (sc_slice_c_struct_TcInitItemDesc){ .ptr = items, .len = ni });
    if (scan.err == TC_TINIT_MULTI_VARIANT) {
        sc_diag_error(diag, "SC0504", list->init_list.items[scan.bad_item_idx].span,
                      "a tagged-union initializer may set only one variant");
        if (meta != meta_stack) free(meta);
        if (items != item_stack) free(items);
        return;
    }
    int64_t tag = 0;
    bool tag_ok = !scan.has_tag_item || sc_fold_tag(tc, list->init_list.items[scan.tag_item_idx].value, &tag);
    struct TcTaggedVerifyOut ver = tc_tagged_init_verify(
        (sc_slice_c_struct_TcFieldMeta){ .ptr = meta, .len = nf },
        scan.has_tag_item, tag_ok, tag, scan.has_variant, scan.variant_field_idx);
    if (meta != meta_stack) free(meta);
    if (items != item_stack) free(items);

    if (ver.err == TC_TINIT_NON_CONST_TAG) {
        sc_diag_error(diag, "SC0504", list->init_list.items[scan.tag_item_idx].span,
                      "a tagged union's tag must be a constant in Safe C23; assign a whole value per tag instead");
    } else if (ver.err == TC_TINIT_VARIANT_MISMATCH) {
        sc_diag_error(diag, "SC0504", list->init_list.items[scan.variant_item_idx].span,
                      "this variant is not the one the initializer's tag selects");
    } else if (ver.err == TC_TINIT_ZERO_INVALID_VARIANT) {
        for (size_t k = 0U; k < ver.zero_invalid_count; ++k) {
            sc_diag_error(diag, "SC0504", list->span,
                          "the active variant holds a non-nullable pointer and would be left zeroed; initialize it");
        }
    }
}

static bool sc_generic_type_known(const ScType *type) {
    if (type == nullptr || type->kind == SC_TY_ERROR) return false;
    if (type->is_restrict && (type->kind != SC_TY_PTR || type->ptr.inner == nullptr ||
                              type->ptr.inner->kind == SC_TY_FUNC)) return false;
    switch (type->kind) {
        case SC_TY_PTR: return sc_generic_type_known(type->ptr.inner);
        case SC_TY_ARRAY: return sc_generic_type_known(type->array.elem);
        case SC_TY_SLICE: return sc_generic_type_known(type->slice.elem);
        case SC_TY_FUNC:
            if (!sc_generic_type_known(type->func.ret)) return false;
            for (size_t i = 0; i < type->func.param_count; ++i) {
                if (!sc_generic_type_known(type->func.params[i])) return false;
            }
            return true;
        default: return true;
    }
}

static ScType *sc_check_unevaluated(ScTypeChecker *tc, ScExpr *expr) {
    bool was_unevaluated = tc->unevaluated;
    bool was_callee = tc->checking_callee;
    tc->unevaluated = true;
    tc->checking_callee = false;
    ScType *type = sc_check_expr(tc, expr);
    tc->checking_callee = was_callee;
    tc->unevaluated = was_unevaluated;
    return type;
}

static bool sc_resolve_generic(ScTypeChecker *tc, ScExpr *e);

static bool sc_select_generic(ScTypeChecker *tc, ScExpr *e) {
    ScDiagEngine *diag = tc->ctx->diag;
    const ScTargetInfo *target = tc->ctx->target;
    ScType *control = sc_check_unevaluated(tc, e->generic.control);
    if (control == tc->ctx->ty_error || diag->recursion_limit_exceeded) return false;
    if (!sc_generic_type_known(control)) {
        sc_diag_error(diag, "SC0244", e->span, "_Generic controlling expression has an unresolved type");
        return false;
    }
    ScType converted = sc_ctype_value_type(target, tc->ctx->diag, e->generic.control);
    converted.is_const = converted.is_volatile = false;
    converted.is_restrict = false;
    ScType element;
    if (control->kind == SC_TY_ARRAY) {
        element = *control->array.elem;
        element.is_const |= control->is_const;
        element.is_volatile |= control->is_volatile;
        converted = (ScType){ .kind = SC_TY_PTR, .ptr.inner = &element };
    } else if (control->kind == SC_TY_FUNC) {
        converted = (ScType){ .kind = SC_TY_PTR, .ptr.inner = control };
    }

    size_t count = e->generic.count;
    ScType **types = sc_arena_alloc_array(tc->ctx->arena, ScType *, count);
    struct TcGenericAssoc assoc_stack[8];
    enum TcGenericAssocErr err_stack[8];
    uint8_t bad_incomp_stack[8];
    uint8_t mat_stack[64];
    if (count > 8U && count > SIZE_MAX / count) abort();
    size_t mat_len = count * count;
    struct TcGenericAssoc *assocs = count <= 8U ? assoc_stack : malloc(count * sizeof(*assocs));
    enum TcGenericAssocErr *assoc_errs = count <= 8U ? err_stack : malloc(count * sizeof(*assoc_errs));
    uint8_t *bad_incomp = count <= 8U ? bad_incomp_stack : malloc(count * sizeof(*bad_incomp));
    uint8_t *mat = count <= 8U ? mat_stack : malloc(mat_len * sizeof(*mat));
    if ((count > 0U && (assocs == nullptr || assoc_errs == nullptr || bad_incomp == nullptr)) ||
        (mat_len > 0U && mat == nullptr)) abort();
    if (mat_len > 0U) memset(mat, 0, mat_len);

    for (size_t i = 0U; i < count; ++i) {
        const ScGenericAssociation *item = &e->generic.associations[i];
        bad_incomp[i] = 0U;
        if (item->type == nullptr) {
            types[i] = nullptr;
            assocs[i] = (struct TcGenericAssoc){
                .is_default = true, .type_valid = false, .matches_control = false,
            };
            continue;
        }
        ScType *type = sc_resolve_type(tc, item->type);
        if (!sc_complete_object_type(tc, type) || !sc_generic_type_known(type)) {
            types[i] = nullptr;
            bad_incomp[i] = type != tc->ctx->ty_error ? 1U : 0U;
            assocs[i] = (struct TcGenericAssoc){
                .is_default = false, .type_valid = false, .matches_control = false,
            };
            continue;
        }
        types[i] = type;
        for (size_t j = 0U; j < i; ++j) {
            if (types[j] != nullptr && sc_ctype_generic_compatible(target, type, types[j])) {
                mat[i * count + j] = 1U;
            }
        }
        assocs[i] = (struct TcGenericAssoc){
            .is_default = false,
            .type_valid = true,
            .matches_control = sc_ctype_generic_compatible(target, &converted, type),
        };
    }

    struct TcGenericPlan plan = tc_select_generic_plan(
        (sc_slice_c_struct_TcGenericAssoc){ .ptr = assocs, .len = count },
        (sc_slice_c_uint8_t){ .ptr = mat, .len = mat_len },
        (sc_slice_enum_TcGenericAssocErr){ .ptr = assoc_errs, .len = count });

    for (size_t i = 0U; i < count; ++i) {
        const ScGenericAssociation *item = &e->generic.associations[i];
        if (bad_incomp[i] != 0U) {
            sc_diag_error(diag, "SC0244", item->span, "_Generic association requires a complete object type");
        } else if (assoc_errs[i] == TC_GEN_AERR_DUP_DEFAULT) {
            sc_diag_error(diag, "SC0242", item->span, "duplicate default in _Generic");
        } else if (assoc_errs[i] == TC_GEN_AERR_DUP_TYPE) {
            sc_diag_error(diag, "SC0242", item->span, "duplicate compatible type in _Generic");
        } else if (assoc_errs[i] == TC_GEN_AERR_MULTI_MATCH) {
            sc_diag_error(diag, "SC0242", item->span, "multiple _Generic associations match the controlling type");
        }
    }
    if (assocs != assoc_stack) free(assocs);
    if (assoc_errs != err_stack) free(assoc_errs);
    if (bad_incomp != bad_incomp_stack) free(bad_incomp);
    if (mat != mat_stack) free(mat);

    if (!plan.ok) {
        if (plan.no_match) {
            sc_diag_error(diag, "SC0243", e->span, "_Generic has no matching association or default");
        }
        return false;
    }
    ScExpr *selected = e->generic.associations[plan.selected_idx].expr;
    bool valid = true;
    for (size_t i = 0; i < count; ++i) {
        ScExpr *arm = e->generic.associations[i].expr;
        if (arm != selected && sc_check_unevaluated(tc, arm) == tc->ctx->ty_error) valid = false;
    }
    if (!valid || !sc_resolve_generic(tc, selected)) return false;

    /* Preserve lvalues and function designators. Check the result in the
     * original context so MIR and both backends see the same expression. */
    *e = *selected;
    return true;
}

static bool sc_resolve_generic(ScTypeChecker *tc, ScExpr *e) {
    if (e->kind != SC_EXPR_GENERIC) return true;
    ScDiagEngine *diag = tc->ctx->diag;
    if (!sc_recursion_enter(diag, e->span)) return false;
    bool resolved = sc_select_generic(tc, e);
    sc_recursion_leave(diag);
    return resolved;
}

static ScType *sc_check_expr_as(ScTypeChecker *tc, ScExpr *e, ScType *init_type) {
    if (e == nullptr) return tc->ctx->ty_void;
    ScDiagEngine *diag = tc->ctx->diag;
    if (!sc_recursion_enter(diag, e->span)) {
        e->ty = tc->ctx->ty_error;
        return e->ty;
    }
    ScExpr *outer = tc->full_expr;
    if (outer == nullptr) tc->full_expr = e;
    ScType *result = sc_resolve_generic(tc, e) ? sc_check_expr_impl(tc, e, init_type) : tc->ctx->ty_error;
    tc->full_expr = outer;
    sc_recursion_leave(diag);
    e->ty = sc_check_resolved_type(tc, result, e->span);
    return e->ty;
}

/* Static text as byte slices
 *
 * A string literal is a `const char *` until something expects a byte slice.
 * It then becomes a `const uint8_t[_Slice]` over a static array of its exact
 * bytes, without the terminating NUL. A checked `argv[i]` does the same over
 * the argument itself, which lives as long as the program, measuring it at
 * that point. Later passes tell the two forms apart by the type of the
 * SC_EXPR_STR or SC_EXPR_INDEX node. */
static bool sc_is_byte_slice(const ScType *t) {
    return t != nullptr && t->kind == SC_TY_SLICE && t->slice.elem != nullptr &&
           t->slice.elem->kind == SC_TY_PRIM && t->slice.elem->prim == SC_PRIM_U8;
}

/* A string literal, a checked `argv[i]`, or a conditional that only selects between them. */
static bool sc_is_static_text(const ScExpr *e) {
    if (e->ty == nullptr || e->ty->kind != SC_TY_PTR) return false;
    if (e->kind == SC_EXPR_STR || sc_crt_string(e)) return true;
    return e->kind == SC_EXPR_TERNARY && sc_is_static_text(e->ternary.then_expr) &&
           sc_is_static_text(e->ternary.else_expr);
}

static ScType *sc_text_to_bytes(ScTypeChecker *tc, ScExpr *e) {
    ScType *type = sc_arena_alloc(tc->ctx->arena, ScType);
    type->kind = SC_TY_SLICE;
    type->slice.elem = sc_make_prim(tc->ctx->arena, SC_PRIM_U8, true);
    type->slice.is_const_elem = true;
    if (e->kind == SC_EXPR_TERNARY) {
        const ScType *then_type = sc_text_to_bytes(tc, e->ternary.then_expr);
        const ScType *else_type = sc_text_to_bytes(tc, e->ternary.else_expr);
        if (then_type == tc->ctx->ty_error || else_type == tc->ctx->ty_error) type = tc->ctx->ty_error;
    } else if (e->kind == SC_EXPR_STR && e->str_inexact) {
        sc_diag_error(tc->ctx->diag, "SC0214", e->span,
                      "this string has an escape without an exact byte value; write each such byte as \\xNN");
        type = tc->ctx->ty_error;
    } else if (tc->initializing_static && !tc->unevaluated) {
        sc_diag_error(tc->ctx->diag, "SC0214", e->span, e->kind == SC_EXPR_STR
                      ? "a string literal cannot initialize a slice with static storage; return it from a function"
                      : "a program argument cannot initialize a slice with static storage");
        type = tc->ctx->ty_error;
    }
    e->ty = type;
    return type;
}

/* The type of the checked expression `e` in a slot of type `want`. */
static ScType *sc_adopt_text(ScTypeChecker *tc, ScExpr *e, const ScType *want) {
    if (e == nullptr || !sc_is_byte_slice(want) || !sc_is_static_text(e)) return e != nullptr ? e->ty : nullptr;
    if (!want->slice.is_const_elem || want->slice.is_owned) {
        sc_diag_error(tc->ctx->diag, "SC0214", e->span, e->kind == SC_EXPR_INDEX
                      ? "a program argument is read-only; use const uint8_t[_Slice]"
                      : "a string literal is read-only static data; use const uint8_t[_Slice]");
        e->ty = tc->ctx->ty_error;
        return e->ty;
    }
    return sc_text_to_bytes(tc, e);
}

/* sc_bytes("...") and sc_bytes(argv[i]) name the byte slice where no context
 * asks for one. A declaration of that name in the program hides it. */
static bool sc_is_bytes_call(const ScTypeChecker *tc, const ScExpr *e) {
    const ScExpr *callee = e->call.callee;
    if (callee->kind != SC_EXPR_IDENT) return false;
    const char *s = sc_intern_str(tc->ctx->intern, callee->ident);
    size_t len = sc_intern_len(tc->ctx->intern, callee->ident);
    return tc_is_bytes_call_name(
        (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)s, .len = len },
        true, sc_lookup_sym_scoped(tc, callee->ident) != nullptr);
}

static ScType *sc_check_bytes_call(ScTypeChecker *tc, ScExpr *e) {
    ScExpr *text = e->call.arg_count == 1 ? e->call.args[0] : nullptr;
    if (text != nullptr && !sc_resolve_generic(tc, text)) return tc->ctx->ty_error;
    if (text != nullptr && text->kind == SC_EXPR_INDEX && sc_check_expr(tc, text) == tc->ctx->ty_error) {
        return tc->ctx->ty_error;
    }
    if (!tc_check_bytes_call_arg(e->call.arg_count,
                                 text != nullptr && text->kind == SC_EXPR_STR,
                                 text != nullptr && sc_crt_string(text))) {
        sc_diag_error(tc->ctx->diag, "SC0225", e->span,
                      "sc_bytes requires exactly one string literal or program argument, argv[i]");
        return tc->ctx->ty_error;
    }
    ScSpan span = e->span;
    *e = *text;
    e->span = span;
    return sc_text_to_bytes(tc, e);
}

static ScType *sc_auto_type(ScTypeChecker *tc, const ScExpr *init, ScType *type);

static ScType *sc_check_initializer(ScTypeChecker *tc, ScExpr *e, ScType *init_type) {
    ScType *type = sc_check_expr_as(tc, e, init_type);
    if (e != nullptr) type = sc_adopt_text(tc, e, init_type);
    if (e != nullptr && e->kind != SC_EXPR_INIT_LIST) sc_mutex_moves(tc, type, e->span);
    if (init_type == nullptr || sc_type_is_owned(init_type)) sc_plan_temporary_move(tc, e);
    if (tc->initializing_static && !tc->unevaluated && e != nullptr && type != nullptr) {
        const ScType *slot = init_type != nullptr ? init_type : sc_auto_type(tc, e, type);
        if (type->kind == SC_TY_SLICE) {
            /* Its type is still checked in full; sc_frontend_complete then rejects it. */
            if (tc->ctx->static_slice == nullptr) tc->ctx->static_slice = e;
        } else {
            e->has_static_bits = sc_static_value(tc, slot, e, &e->static_bits, &e->static_narrows);
        }
    }
    return type;
}

static ScType *sc_check_expr(ScTypeChecker *tc, ScExpr *e) {
    return sc_check_expr_as(tc, e, nullptr);
}

/* A static or global `const T[_Slice] a[N]` is const in its slots too, as a single
 * slice is there: every thread reads them, and none may change them. */
static ScType *sc_static_type(ScTypeChecker *tc, ScType *type, bool is_const) {
    if (!is_const || type == nullptr || type->kind != SC_TY_ARRAY || type->is_const) return type;
    return sc_clone_with_const(tc->ctx->arena, type, true);
}

/* A file-scope variable's declared type, or the one `auto` takes from its
 * initializer. Inference is limited to the initializers whose value is known
 * here and to string literals, which both backends evaluate. */
static ScType *sc_global_type(ScTypeChecker *tc, const ScDecl *d) {
    const ScAstType *declared = d->global.type;
    if (declared->kind != SC_AST_TY_AUTO) return sc_static_type(tc, sc_resolve_type(tc, declared), d->global.is_const);
    ScExpr *init = d->global.init;
    if (init == nullptr) {
        sc_diag_error(tc->ctx->diag, "SC0214", d->span, "auto variable requires an initializer");
        return tc->ctx->ty_error;
    }
    bool was_static = tc->initializing_static;
    tc->initializing_static = true;
    ScType *value = sc_check_initializer(tc, init, nullptr);
    tc->initializing_static = was_static;
    if (value == nullptr || value->kind == SC_TY_ERROR) return tc->ctx->ty_error;
    if (!init->has_static_bits && init->kind != SC_EXPR_STR) {
        sc_diag_error(tc->ctx->diag, "SC0214", init->span,
                      "file-scope `auto` needs an arithmetic constant expression or a string literal");
        return tc->ctx->ty_error;
    }
    ScType *type = sc_clone_with_const(tc->ctx->arena, sc_auto_type(tc, init, value), declared->is_const);
    return declared->is_volatile ? sc_qualify_volatile(tc->ctx->arena, type) : type;
}

/* Typedefs and record fields are checked before global initializers. An earlier
 * object can still supply its type to sizeof or its constexpr value to a bound. */
static size_t sc_earlier_global(const ScTypeChecker *tc, ScSymId name) {
    size_t n = tc->earlier_decl_count;
    if (n == 0U) return SIZE_MAX;
    struct TcGlobalKey stack[128];
    struct TcGlobalKey *keys = n <= 128U ? stack : malloc(n * sizeof(*keys));
    if (keys == nullptr) abort();
    for (size_t i = 0U; i < n; ++i) {
        const ScDecl *decl = tc->earlier_decls[i];
        keys[i] = (struct TcGlobalKey){
            .name = decl->name,
            .tu_id = decl->tu_id,
            .is_global = decl->kind == SC_DECL_GLOBAL,
            .is_static = decl->kind == SC_DECL_GLOBAL && decl->global.is_static,
        };
    }
    size_t idx = tc_lookup_earlier_global(
        (sc_slice_c_struct_TcGlobalKey){ .ptr = keys, .len = n },
        name, tc->current_tu_id);
    if (keys != stack) free(keys);
    return idx;
}

/* Integers, enums, bool, _BitInt and floating types: what casts convert
 * between and what the usual arithmetic conversions apply to. */
static bool sc_is_arithmetic(const ScTypeChecker *tc, const ScType *t) {
    return sc_ctype_of_type(tc->ctx->target, t).kind != SC_C_OTHER;
}

static bool sc_is_void(const ScType *t) {
    return t->kind == SC_TY_PRIM && t->prim == SC_PRIM_VOID;
}

/* A cast converts one arithmetic value to another, or discards any value.
 * Anything else would reinterpret bytes: a record or slice built that way can
 * hold a forged pointer or length. Arrays and functions decay to pointers. */
static void sc_check_cast(ScTypeChecker *tc, const ScType *dst, const ScType *src, ScSpan span) {
    enum TcCastErr err = tc_check_cast_rule((enum TcTypeKind)dst->kind, sc_is_void(dst),
                                            sc_is_arithmetic(tc, dst), (enum TcTypeKind)src->kind,
                                            sc_is_arithmetic(tc, src));
    if (err == TC_CAST_OK) return;
    if (err == TC_CAST_RAW_PTR) {
        sc_diag_error(tc->ctx->diag, "SC0203", span, "raw pointer cast is forbidden in safe mode");
        return;
    }
    sc_diag_error(tc->ctx->diag, "SC0214", span,
                  "a cast converts between arithmetic types only, not records, slices or arrays");
}

/* The type of `c ? a : b` when an arm is a pointer, or nullptr if the arms do
 * not mix. Either arm may be the result, so it is `_Nullable`, `_Noescape`,
 * `const` or `volatile` if one of them is, and `_Static` only if both are.
 * nullptr refers to nothing, so it leaves `_Static` alone. */
static ScType *sc_join_pointers(ScTypeChecker *tc, const ScType *a, const ScType *b) {
    ScArena *arena = tc->ctx->arena;
    bool inners_eq = (a->kind == SC_TY_PTR && b->kind == SC_TY_PTR) &&
                     sc_types_equal(a->ptr.inner, b->ptr.inner);
    struct TcJoinPtrPlan plan = tc_join_pointers_plan((struct TcJoinPtrIn){
        .a = tc_type_desc(a),
        .b = tc_type_desc(b),
        .inners_equal = inners_eq,
    });
    if (!plan.ok) return nullptr;
    const ScType *base = plan.swapped ? b : a;
    const ScType *other = plan.swapped ? a : b;
    ScType *joined = sc_arena_alloc(arena, ScType);
    *joined = *base;
    if (plan.is_nullptr_arm) {
        joined->ptr.is_nullable = true;
        return joined;
    }
    joined->ptr.is_nullable = plan.is_nullable;
    joined->ptr.is_noescape = plan.is_noescape;
    joined->ptr.is_static_lt = plan.is_static_lt;
    ScType *inner = plan.inner_from_other ? other->ptr.inner : base->ptr.inner;
    const ScType *lender = plan.lifetime_from_other ? other : base;
    joined->ptr.lifetime = lender->ptr.lifetime;
    if (plan.clone_inner_quals) {
        ScType *qualified = sc_arena_alloc(arena, ScType);
        *qualified = *inner;
        qualified->is_const = plan.new_inner_quals.is_const;
        qualified->is_volatile = plan.new_inner_quals.is_volatile;
        qualified->is_restrict = plan.new_inner_quals.is_restrict;
        inner = qualified;
    }
    joined->ptr.inner = inner;
    return joined;
}

/* The type of `c ? a : b`, or nullptr with *why set if the arms do not mix. */
static ScType *sc_join_arms(ScTypeChecker *tc, ScExpr *e, ScType *a, ScType *b, const char **why) {
    bool a_arith = sc_is_arithmetic(tc, a);
    bool b_arith = sc_is_arithmetic(tc, b);
    struct TcJoinArmsPlan plan = tc_join_arms_plan((struct TcJoinArmsIn){
        .a_kind = (enum TcTypeKind)a->kind,
        .a_prim = a->kind == SC_TY_PRIM ? (enum TcPrimKind)a->prim : TC_PRIM_VOID,
        .a_quals = tc_quals_from_sc(sc_type_quals(a)),
        .a_array_len = a->kind == SC_TY_ARRAY ? a->array.len : 0ULL,
        .a_arith = a_arith,
        .a_is_float = a_arith && sc_ctype_of_type(tc->ctx->target, a).kind == SC_C_FLOAT,
        .b_kind = (enum TcTypeKind)b->kind,
        .b_prim = b->kind == SC_TY_PRIM ? (enum TcPrimKind)b->prim : TC_PRIM_VOID,
        .b_quals = tc_quals_from_sc(sc_type_quals(b)),
        .b_array_len = b->kind == SC_TY_ARRAY ? b->array.len : 0ULL,
        .b_arith = b_arith,
        .b_is_float = b_arith && sc_ctype_of_type(tc->ctx->target, b).kind == SC_C_FLOAT,
        .array_elems_equal = a->kind == SC_TY_ARRAY && b->kind == SC_TY_ARRAY &&
                             sc_types_equal(a->array.elem, b->array.elem),
    });
    if (plan.decay_a_func) a = sc_make_ptr(tc->ctx->arena, a, false, false);
    if (plan.decay_b_func) b = sc_make_ptr(tc->ctx->arena, b, false, false);
    switch (plan.action) {
        case TC_JOIN_PTRS:
            *why = "conditional branches have incompatible pointer types";
            return sc_join_pointers(tc, a, b);
        case TC_JOIN_ERR_PTRS:
            *why = "conditional branches have incompatible pointer types";
            return nullptr;
        case TC_JOIN_ERR_ARRAY:
            *why = "conditional branches have incompatible array types";
            return nullptr;
        case TC_JOIN_ARRAY: {
            *why = "conditional branches have incompatible array types";
            ScType *joined = sc_arena_alloc(tc->ctx->arena, ScType);
            *joined = plan.array_from_b ? *b : *a;
            joined->array.len = plan.array_len;
            return joined;
        }
        case TC_JOIN_USE_A:
            *why = "conditional branches have incompatible types";
            return a;
        case TC_JOIN_COMMON_FLOAT: {
            e->ty = a;
            ScType *common = sc_arena_alloc(tc->ctx->arena, ScType);
            *common = sc_ctype_value_type(tc->ctx->target, tc->ctx->diag, e);
            return common;
        }
        case TC_JOIN_ERR_TYPES:
            *why = "conditional branches have incompatible types";
            return nullptr;
    }
    return nullptr;
}

static bool sc_is_function(const ScType *t) {
    return t->kind == SC_TY_FUNC || (t->kind == SC_TY_PTR && t->ptr.inner->kind == SC_TY_FUNC);
}

/* The type `auto` takes from its initializer: that of the value, after the
 * usual arithmetic conversions and without the qualifiers of the object it was
 * read from. A function name gives a pointer to that function. */
static ScType *sc_auto_type(ScTypeChecker *tc, const ScExpr *init, ScType *type) {
    ScArena *a = tc->ctx->arena;
    if (type->kind == SC_TY_FUNC) return sc_make_ptr(a, type, false, false);
    if (type->kind != SC_TY_ERROR && sc_is_arithmetic(tc, type)) {
        ScType *value = sc_arena_alloc(a, ScType);
        *value = sc_ctype_value_type(tc->ctx->target, tc->ctx->diag, init);
        type = value;
    }
    return sc_unqualified(a, type);
}

/* The operands of an arithmetic operator are numbers, and those of `%`, a
 * shift or a bitwise operator are integers. A record or slice let through here
 * would be read as its address: `a + 1` built a record at a forged one. */
static bool sc_check_operand(ScTypeChecker *tc, ScTokKind op, const ScType *t, ScSpan span) {
    enum TcOpErr err = tc_check_operand_rule(tc_binop_from_tok(op), (enum TcTypeKind)t->kind,
                                             (enum TcCKind)sc_ctype_of_type(tc->ctx->target, t).kind);
    switch (err) {
        case TC_OP_OK:
            return true;
        case TC_OP_SILENT_ERROR:
            return false;
        case TC_OP_PTR_ARITH:
            sc_diag_error(tc->ctx->diag, "SC0202", span,
                          "unchecked pointer arithmetic or ordering is disabled; use slice indices");
            return false;
        case TC_OP_NON_ARITH:
            sc_diag_error(tc->ctx->diag, "SC0214", span, "this operator takes numbers, not records, slices or void");
            return false;
        case TC_OP_FLOAT_INT_ONLY:
            sc_diag_error(tc->ctx->diag, "SC0214", span, "this operator takes integers, not floating-point numbers");
            return false;
    }
    return false;
}

/* A condition is true when a number is not zero or a pointer is not null. An
 * array or function is never null, so testing one is a mistake. */
static void sc_check_truth(ScTypeChecker *tc, const ScExpr *e) {
    if (e == nullptr || e->ty == nullptr) return;
    const ScType *t = e->ty;
    enum TcTruthErr err = tc_check_truth_rule((enum TcTypeKind)t->kind, sc_is_arithmetic(tc, t));
    if (err == TC_TRUTH_OK) return;
    sc_diag_error(tc->ctx->diag, "SC0214", e->span,
                  err == TC_TRUTH_ALWAYS_TRUE ? "an array or function used as a condition is always true"
                                              : "a condition must be a number or a pointer, not a record, slice or void");
}

static void sc_check_condition(ScTypeChecker *tc, ScExpr *e) {
    (void)sc_check_expr(tc, e);
    sc_check_truth(tc, e);
}

/* What a pointer, or an array or function used as one, points to. */
static const ScType *sc_pointee(const ScType *t) {
    if (t->kind == SC_TY_PTR) return t->ptr.inner;
    if (t->kind == SC_TY_ARRAY) return t->array.elem;
    return t->kind == SC_TY_FUNC ? t : nullptr;
}

/* `==` and `!=` compare two arithmetic values, or two pointers that could
 * refer to the same object. A null pointer is written nullptr: 0 is a number. */
static void sc_check_equality(ScTypeChecker *tc, const ScType *a, const ScType *b, ScSpan span) {
    const ScType *x = sc_pointee(a), *y = sc_pointee(b);
    struct TcEqIn in = {
        .a_kind = (enum TcTypeKind)a->kind,
        .b_kind = (enum TcTypeKind)b->kind,
        .a_arith = sc_is_arithmetic(tc, a),
        .b_arith = sc_is_arithmetic(tc, b),
        .a_has_pointee = x != nullptr,
        .b_has_pointee = y != nullptr,
        .pointees_equal = (x != nullptr && y != nullptr) ? sc_types_equal(x, y) : false,
        .a_pointee_void = x != nullptr && sc_is_void(x),
        .b_pointee_void = y != nullptr && sc_is_void(y),
        .a_pointee_func = x != nullptr && x->kind == SC_TY_FUNC,
        .b_pointee_func = y != nullptr && y->kind == SC_TY_FUNC,
    };
    enum TcEqErr err = tc_check_equality_rule(in);
    if (err == TC_EQ_OK) return;
    const char *why = err == TC_EQ_INCOMPAT_PTR ? "comparison of incompatible pointer types"
                    : err == TC_EQ_PTR_NUMBER   ? "comparison of a pointer with a number; a null pointer is nullptr"
                                                : "`==` and `!=` compare numbers or pointers, not records or slices";
    sc_diag_error(tc->ctx->diag, "SC0214", span, why);
}

static ScType *sc_check_expr_impl(ScTypeChecker *tc, ScExpr *e, ScType *init_type) {
    ScArena *a = tc->ctx->arena;

    switch (e->kind) {
        case SC_EXPR_INT: {
            /* Select the literal's width from its suffix, radix, and target. */
            ScPrimKind pk = (ScPrimKind)tc_int_literal_prim(
                e->int_lit.val, e->int_lit.is_unsigned, e->int_lit.long_count,
                e->int_lit.is_decimal, tc->ctx->target->long_size == 8);
            if (pk == SC_PRIM_I32) return tc->ctx->ty_i32;
            if (pk == SC_PRIM_U32) return tc->ctx->ty_u32;
            return sc_make_prim(a, pk, false);
        }
        case SC_EXPR_FLOAT:
            e->ty = e->float_is_f32 ? tc->ctx->ty_f32 : tc->ctx->ty_f64;
            return e->ty;
        case SC_EXPR_BOOL:
            e->ty = tc->ctx->ty_bool;
            return e->ty;
        case SC_EXPR_CHAR:
            e->char_val = sc_target_char_value(tc->ctx->target, e->char_val);
            e->ty = tc->ctx->ty_i32;
            return e->ty;
        case SC_EXPR_STR: {
            /* Already a byte slice: sc_bytes, or a second check of the same node. */
            if (sc_is_byte_slice(e->ty)) return sc_text_to_bytes(tc, e);
            ScType *cchar = sc_make_prim(a, SC_PRIM_CHAR, true);
            ScType *p = sc_make_ptr(a, cchar, false, false);
            p->ptr.is_static_lt = true;
            e->ty = p;
            return e->ty;
        }
        case SC_EXPR_NULLPTR:
            e->ty = tc->ctx->ty_nullptr;
            return e->ty;
        case SC_EXPR_IDENT: {
            const ScSymEntry *sym = sc_lookup_sym_scoped(tc, e->ident);
            if (sym == nullptr) {
                size_t earlier = sc_earlier_global(tc, e->ident);
                if (earlier != SIZE_MAX) {
                    size_t saved = tc->earlier_decl_count;
                    uint32_t saved_tu = tc->current_tu_id;
                    tc->earlier_decl_count = earlier;
                    tc->current_tu_id = tc->earlier_decls[earlier]->tu_id;
                    ScType *type = sc_global_type(tc, tc->earlier_decls[earlier]);
                    tc->earlier_decl_count = saved;
                    tc->current_tu_id = saved_tu;
                    return type;
                }
                sc_diag_error(tc->ctx->diag, "SC0212", e->span, "undeclared identifier");
                e->ty = tc->ctx->ty_error;
                return e->ty;
            }
            e->ty = sym->type;
            if (sym->local_decl != nullptr) e->ident = sym->local_decl->var.name;
            else if (sym->emitted_name != SC_SYM_NONE) e->ident = sym->emitted_name;
            if (!tc->unevaluated && e->ty->kind == SC_TY_FUNC && !tc->checking_callee) e->ty->func.address_taken = true;
            e->vrp_binding = sym->vrp_binding;
            e->required_guard = sym->required_guard;
            e->is_array_param = sym->is_array_param;
            if ((tc->checking_array_bound || tc->unevaluated) && sym->local_decl != nullptr) {
                sym->local_decl->var.used_at_compile_time = true;
            }
            if (!tc->unevaluated && tc->crt_argc != nullptr && sym->decl_id == tc->crt_argv_decl &&
                e != tc->crt_argv_subscript_base) tc->crt_argv_escape = e;
            if (!tc->unevaluated && sym->scope_depth == 0 && sym->type->kind == SC_TY_FUNC &&
                strcmp(sc_intern_str(tc->ctx->intern, e->ident), "main") == 0) tc->crt_main_reference = e;
            if (sym->type->kind == SC_TY_FUNC && !tc->checking_callee) {
                if (sym->type->func.is_foreign || sym->type->func.is_filc_extern) {
                    sc_diag_error(tc->ctx->diag, "SC0226", e->span,
                                  "foreign function addresses cannot be checked");
                } else if (sym->type->func.is_unsafe) {
                    sc_diag_error(tc->ctx->diag, "SC0204", e->span,
                                  "this function is reserved for compiler-generated code");
                } else if (!tc->unevaluated && sym->type->func.needs_direct_call) {
                    sc_diag_error(tc->ctx->diag, "SC0225", e->span,
                                  "this built-in requires a direct call so its safety contract can be checked");
                } else if (!tc->unevaluated && sym->type->func.requires_lock_count > 0) {
                    sc_diag_error(tc->ctx->diag, "SC0703", e->span,
                                  "cannot convert [[sc::requires_lock]] function to a plain function pointer");
                }
            }
            return e->ty;
        }
        case SC_EXPR_UNARY: {
            const ScExpr *pointer = e->unary.op == SC_TOK_AMP && e->unary.operand->kind == SC_EXPR_UNARY &&
                                    e->unary.operand->unary.op == SC_TOK_STAR ? e->unary.operand->unary.operand : nullptr;
            ScType *op_ty = sc_check_expr(tc, e->unary.operand);
            if (e->unary.op == SC_TOK_STAR && sc_is_function(op_ty)) {
                /* `*f` names the function `f` points to, which decays straight
                 * back to `f`: it reads nothing, so later passes only see `f`. */
                *e = *e->unary.operand;
                return op_ty;
            }
            if (pointer != nullptr && pointer->ty != nullptr && pointer->ty->kind == SC_TY_PTR &&
                sc_is_function(pointer->ty)) {
                *e = *e->unary.operand; /* `&*f` is `f` */
                return op_ty;
            }
            if (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) {
                sc_check_write_target(tc, e->unary.operand, e->span);
            }
            if (e->unary.op == SC_TOK_AMP || e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) {
                sc_mark_mutated(tc, e->unary.operand, e->unary.op == SC_TOK_AMP);
            }
            if (e->unary.op == SC_TOK_AMP) {
                /* M5d: C 6.5.3.2p1. `&1` reached the native back end with no
                 * address to take (found by the extended fuzz pass). */
                const ScExpr *o = e->unary.operand;
                bool addressable = sc_is_lvalue(o) || (o->kind == SC_EXPR_STR && op_ty->kind == SC_TY_PTR);
                if (!addressable && op_ty->kind != SC_TY_ERROR) {
                    sc_diag_error(tc->ctx->diag, "SC0229", e->span, "cannot take the address of an rvalue");
                }
                const ScExpr *root = o;
                while (root->kind == SC_EXPR_MEMBER && !root->member.is_arrow) root = root->member.base;
                if (root->kind == SC_EXPR_IDENT) {
                    const ScSymEntry *rsym = sc_lookup_sym_scoped(tc, root->ident);
                    if (rsym != nullptr && rsym->is_atomic) {
                        sc_diag_error(tc->ctx->diag, "SC0702", e->span,
                                      "cannot take a plain non-atomic address of an _Atomic variable");
                    }
                    if (rsym != nullptr && rsym->is_static_storage && rsym->is_const &&
                        op_ty->kind == SC_TY_SLICE) {
                        sc_diag_error(tc->ctx->diag, "SC0229", e->span,
                                      "cannot take the address of a static const slice");
                    }
                }
                ScType *inner = op_ty;
                if (sc_expr_bitfield(e->unary.operand) != nullptr) {
                    sc_diag_error(tc->ctx->diag, "SC0224", e->span, "cannot take the address of a bitfield member");
                }
                if (sc_expr_packed_member(o) && sc_layout_of(tc->ctx->target, op_ty).align > 1) {
                    sc_diag_error(tc->ctx->diag, "SC0246", e->span,
                                  "cannot borrow a packed member that requires alignment greater than one byte");
                }
                if (sc_place_projects_into_cell(o)) {
                    sc_diag_error(tc->ctx->diag, "SC0704", e->span,
                                  "cannot take a direct reference into a [[sc::cell]]'s inner storage");
                }
                /* A pointer to the tag would write it past the direct-write check. */
                if (o->kind == SC_EXPR_MEMBER) {
                    const ScType *bt = o->member.base->ty;
                    if (bt != nullptr && bt->kind == SC_TY_PTR) bt = bt->ptr.inner;
                    if (bt != nullptr && bt->kind == SC_TY_STRUCT && bt->record->is_tagged_union &&
                        o->member.field == bt->record->tagged_by) {
                        sc_diag_error(tc->ctx->diag, "SC0502", e->span,
                                      "cannot take the address of a tagged-union tag field in Safe C23");
                    }
                }
                e->ty = sc_make_ptr(a, inner, false, false);
                return e->ty;
            }
            if (e->unary.op == SC_TOK_STAR) {
                if (op_ty->kind != SC_TY_PTR) {
                    sc_diag_error(tc->ctx->diag, "SC0213", e->span, "cannot dereference non-pointer type");
                    e->ty = tc->ctx->ty_error;
                    return e->ty;
                }
                if (!sc_require_complete_record(tc, op_ty->ptr.inner, e->span)) return tc->ctx->ty_error;
                e->ty = op_ty->ptr.inner;
                return e->ty;
            }
            if (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) {
                if (op_ty->kind == SC_TY_PTR) {
                    sc_diag_error(tc->ctx->diag, "SC0202", e->span,
                                  "raw pointer arithmetic (++ / --) is forbidden in safe mode");
                } else if (!sc_check_operand(tc, e->unary.op, op_ty, e->span)) {
                    return tc->ctx->ty_error;
                }
                e->ty = op_ty;
                return e->ty;
            }
            if (e->unary.op == SC_TOK_BANG) {
                sc_check_truth(tc, e->unary.operand);
                e->ty = tc->ctx->ty_bool;
                return e->ty;
            }
            if (op_ty->kind == SC_TY_PTR) {
                sc_diag_error(tc->ctx->diag, "SC0202", e->span,
                              "this unary operation cannot produce a checked pointer");
                e->ty = tc->ctx->ty_error;
                return e->ty;
            }
            return sc_check_operand(tc, e->unary.op, op_ty, e->span) ? op_ty : tc->ctx->ty_error;
        }
        case SC_EXPR_BINARY: {
            ScType *lt = sc_check_expr(tc, e->binary.lhs);
            ScType *rt = sc_check_expr(tc, e->binary.rhs);
            ScTokKind op = e->binary.op;
            if (sc_is_assign_tok(op)) {
                sc_mark_mutated(tc, e->binary.lhs, false);
                sc_check_write_target(tc, e->binary.lhs, e->span);
            }

            if (op == SC_TOK_AMPAMP || op == SC_TOK_PIPEPIPE) {
                sc_check_truth(tc, e->binary.lhs);
                sc_check_truth(tc, e->binary.rhs);
            } else if (op != SC_TOK_EQ && op != SC_TOK_EQEQ && op != SC_TOK_BANG_EQ &&
                       !(sc_check_operand(tc, sc_arith_base_op(op), lt, e->span) &&
                         sc_check_operand(tc, sc_arith_base_op(op), rt, e->span))) {
                e->ty = tc->ctx->ty_error;
                return e->ty;
            }

            if (op == SC_TOK_EQ) {
                rt = sc_adopt_text(tc, e->binary.rhs, lt);
                /* Forbid overwriting T[_Slice] _Owned with a non-owned sub-slice */
                if (lt->kind == SC_TY_SLICE && lt->slice.is_owned &&
                    e->binary.rhs->kind == SC_EXPR_SUBSLICE) {
                    sc_diag_error(tc->ctx->diag, "SC0208", e->span,
                                  "cannot overwrite an _Owned slice base with a sub-slice");
                }
                /* A narrowed nullable -> non-null store is left to flowck */
                if (!sc_assignable_but_null(lt, rt, false)) {
                    sc_diag_error(tc->ctx->diag, "SC0214", e->span,
                                  sc_owner_into_borrow(lt, rt) ? SC_OWNER_INTO_BORROW : "incompatible types in assignment");
                }
                /* ADR 0002: the value an owned place holds is dropped when
                 * overwritten. */
                if (!tc->unevaluated && sc_type_is_owned(lt)) {
                    e->binary.overwrite = sc_overwrite_action(tc, lt, e->span);
                    sc_plan_temporary_move(tc, e->binary.rhs);
                }
                e->ty = lt;
                return e->ty;
            }

            if (op == SC_TOK_EQEQ || op == SC_TOK_BANG_EQ) sc_check_equality(tc, lt, rt, e->span);
            if (op == SC_TOK_EQEQ || op == SC_TOK_BANG_EQ ||
                op == SC_TOK_LT || op == SC_TOK_LT_EQ ||
                op == SC_TOK_GT || op == SC_TOK_GT_EQ ||
                op == SC_TOK_AMPAMP || op == SC_TOK_PIPEPIPE) {
                e->ty = tc->ctx->ty_bool;
                return e->ty;
            }

            e->ty = lt;
            return e->ty;
        }
        case SC_EXPR_CALL: {
            if (!sc_resolve_generic(tc, e->call.callee)) return tc->ctx->ty_error;
            if (sc_is_bytes_call(tc, e)) return sc_check_bytes_call(tc, e);
            if (e->call.callee->kind == SC_EXPR_IDENT) {
                const char *fname = sc_intern_str(tc->ctx->intern, e->call.callee->ident);
                if (sc_is_banned_unsafe_libc(fname)) {
                    sc_diag_error(tc->ctx->diag, "SC0204", e->span,
                                  "unsafe/non-reentrant libc function is banned in safe mode");
                }
            }
            bool prev_callee = tc->checking_callee;
            tc->checking_callee = (e->call.callee->kind == SC_EXPR_IDENT);
            ScType *cty = sc_check_expr(tc, e->call.callee);
            tc->checking_callee = prev_callee;
            const ScType *fty = cty->kind == SC_TY_PTR ? cty->ptr.inner : cty;
            size_t temporary_count = tc->temporary_count;
            for (size_t i = 0; i < e->call.arg_count; ++i) {
                ScExpr *arg = e->call.args[i];
                (void)sc_check_expr(tc, arg);
                if (fty->kind != SC_TY_FUNC || i >= fty->func.param_count) continue;
                (void)sc_adopt_text(tc, arg, fty->func.params[i]);
                if (sc_type_is_owned(fty->func.params[i])) {
                    sc_plan_temporary_move(tc, arg);
                }
            }
            if (tc->ctx->diag->recursion_limit_exceeded) return tc->ctx->ty_error;
            if (e->call.callee->kind == SC_EXPR_IDENT && cty->kind == SC_TY_FUNC && cty->func.builtin != nullptr) {
                ScType *called = sc_check_builtin_call(tc, e, cty->func.builtin);
                if (called == nullptr) {
                    e->ty = tc->ctx->ty_error;
                    return e->ty;
                }
                e->call.callee->ty = called;
                fty = called;
            }
            if (fty->kind == SC_TY_FUNC) {
                if (!sc_require_complete_record(tc, fty->func.ret, e->span)) return tc->ctx->ty_error;
                if (fty->func.is_foreign) {
                    sc_diag_error(tc->ctx->diag, "SC0226", e->span,
                                  "calls to unchecked foreign functions are disabled");
                } else if (fty->func.is_filc_extern) {
                    const char *cname = (e->call.callee->kind == SC_EXPR_IDENT)
                                            ? sc_intern_str(tc->ctx->intern, e->call.callee->ident)
                                            : nullptr;
                    if (cname == nullptr || !sc_tu_allows_filc_extern(tc->tu, tc->current_tu_id, cname)) {
                        sc_diag_error(tc->ctx->diag, "SC0226", e->span,
                                      "[[sc::filc_extern]] symbol may only be called from its declaring filc-c package");
                    }
                } else if (fty->func.is_unsafe) {
                    sc_diag_error(tc->ctx->diag, "SC0204", e->span,
                                  "this function is reserved for compiler-generated code");
                }
                if (fty->func.is_variadic) {
                    sc_diag_error(tc->ctx->diag, "SC0205", e->span,
                                  "calling C variadic function is forbidden in safe mode");
                }
                sc_check_call_args(tc, e, fty);
                if (tc->temporary_count != temporary_count) sc_plan_call_sequence(tc, e, fty);
                /* A call yields a value, which a qualified return type does not qualify. */
                e->ty = sc_unqualified(a, fty->func.ret);
                return e->ty;
            }
            /* M5d: `pt.y(1, 2)` on an int was typed as an error with no
             * diagnostic, so it compiled and the native back end lowered a
             * call with no callee (found by the extended fuzz pass). */
            if (cty->kind != SC_TY_ERROR) {
                sc_diag_error(tc->ctx->diag, "SC0231", e->span, "called object is not a function or function pointer");
            }
            e->ty = tc->ctx->ty_error;
            return e->ty;
        }
        case SC_EXPR_MEMBER: {
            ScType *bty = sc_check_expr(tc, e->member.base);
            if (bty->kind == SC_TY_SLICE && !e->member.is_arrow) {
                const char *fn = sc_intern_str(tc->ctx->intern, e->member.field);
                if (strcmp(fn, "len") == 0) {
                    e->ty = tc->ctx->ty_usize;
                    return e->ty;
                }
                if (strcmp(fn, "ptr") == 0) {
                    sc_diag_error(tc->ctx->diag, "SC0202", e->span,
                                  "access to raw slice `.ptr` is disabled");
                    e->ty = sc_make_ptr(a, bty->slice.elem, false, false);
                    return e->ty;
                }
            }
            ScType *rec_ty = bty;
            if (e->member.is_arrow) {
                if (bty->kind != SC_TY_PTR) {
                    sc_diag_error(tc->ctx->diag, "SC0215", e->span, "'->' requires a pointer operand");
                    e->ty = tc->ctx->ty_error;
                    return e->ty;
                }
                rec_ty = bty->ptr.inner;
            }
            if (rec_ty->kind != SC_TY_STRUCT) {
                sc_diag_error(tc->ctx->diag, "SC0215", e->span, "member access on non-struct type");
                e->ty = tc->ctx->ty_error;
                return e->ty;
            }
            const ScStructInfo *si = rec_ty->record;
            if (!sc_require_complete_record(tc, rec_ty, e->span)) return tc->ctx->ty_error;
            for (size_t i = 0; i < si->field_count; ++i) {
                if (si->fields[i].name == e->member.field) {
                    ScType *ft = si->fields[i].type;
                    if (rec_ty->is_const && !ft->is_const) {
                        ft = sc_clone_with_const(a, ft, true);
                    }
                    e->ty = ft;
                    return e->ty;
                }
            }
            sc_diag_error(tc->ctx->diag, "SC0216", e->span, "struct has no field with that name");
            e->ty = tc->ctx->ty_error;
            return e->ty;
        }
        case SC_EXPR_INDEX: {
            if (!sc_resolve_generic(tc, e->index.base)) return tc->ctx->ty_error;
            const ScExpr *base = e->index.base;
            const ScSymEntry *sym = base->kind == SC_EXPR_IDENT ? sc_lookup_sym_scoped(tc, base->ident) : nullptr;
            bool crt_index = tc->crt_argc != nullptr && sym != nullptr &&
                             sym->decl_id == tc->crt_argv_decl;
            if (crt_index) tc->crt_argv_subscript_base = base;
            ScType *bty = sc_check_expr(tc, e->index.base);
            tc->crt_argv_subscript_base = nullptr;
            ScType *ity = sc_check_expr(tc, e->index.index);
            bool cstr_bytes = sc_is_char_pointer(bty) && sc_require_cstr(tc, base, true);
            if (crt_index || cstr_bytes) {
                if (ity->kind != SC_TY_PRIM || !sc_type_is_integer(ity)) {
                    sc_diag_error(tc->ctx->diag, "SC0602", e->index.index->span,
                                  "checked argument or string index must be an integer of at most 64 bits");
                }
            }
            if (cstr_bytes) {
                e->index.cstr_bytes = true;
                e->ty = bty->ptr.inner;
                return e->ty;
            }
            if (crt_index) {
                const ScSymEntry *count = sc_lookup_sym_scoped(tc, tc->crt_argc->ident);
                if (tc->initializing_name == base->ident || tc->initializing_name == tc->crt_argc->ident ||
                    count == nullptr || count->decl_id != tc->crt_argc_decl) {
                    sc_diag_error(tc->ctx->diag, "SC0202", e->span, "checked argv access requires the original argc and argv parameters");
                }
                if (!tc->unevaluated) tc->crt_argv_checked = true;
                e->index.crt_argc = tc->crt_argc;
                /* Already a byte slice: a second check of the same node. */
                if (sc_is_byte_slice(e->ty)) return e->ty;
                ScType *character = sc_clone_with_const(a, bty->ptr.inner->ptr.inner, true);
                e->ty = sc_make_ptr(a, character, false, false);
                return e->ty;
            }
            /* Reject negative/signed variable indices; allow unsigned or non-negative literals */
            bool is_nonneg_lit = (e->index.index->kind == SC_EXPR_INT);
            if (!sc_type_is_unsigned_int(ity) && !is_nonneg_lit) {
                sc_diag_error(tc->ctx->diag, "SC0602", e->index.index->span,
                              "slice/array index must be unsigned (e.g., size_t) or non-negative constant in safe mode");
            }
            if (bty->kind == SC_TY_ARRAY) {
                e->ty = bty->array.elem;
                return e->ty;
            }
            if (bty->kind == SC_TY_SLICE) {
                ScType *el = bty->slice.elem;
                if (bty->slice.is_const_elem && !el->is_const) {
                    el = sc_clone_with_const(a, el, true);
                }
                e->ty = el;
                return e->ty;
            }
            if (bty->kind == SC_TY_PTR) {
                sc_diag_error(tc->ctx->diag, "SC0202", e->span,
                              "indexing a raw pointer is forbidden in safe mode; use T[_Slice]");
                const ScExpr *index = e->index.index;
                if (tc->ctx->diag->offer_edit != nullptr && tc->ctx->diag->srcmgr != nullptr &&
                    base->kind == SC_EXPR_IDENT && base->span.macro_origin == 0 &&
                    index->kind == SC_EXPR_INT && index->int_lit.val == 0 && index->span.macro_origin == 0) {
                    const ScSourceFile *file = sc_srcmgr_get(tc->ctx->diag->srcmgr, e->span.file_id);
                    size_t start = e->span.offset, len = e->span.len;
                    /* Only rewrite a plain name[0], preserving comments and macro text. */
                    if (file != nullptr && start == base->span.offset && len == (size_t)base->span.len + 3 &&
                        start <= file->len && len <= file->len - start &&
                        memcmp(file->content + start + base->span.len, "[0]", 3) == 0) {
                        const char *name = sc_intern_str(tc->ctx->intern, base->ident);
                        char replacement[256];
                        int n = snprintf(replacement, sizeof replacement, "(*%s)", name);
                        if (n > 0 && (size_t)n < sizeof replacement) {
                            sc_diag_suggest_edit(tc->ctx->diag, e->span, "Use a checked dereference for index zero", replacement);
                        }
                    }
                }
                e->ty = bty->ptr.inner;
                return e->ty;
            }
            sc_diag_error(tc->ctx->diag, "SC0217", e->span, "subscripted value is not an array or slice");
            e->ty = tc->ctx->ty_error;
            return e->ty;
        }
        case SC_EXPR_SUBSLICE: {
            ScType *bty = sc_check_expr(tc, e->subslice.base);
            if (sc_place_projects_into_cell(e->subslice.base)) {
                sc_diag_error(tc->ctx->diag, "SC0704", e->span,
                              "cannot form a subslice into a [[sc::cell]]'s inner storage");
            }
            ScType *lo_ty = sc_check_expr(tc, e->subslice.lo);
            ScExpr *hi = e->subslice.hi;
            if (sc_expr_is_open_end(hi) && bty->kind == SC_TY_ARRAY) {
                /* A fixed array's length is a constant, as if it were written. */
                *hi = (ScExpr){ .kind = SC_EXPR_INT, .span = hi->span,
                                .int_lit = { .val = bty->array.len, .is_decimal = true } };
            }
            ScType *hi_ty = sc_check_expr(tc, e->subslice.hi);
            if (!sc_type_is_unsigned_int(lo_ty) && e->subslice.lo->kind != SC_EXPR_INT) {
                sc_diag_error(tc->ctx->diag, "SC0602", e->subslice.lo->span,
                              "sub-slice lower bound must be unsigned or non-negative constant");
            }
            if (!sc_type_is_unsigned_int(hi_ty) && e->subslice.hi->kind != SC_EXPR_INT) {
                sc_diag_error(tc->ctx->diag, "SC0602", e->subslice.hi->span,
                              "sub-slice upper bound must be unsigned or non-negative constant");
            }
            ScType *sl = sc_arena_alloc(a, ScType);
            sl->kind = SC_TY_SLICE;
            if (bty->kind == SC_TY_ARRAY) {
                if (!sc_is_stored_array(e->subslice.base)) {
                    sc_diag_error(tc->ctx->diag, "SC0229", e->span, "cannot sub-slice an array that is an rvalue");
                }
                sl->slice.elem = bty->array.elem;
                sl->slice.is_const_elem = bty->is_const || bty->array.elem->is_const;
                sl->slice.is_owned = false;
            } else if (bty->kind == SC_TY_SLICE) {
                sl->slice.elem = bty->slice.elem;
                sl->slice.is_const_elem = bty->slice.is_const_elem;
                sl->slice.is_owned = false; /* Borrowing a sub-slice never transfers ownership */
            } else {
                sc_diag_error(tc->ctx->diag, "SC0217", e->span, "sub-slice requires an array or slice");
                e->ty = tc->ctx->ty_error;
                return e->ty;
            }
            e->ty = sl;
            return e->ty;
        }
        case SC_EXPR_TAKE: {
            ScType *pty = sc_check_expr(tc, e->take.place);
            const ScExpr *owner = e->take.place;
            while ((owner->kind == SC_EXPR_MEMBER && !owner->member.is_arrow) ||
                   (owner->kind == SC_EXPR_INDEX && owner->index.base->ty->kind == SC_TY_ARRAY)) {
                owner = sc_place_base(owner);
            }
            if (sc_is_temporary_record(owner)) {
                sc_diag_error(tc->ctx->diag, "SC0306", e->span,
                              "bind a temporary to a name before using _Take on its field");
            }
            /* Q12: No partial moves / _Take out of tagged-union payloads */
            for (const ScExpr *place = e->take.place; place != nullptr; place = sc_place_base(place)) {
                if (place->kind != SC_EXPR_MEMBER) continue;
                const ScType *bt = place->member.base->ty;
                if (bt != nullptr && bt->kind == SC_TY_PTR) bt = bt->ptr.inner;
                if (bt != nullptr && bt->kind == SC_TY_STRUCT && bt->record->is_tagged_union) {
                    for (size_t fi = 0; fi < bt->record->field_count; ++fi) {
                        if (bt->record->fields[fi].name == place->member.field &&
                            bt->record->fields[fi].is_union_variant) {
                            sc_diag_error(tc->ctx->diag, "SC0305", e->span,
                                          "cannot _Take or partially move out of a tagged-union variant");
                        }
                    }
                }
            }
            if (pty->kind != SC_TY_PTR || !pty->ptr.is_owned) {
                sc_diag_error(tc->ctx->diag, "SC0218", e->span,
                              "_Take requires an _Owned pointer place");
                e->ty = tc->ctx->ty_error;
                return e->ty;
            }
            sc_check_write_target(tc, e->take.place, e->span);
            /* The emptied slot holds nullptr afterwards, which only a
             * _Nullable place may hold (ADR 0001, decision 3). */
            if (!pty->ptr.is_nullable) {
                sc_diag_error(tc->ctx->diag, "SC0237", e->span,
                              "_Take requires a _Nullable place: the slot is left holding nullptr");
            }
            e->ty = pty;
            return e->ty;
        }
        case SC_EXPR_TERNARY: {
            sc_check_condition(tc, e->ternary.cond);
            ScType *tty = sc_check_expr(tc, e->ternary.then_expr);
            ScType *ety = sc_check_expr(tc, e->ternary.else_expr);
            if (tty->kind == SC_TY_STRUCT || ety->kind == SC_TY_STRUCT) {
                if (tty->kind == ety->kind && tty->record == ety->record) {
                    sc_mutex_moves(tc, tty, e->span);
                    return tty;
                }
                if (tty != tc->ctx->ty_error && ety != tc->ctx->ty_error) {
                    sc_diag_error(tc->ctx->diag, "SC0214", e->span, "conditional branches have incompatible struct types");
                }
                return tc->ctx->ty_error;
            }
            if (tty->kind == SC_TY_SLICE || ety->kind == SC_TY_SLICE) {
                const ScType bytes = { .kind = SC_TY_SLICE, .slice = { .elem = sc_make_prim(a, SC_PRIM_U8, true), .is_const_elem = true } };
                if (sc_is_byte_slice(ety)) tty = sc_adopt_text(tc, e->ternary.then_expr, &bytes);
                if (sc_is_byte_slice(tty)) ety = sc_adopt_text(tc, e->ternary.else_expr, &bytes);
                if (tty == tc->ctx->ty_error || ety == tc->ctx->ty_error) return tc->ctx->ty_error;
                /* Either arm may be the result, so one read-only arm makes it read-only. */
                if (tty->kind == SC_TY_SLICE && ety->kind == SC_TY_SLICE) {
                    ScType *joined = sc_arena_alloc(a, ScType);
                    *joined = ety->is_volatile ? *ety : *tty;
                    joined->slice.is_const_elem = tty->slice.is_const_elem || ety->slice.is_const_elem;
                    if (sc_is_assignable(joined, tty) && sc_is_assignable(joined, ety)) return joined;
                }
                sc_diag_error(tc->ctx->diag, "SC0214", e->span, "conditional branches have incompatible slice types");
                return tc->ctx->ty_error;
            }
            const char *why = nullptr;
            ScType *joined = tty == tc->ctx->ty_error || ety == tc->ctx->ty_error
                                 ? tc->ctx->ty_error : sc_join_arms(tc, e, tty, ety, &why);
            if (joined == nullptr) sc_diag_error(tc->ctx->diag, "SC0214", e->span, why);
            e->ty = joined != nullptr ? joined : tc->ctx->ty_error;
            return e->ty;
        }
        case SC_EXPR_BIT_CAST: {
            ScType *dst = sc_resolve_type(tc, e->cast.target_type);
            ScType *src = sc_check_expr(tc, e->cast.expr);
            ScLayout dl = sc_layout_of(tc->ctx->target, dst);
            ScLayout sl = sc_layout_of(tc->ctx->target, src);
            if (tc->initializing_static) {
                sc_diag_error(tc->ctx->diag, "SC0209", e->span,
                              "sc_bit_cast in a static initializer is not supported by both backends");
            } else if (dst->kind != SC_TY_PRIM || src->kind != SC_TY_PRIM ||
                !sc_type_is_bit_cast_valid(tc->ctx->target, dst) ||
                !sc_type_is_bit_cast_valid(tc->ctx->target, src) ||
                dl.size != sl.size || dl.size == 0) {
                sc_diag_error(tc->ctx->diag, "SC0209", e->span,
                              "sc_bit_cast requires equal-size scalar types with valid bit patterns for the target ABI");
            }
            e->ty = dst;
            return e->ty;
        }
        case SC_EXPR_CAST: {
            ScType *dst = sc_resolve_type(tc, e->cast.target_type);
            ScType *src = sc_check_expr(tc, e->cast.expr);
            if (!sc_require_complete_record(tc, dst, e->span)) return tc->ctx->ty_error;
            sc_check_cast(tc, dst, src, e->span);
            e->ty = dst;
            return e->ty;
        }
        case SC_EXPR_TYPE_QUERY: {
            if (e->type_query.alignment) {
                if (!sc_resolve_alignment(tc, e, &e->type_query.value)) return tc->ctx->ty_error;
            } else {
                ScType *rt = sc_resolve_type(tc, e->type_query.target_type);
                if (!sc_require_complete_record(tc, rt, e->span)) return tc->ctx->ty_error;
                e->type_query.resolved_type = rt;
                e->type_query.value = sc_layout_of(tc->ctx->target, rt).size;
            }
            e->ty = tc->ctx->ty_usize;
            return e->ty;
        }
        case SC_EXPR_SIZEOF_EXPR: {
            if (sc_expr_is_open_end(e)) return tc->ctx->ty_usize;
            ScExpr *operand = e->sizeof_expr.expr;
            ScType *type = sc_check_unevaluated(tc, operand);
            if (type == nullptr || type == tc->ctx->ty_error) return tc->ctx->ty_error;
            if (!sc_require_complete_record(tc, type, e->span)) return tc->ctx->ty_error;
            if (sc_expr_bitfield(operand) != nullptr) {
                sc_diag_error(tc->ctx->diag, "SC0224", operand->span, "sizeof cannot be applied to a bitfield");
                return tc->ctx->ty_error;
            }
            if (operand->kind == SC_EXPR_STR && type->kind == SC_TY_PTR) {
                e->sizeof_expr.value = (uint64_t)sc_intern_len(tc->ctx->intern, operand->str_sym) + 1U;
            } else if (operand->is_array_param || (operand->kind == SC_EXPR_TERNARY && type->kind == SC_TY_ARRAY)) {
                e->sizeof_expr.value = tc->ctx->target->ptr_size; /* C 6.3.2.1p3: ?: has pointer type. */
            } else {
                const ScTargetInfo *target = tc->ctx->target;
                ScType value_type = sc_ctype_value_type(target, tc->ctx->diag, operand);
                e->sizeof_expr.value = sc_layout_of(target, &value_type).size;
            }
            e->ty = tc->ctx->ty_usize;
            return e->ty;
        }
        case SC_EXPR_INIT_LIST: {
            ScType *type = e->init_list.type != nullptr
                               ? sc_resolve_type(tc, e->init_list.type)
                               : init_type;
            if (!sc_require_complete_record(tc, type, e->span)) return tc->ctx->ty_error;
            bool scalar = type != nullptr && (type->kind == SC_TY_PRIM || type->kind == SC_TY_PTR ||
                                              type->kind == SC_TY_ENUM || type->kind == SC_TY_BITINT);
            if (type != nullptr && (type->kind == SC_TY_SLICE || type->kind == SC_TY_FUNC ||
                                    (type->kind == SC_TY_PRIM && type->prim == SC_PRIM_VOID))) {
                sc_diag_error(tc->ctx->diag, "SC0214", e->span, "this type cannot be initialized with a brace list");
                return tc->ctx->ty_error;
            }
            if (type != nullptr && type->kind == SC_TY_STRUCT &&
                type->record != nullptr && type->record->is_lock_guard) {
                sc_diag_error(tc->ctx->diag, "SC0703", e->span,
                              "ScLockGuard can only be created via sc_lock_acquire");
                return tc->ctx->ty_error;
            }
            if (type != nullptr && type->kind == SC_TY_STRUCT &&
                type->record != nullptr && type->record->is_join_handle) {
                sc_diag_error(tc->ctx->diag, "SC0703", e->span,
                              "ScJoinHandle can only be created via sc_thread_spawn");
                return tc->ctx->ty_error;
            }
            if (type != nullptr && type->kind == SC_TY_STRUCT &&
                type->record != nullptr && type->record->is_thread_scope) {
                sc_diag_error(tc->ctx->diag, "SC0703", e->span,
                              "ScThreadScope can only be created via sc_thread_scope");
                return tc->ctx->ty_error;
            }
            if (type != nullptr && type->kind == SC_TY_STRUCT && type->record->is_mutex && e->init_list.count > 0) {
                sc_diag_error(tc->ctx->diag, "SC0703", e->span, "a ScMutex is initialized with an empty brace list, {}");
                return tc->ctx->ty_error;
            }
            if (type != nullptr && type->kind == SC_TY_ARRAY && type->array.elem != nullptr &&
                !sc_check_array_initializer(tc, e, type)) {
                return tc->ctx->ty_error;
            }
            if (e->init_list.type != nullptr && type != nullptr && type->kind == SC_TY_ARRAY &&
                sc_type_needs_drop(type)) {
                sc_diag_error(tc->ctx->diag, "SC0214", e->span,
                              "an owning array cannot be a compound literal; initialize a named variable with braces");
            }
            if (scalar && e->init_list.count > 1) {
                sc_diag_error(tc->ctx->diag, "SC0234", e->init_list.items[1].span,
                              "too many elements in scalar initializer");
                return tc->ctx->ty_error;
            }
            size_t next_field = 0;
            bool tagged = type != nullptr && type->kind == SC_TY_STRUCT && type->record->is_tagged_union;
            bool is_struct = type != nullptr && type->kind == SC_TY_STRUCT;
            bool *covered = is_struct
                                ? sc_arena_alloc_array(a, bool, type->record->field_count + 1) : nullptr;
            for (size_t i = 0; i < e->init_list.count; ++i) {
                ScInitItem *item = &e->init_list.items[i];
                ScType *item_type = scalar ? type : nullptr;
                item->destination = scalar ? 0 : SIZE_MAX;
                if (type != nullptr && type->kind == SC_TY_ARRAY) {
                    item_type = type->array.elem;
                    item->destination = i;
                } else if (is_struct) {
                    const ScStructInfo *record = type->record;
                    size_t field = sc_init_field(record, item->field_name, &next_field);
                    if (field < record->field_count) {
                        item->destination = field;
                        item_type = record->fields[field].type;
                        covered[field] = true;
                    }
                }
                item->destination_type = item_type;
                ScType *value_type = sc_check_initializer(tc, item->value, item_type);
                if (is_struct && item->destination < type->record->field_count) {
                    sc_static_bitfield(tc, &type->record->fields[item->destination], item->value);
                }
                if (item_type != nullptr && item_type->kind == SC_TY_ARRAY && sc_type_needs_drop(item_type) &&
                    item->value->kind != SC_EXPR_INIT_LIST) {
                    sc_diag_error(tc->ctx->diag, "SC0214", item->span, "an owning array requires a brace initializer");
                }
                /* A string literal fills a char array in place; C checks its length, not its type. */
                bool string_fill = item_type != nullptr && item_type->kind == SC_TY_ARRAY && item->value->kind == SC_EXPR_STR;
                if (item_type != nullptr && !string_fill) sc_check_init_value(tc, item_type, value_type, item->span);
            }
            if (covered != nullptr || (type != nullptr && !is_struct)) sc_check_init_omissions(tc, e, type, covered);
            if (tagged) sc_check_tagged_init(tc, e, type->record);
            return type != nullptr ? type : tc->ctx->ty_void;
        }
        case SC_EXPR_DROP_FREE: /* built after checking, never parsed */
            e->ty = tc->ctx->ty_void;
            return e->ty;
        case SC_EXPR_GENERIC: /* resolved before checking this expression */
            return tc->ctx->ty_error;
        case SC_EXPR_ARENA_ALLOC: {
            e->arena_alloc.region = sc_lookup_arena(tc, e->arena_alloc.arena_name);
            if (e->arena_alloc.region == nullptr) {
                sc_diag_error(tc->ctx->diag, "SC0403", e->span,
                              "arena_alloc references an arena region that is not active in this scope");
            }
            ScType *inner = sc_resolve_type(tc, e->arena_alloc.alloc_type);
            if (!sc_require_complete_record(tc, inner, e->span)) return tc->ctx->ty_error;
            sc_reject_zeroed(tc, inner, e->span, "this arena allocation");
            ScType *ptr = sc_make_ptr(a, inner, false, false);
            ptr->ptr.lifetime = e->arena_alloc.arena_name;
            e->ty = ptr;
            return e->ty;
        }
    }
    e->ty = tc->ctx->ty_error;
    return e->ty;
}

/* Integer constant folding with C23 semantics. Every value carries the C type
 * it has in the program (sema/ctype); arithmetic happens in uint64_t and the
 * result is reduced to that type's width (sign-extended when signed), so
 * unsigned arithmetic wraps, signed arithmetic wraps as Safe C does without
 * --trap-overflow, and comparisons use the usual arithmetic conversions.
 * Anything whose value C leaves undefined (division by zero, INT_MIN / -1,
 * a shift count outside the type) is not a constant: the folder never
 * computes it. Types wider than 64 bits are not folded. */
typedef struct ScConstVal {
    uint64_t v; /* For a floating type, which only SC_FOLD_STATIC produces, the bits of a double. */
    ScCType t;
} ScConstVal;

typedef enum ScFoldMode {
    SC_FOLD_VALUE,             /* existing Safe C arithmetic, including signed wrap */
    SC_FOLD_INTEGER_CONSTANT,  /* checked integer constant expression */
    SC_FOLD_UNEVALUATED_CONST,  /* validate the operands of a short-circuited expression */
    SC_FOLD_STATIC,             /* static initializer: also floating values and earlier const statics */
} ScFoldMode;

static_assert((unsigned)SC_FOLD_VALUE == (unsigned)TC_FOLD_VALUE);
static_assert((unsigned)SC_FOLD_INTEGER_CONSTANT == (unsigned)TC_FOLD_INTEGER_CONSTANT);
static_assert((unsigned)SC_FOLD_UNEVALUATED_CONST == (unsigned)TC_FOLD_UNEVALUATED_CONST);
static_assert((unsigned)SC_FOLD_STATIC == (unsigned)TC_FOLD_STATIC);

/* Only what C accepts in an integer constant expression. */
static bool sc_fold_strict(ScFoldMode mode) {
    return tc_fold_strict((enum TcFoldMode)mode);
}

static constexpr ScCType sc_fold_int = { SC_C_INT, 32, false, false };

/* The integer type a folded operand takes part in arithmetic as. */
static ScCType sc_fold_type(ScCType t) {
    if (t.kind == SC_C_BOOL) return sc_fold_int;
    if (!sc_ctype_is_int(t) || t.bits == 0) return (ScCType){ SC_C_INT, 64, false, false };
    return t;
}

static uint64_t sc_fold_reduce(uint64_t v, ScCType t) {
    return tc_fold_reduce(v, tc_scalar_from_ctype(t));
}

static ScConstVal sc_fold_conv(ScConstVal x, ScCType to) {
    return (ScConstVal){ sc_fold_reduce(x.v, to), to };
}

/* SC_FOLD_STATIC: arithmetic constants of static initializers. Conversions with
 * no defined result, such as 300.0 to uint8_t, are not constants. */
static bool sc_fold_is_float(ScConstVal x) { return x.t.kind == SC_C_FLOAT; }

static double sc_fold_double(ScConstVal x) {
    double f;
    memcpy(&f, &x.v, sizeof f);
    return f;
}

static ScConstVal sc_fold_from_double(double f, ScCType t) {
    ScConstVal x = { 0, t };
    memcpy(&x.v, &f, sizeof f);
    return x;
}

static bool sc_fold_truth(ScConstVal x) { return sc_fold_is_float(x) ? sc_fold_double(x) != 0.0 : x.v != 0; }

static bool sc_fold_static_conv(ScConstVal x, ScCType to, ScConstVal *out) {
    if (to.kind == SC_C_BOOL) {
        *out = (ScConstVal){ sc_fold_truth(x), to };
        return true;
    }
    if (to.kind == SC_C_FLOAT) {
        double f = 0.0;
        if (sc_fold_is_float(x)) {
            f = sc_fold_double(x);
            if (to.bits == 32 && isfinite(f)) {
                f = (float)f;
                if (!isfinite(f)) return false;
            }
        } else if (to.bits == 32) {
            /* One rounding: through double, a 64-bit integer could round twice. */
            f = x.t.is_u ? (float)x.v : (float)(int64_t)x.v;
        } else {
            f = x.t.is_u ? (double)x.v : (double)(int64_t)x.v;
        }
        *out = sc_fold_from_double(f, to);
        return true;
    }
    if (to.kind != SC_C_INT || to.bits == 0 || to.bits > 64) return false;
    if (sc_fold_is_float(x)) {
        double f = sc_fold_double(x);
        double end = 2.0 * (double)(UINT64_C(1) << (to.bits - 1U - !to.is_u)); /* The first value too large. */
        bool above = to.is_u ? f > -1.0 : f >= -end || f > -end - 1.0; /* False for a NaN. */
        if (!above || f >= end) return false;
        x = (ScConstVal){ to.is_u ? (uint64_t)f : (uint64_t)(int64_t)f, to };
    }
    *out = sc_fold_conv(x, to);
    return true;
}

/* Whether converting `from` to `to` changed the value in a way that a C
 * compiler reports for a constant: a dropped fraction, an inexact integer, or
 * lost high bits. A mere change of sign, such as -1 in a uint8_t, is not. */
static bool sc_fold_narrows(ScConstVal from, ScConstVal to) {
    if (to.t.kind == SC_C_BOOL) return false;
    if (sc_fold_is_float(from)) {
        return !sc_fold_is_float(to) && (to.t.is_u ? (double)to.v : (double)(int64_t)to.v) != sc_fold_double(from);
    }
    if (sc_fold_is_float(to)) {
        ScConstVal back = {};
        return !sc_fold_static_conv(to, from.t, &back) || back.v != from.v;
    }
    return tc_fold_narrows_int(
        (struct TcIntVal){ .v = from.v, .t = tc_scalar_from_ctype(from.t) },
        (struct TcIntVal){ .v = to.v, .t = tc_scalar_from_ctype(to.t) });
}

static bool sc_fold_float_binary(ScTokKind op, ScConstVal a, ScConstVal b, ScConstVal *out) {
    ScCType t = sc_ctype_common_float(a.t, b.t);
    if (!sc_fold_static_conv(a, t, &a) || !sc_fold_static_conv(b, t, &b)) return false;
    double x = sc_fold_double(a), y = sc_fold_double(b), r = 0.0;
    bool single = t.bits == 32, truth = false;
    switch (op) {
        case SC_TOK_PLUS:  r = single ? (float)x + (float)y : x + y; break;
        case SC_TOK_MINUS: r = single ? (float)x - (float)y : x - y; break;
        case SC_TOK_STAR:  r = single ? (float)x * (float)y : x * y; break;
        case SC_TOK_SLASH: r = single ? (float)x / (float)y : x / y; break;
        case SC_TOK_EQEQ:    truth = x == y; break;
        case SC_TOK_BANG_EQ: truth = x != y; break;
        case SC_TOK_LT:      truth = x < y; break;
        case SC_TOK_LT_EQ:   truth = x <= y; break;
        case SC_TOK_GT:      truth = x > y; break;
        case SC_TOK_GT_EQ:   truth = x >= y; break;
        default: return false;
    }
    if (op != SC_TOK_PLUS && op != SC_TOK_MINUS && op != SC_TOK_STAR && op != SC_TOK_SLASH) {
        *out = (ScConstVal){ truth, sc_fold_int };
        return true;
    }
    if (!isfinite(r)) return false; /* Overflow, a division by zero, or an operand that was not finite. */
    *out = sc_fold_from_double(r, t);
    return true;
}

static bool sc_fold(ScTypeChecker *tc, const ScExpr *e, ScFoldMode mode, ScConstVal *out);

static bool sc_constexpr_value(ScTypeChecker *tc, const ScAstType *ast, const ScType *type,
                               const ScExpr *init, uint64_t *bits) {
    if (!ast->is_constexpr || type == nullptr || type->is_volatile || init == nullptr) return false;
    ScCType scalar = sc_ctype_of_type(tc->ctx->target, type);
    if (!sc_ctype_is_int(scalar) || scalar.bits > 64) return false;
    ScConstVal value = {};
    if (!sc_fold(tc, init, SC_FOLD_INTEGER_CONSTANT, &value)) return false;
    *bits = sc_fold_reduce(value.v, scalar);
    return true;
}

static bool sc_fold_binary(ScTypeChecker *tc, const ScExpr *e, ScFoldMode mode, ScConstVal *out) {
    ScTokKind op = e->binary.op;
    ScConstVal a = {}, b = {};
    if (!sc_fold(tc, e->binary.lhs, mode, &a)) return false;
    if (op == SC_TOK_AMPAMP || op == SC_TOK_PIPEPIPE) {
        /* the right operand is evaluated only when it decides the result */
        if ((op == SC_TOK_AMPAMP) == !sc_fold_truth(a)) {
            if (sc_fold_strict(mode) && !sc_fold(tc, e->binary.rhs, SC_FOLD_UNEVALUATED_CONST, &b)) return false;
            *out = (ScConstVal){ op == SC_TOK_PIPEPIPE, sc_fold_int };
            return true;
        }
        if (!sc_fold(tc, e->binary.rhs, mode, &b)) return false;
        *out = (ScConstVal){ sc_fold_truth(b), sc_fold_int };
        return true;
    }
    if (!sc_fold(tc, e->binary.rhs, mode, &b)) return false;
    if (sc_fold_is_float(a) || sc_fold_is_float(b)) return sc_fold_float_binary(op, a, b, out);
    ScCType target_ty = (op == SC_TOK_LSHIFT || op == SC_TOK_RSHIFT)
        ? sc_ctype_promote(sc_fold_type(a.t))
        : sc_ctype_common(sc_fold_type(a.t), sc_fold_type(b.t));
    struct TcFoldOut res = tc_fold_binary_int(
        tc_binop_from_tok(op),
        (struct TcIntVal){ .v = a.v, .t = tc_scalar_from_ctype(a.t) },
        (struct TcIntVal){ .v = b.v, .t = tc_scalar_from_ctype(b.t) },
        tc_scalar_from_ctype(target_ty),
        (enum TcFoldMode)mode);
    if (!res.ok) return false;
    *out = (ScConstVal){ res.val.v, tc_scalar_to_ctype(res.val.t) };
    return true;
}

static bool sc_fold_impl(ScTypeChecker *tc, const ScExpr *e, ScFoldMode mode, ScConstVal *out) {
    const ScTargetInfo *target = tc->ctx->target;
    ScCType et = sc_fold_type(sc_ctype_of_expr(target, tc->ctx->diag, e));
    switch (e->kind) {
        case SC_EXPR_INT:
            if (et.bits > 64) return false;
            *out = (ScConstVal){ sc_fold_reduce(e->int_lit.val, et), et };
            return true;
        case SC_EXPR_BOOL:
            *out = (ScConstVal){ e->bool_val ? 1U : 0U, sc_fold_int };
            return true;
        case SC_EXPR_FLOAT: {
            if (mode != SC_FOLD_STATIC) return false;
            ScCType type = sc_ctype_of_expr(target, tc->ctx->diag, e);
            return type.kind == SC_C_FLOAT &&
                   sc_fold_static_conv(sc_fold_from_double(e->float_val, (ScCType){ .kind = SC_C_FLOAT, .bits = 64 }), type, out);
        }
        case SC_EXPR_CHAR:
            *out = (ScConstVal){ sc_fold_reduce((uint64_t)(int64_t)e->char_val, et), et };
            return true;
        case SC_EXPR_IDENT: {
            const ScSymEntry *sym = sc_lookup_sym_scoped(tc, e->ident);
            uint64_t bits;
            if (sym != nullptr) {
                ScCType type = sc_ctype_of_type(target, sym->type);
                if (!sym->has_int_constant && (mode != SC_FOLD_STATIC || !sym->has_static_bits)) return false;
                bits = sym->has_int_constant ? sym->int_constant : sym->static_bits;
                et = sc_fold_type(type);
                if (type.kind == SC_C_FLOAT) {
                    double f;
                    if (type.bits == 32) {
                        uint32_t word = (uint32_t)bits;
                        float single;
                        memcpy(&single, &word, sizeof single);
                        f = single;
                    } else {
                        memcpy(&f, &bits, sizeof f);
                    }
                    *out = sc_fold_from_double(f, type);
                    return true;
                }
            } else {
                size_t earlier = sc_earlier_global(tc, e->ident);
                if (earlier == SIZE_MAX) return false;
                const ScDecl *decl = tc->earlier_decls[earlier];
                if (!decl->global.type->is_constexpr || decl->global.init == nullptr) return false;
                ScEarlyConstant *cached = &tc->earlier_constants[earlier];
                if (!cached->checked) {
                    cached->checked = true;
                    size_t saved = tc->earlier_decl_count, saved_order = tc->decl_order;
                    uint32_t saved_tu = tc->current_tu_id;
                    tc->earlier_decl_count = earlier;
                    tc->decl_order = earlier;
                    tc->current_tu_id = decl->tu_id;
                    (void)sc_check_expr_as(tc, decl->global.init, e->ty);
                    cached->known = sc_constexpr_value(tc, decl->global.type, e->ty, decl->global.init, &cached->bits);
                    tc->earlier_decl_count = saved;
                    tc->decl_order = saved_order;
                    tc->current_tu_id = saved_tu;
                }
                if (!cached->known) return false;
                bits = cached->bits;
            }
            if (et.bits > 64) return false;
            *out = (ScConstVal){ sc_fold_reduce(bits, et), et };
            return true;
        }
        case SC_EXPR_INIT_LIST: {
            ScCType type = sc_ctype_of_type(target, e->ty);
            if (mode == SC_FOLD_VALUE || type.kind == SC_C_OTHER || type.bits > 64 || e->init_list.count > 1 ||
                (mode != SC_FOLD_STATIC && !sc_ctype_is_int(type))) return false;
            ScConstVal item = { 0, sc_fold_int };
            if (e->init_list.count == 1 && !sc_fold(tc, e->init_list.items[0].value, mode, &item)) return false;
            if (mode == SC_FOLD_STATIC) return sc_fold_static_conv(item, type, out);
            *out = sc_fold_conv(item, type);
            return true;
        }
        case SC_EXPR_TYPE_QUERY: {
            if (!e->type_query.alignment) {
                if (sc_fold_strict(mode)) {
                    if (!sc_complete_object_type(tc, e->type_query.resolved_type)) return false;
                    *out = (ScConstVal){ e->type_query.value, et };
                    return true;
                }
                ScType *t = sc_resolve_type(tc, e->type_query.target_type);
                *out = (ScConstVal){ sc_layout_of(target, t).size, et };
                return true;
            }
            uint64_t alignment = e->type_query.value;
            /* Bitfield widths are folded while the surrounding record is laid out. */
            if (e->ty == nullptr && !sc_resolve_alignment(tc, e, &alignment)) return false;
            if (e->ty != nullptr && e->ty->kind == SC_TY_ERROR) return false;
            *out = (ScConstVal){ alignment, sc_ctype_of_type(target, tc->ctx->ty_usize) };
            return true;
        }
        case SC_EXPR_SIZEOF_EXPR: {
            const ScExpr *operand = e->sizeof_expr.expr;
            const ScType *t = operand != nullptr ? operand->ty : nullptr;
            if (t == nullptr || t->kind == SC_TY_ERROR) return false;
            if (sc_fold_strict(mode) && !sc_complete_object_type(tc, t)) return false;
            *out = (ScConstVal){ e->sizeof_expr.value, et };
            return true;
        }
        case SC_EXPR_CAST: {
            ScCType to = sc_ctype_of_expr(target, tc->ctx->diag, e);
            if (mode != SC_FOLD_STATIC && to.kind != SC_C_BOOL && (!sc_ctype_is_int(to) || to.bits > 64)) return false;
            ScConstVal x = {};
            if (!sc_fold(tc, e->cast.expr, mode, &x)) return false;
            if (mode == SC_FOLD_STATIC) {
                if (!sc_fold_static_conv(x, to, out)) return false;
                if (to.kind == SC_C_BOOL) out->t = sc_fold_int;
                return true;
            }
            *out = sc_fold_conv(x, to.kind == SC_C_BOOL ? (ScCType){ SC_C_BOOL, 1, true, false } : to);
            if (to.kind == SC_C_BOOL) out->t = sc_fold_int;
            return true;
        }
        case SC_EXPR_UNARY: {
            ScConstVal x = {};
            if (!sc_fold(tc, e->unary.operand, mode, &x)) return false;
            if (sc_fold_is_float(x)) {
                if (e->unary.op == SC_TOK_BANG) {
                    *out = (ScConstVal){ !sc_fold_truth(x), sc_fold_int };
                    return true;
                }
                if (e->unary.op != SC_TOK_PLUS && e->unary.op != SC_TOK_MINUS) return false;
                *out = e->unary.op == SC_TOK_PLUS ? x : sc_fold_from_double(-sc_fold_double(x), x.t);
                return true;
            }
            ScCType t = sc_ctype_promote(sc_fold_type(x.t));
            struct TcFoldOut res = tc_fold_unary_int(
                tc_unaryop_from_tok(e->unary.op),
                (struct TcIntVal){ .v = x.v, .t = tc_scalar_from_ctype(x.t) },
                tc_scalar_from_ctype(t),
                (enum TcFoldMode)mode);
            if (!res.ok) return false;
            *out = (ScConstVal){ res.val.v, tc_scalar_to_ctype(res.val.t) };
            return true;
        }
        case SC_EXPR_BINARY:
            return sc_fold_binary(tc, e, mode, out);
        case SC_EXPR_TERNARY: {
            ScConstVal c = {}, x = {}, y = {};
            if (!sc_fold(tc, e->ternary.cond, mode, &c)) return false;
            /* C evaluates only the chosen arm, but the result has the common type of both */
            if (!sc_fold(tc, sc_fold_truth(c) ? e->ternary.then_expr : e->ternary.else_expr, mode, &x)) return false;
            const ScExpr *other = sc_fold_truth(c) ? e->ternary.else_expr : e->ternary.then_expr;
            if (sc_fold_strict(mode) && !sc_fold(tc, other, SC_FOLD_UNEVALUATED_CONST, &y)) return false;
            y.t = sc_ctype_of_expr(target, tc->ctx->diag, other);
            if (mode == SC_FOLD_STATIC) {
                ScCType floating = sc_ctype_common_float(x.t, y.t);
                if (floating.kind == SC_C_FLOAT) return sc_fold_static_conv(x, floating, out);
            }
            y.t = sc_fold_type(y.t);
            ScCType t = sc_ctype_common(sc_fold_type(x.t), y.t);
            if (!sc_ctype_is_int(t) || t.bits > 64) return false;
            *out = sc_fold_conv(x, t);
            return true;
        }
        default:
            return false;
    }
}

static bool sc_fold(ScTypeChecker *tc, const ScExpr *e, ScFoldMode mode, ScConstVal *out) {
    if (e == nullptr) return false;
    ScDiagEngine *diag = tc->ctx->diag;
    if (!sc_recursion_enter(diag, e->span)) return false;
    bool result = sc_fold_impl(tc, e, mode, out);
    sc_recursion_leave(diag);
    return result;
}

/* The value of an integer constant expression, or false if `e` is not one.
 * Unsigned values above INT64_MAX come back as their two's complement bits. */
static bool sc_eval_const_int(ScTypeChecker *tc, const ScExpr *e, int64_t *out) {
    ScConstVal v = {};
    if (!sc_fold(tc, e, SC_FOLD_VALUE, &v)) return false;
    *out = (int64_t)v.v;
    return true;
}

/* The value of a scalar initializer with static storage in a slot of type
 * `type`, as ScExpr.static_bits describes it. False if it is not an arithmetic
 * constant or its value does not fit a floating or integer slot at all. */
static bool sc_static_value(ScTypeChecker *tc, const ScType *type, const ScExpr *init, uint64_t *bits, bool *narrows) {
    ScCType to = sc_ctype_of_type(tc->ctx->target, type);
    if (to.kind == SC_C_OTHER || to.bits == 0 || to.bits > 64) return false;
    ScConstVal from = {}, value = {};
    if (!sc_fold(tc, init, SC_FOLD_STATIC, &from) || !sc_fold_static_conv(from, to, &value)) return false;
    *narrows = sc_fold_narrows(from, value);
    *bits = value.v;
    if (to.kind == SC_C_FLOAT && to.bits == 32) {
        float single = (float)sc_fold_double(value);
        uint32_t word;
        memcpy(&word, &single, sizeof word);
        *bits = word;
    }
    return true;
}

/* Reduces a bitfield's static value from its declared type to its width. */
static void sc_static_bitfield(const ScTypeChecker *tc, const ScStructField *field, ScExpr *init) {
    ScCType type = sc_ctype_of_type(tc->ctx->target, field->type);
    if (!field->is_bitfield || !init->has_static_bits || !sc_ctype_is_int(type) || field->bit_width >= type.bits) return;
    ScCType narrow = type;
    narrow.bits = field->bit_width;
    uint64_t reduced = sc_fold_reduce(init->static_bits, narrow);
    if (reduced != init->static_bits) init->static_narrows = true;
    init->static_bits = reduced;
}

/* Later static initializers can read an initialized const scalar. */
static void sc_record_static_value(ScTypeChecker *tc, ScSymEntry *entry, const ScAstType *ast, const ScExpr *init) {
    bool constant = ast->is_constexpr || (entry->is_const && entry->is_static_storage &&
                                          !entry->is_atomic && !entry->is_thread_local);
    if (!constant || init == nullptr || entry->type == nullptr || entry->type->is_volatile) return;
    bool narrows;
    entry->has_static_bits = sc_static_value(tc, entry->type, init, &entry->static_bits, &narrows);
}

static void sc_check_switch_label(ScTypeChecker *tc, ScSwitchCase *cases, size_t index,
                                  ScCType promoted) {
    ScSwitchCase *label = &cases[index];
    if (!label->is_default) {
        ScType *type = sc_check_unevaluated(tc, label->label);
        if (type == tc->ctx->ty_error) return;
        ScConstVal folded = {};
        if (!sc_ctype_is_int(sc_ctype_of_type(tc->ctx->target, type)) ||
            !sc_fold(tc, label->label, SC_FOLD_INTEGER_CONSTANT, &folded)) {
            sc_diag_error(tc->ctx->diag, "SC0124", label->label->span,
                          "case label must be a valid integer constant expression");
            return;
        }
        if (!sc_ctype_is_int(promoted) || promoted.bits > 64) return;
        label->value = (int64_t)sc_fold_conv(folded, promoted).v;
        label->valid_value = true;
    }
    if (index > 0) {
        struct TcSwitchCase stack_cases[64];
        struct TcSwitchCase *prior = index <= 64U ? stack_cases : malloc(index * sizeof *prior);
        if (prior == nullptr) abort();
        for (size_t i = 0; i < index; ++i) {
            prior[i] = (struct TcSwitchCase){
                .is_default = cases[i].is_default,
                .valid_value = cases[i].valid_value,
                .value = cases[i].value,
            };
        }
        struct TcSwitchCase cur = {
            .is_default = label->is_default,
            .valid_value = label->valid_value,
            .value = label->value,
        };
        bool dup = tc_check_switch_dup(
            (sc_slice_c_struct_TcSwitchCase){ .ptr = prior, .len = index }, cur);
        if (prior != stack_cases) free(prior);
        if (dup) {
            sc_diag_error(tc->ctx->diag, "SC0124", label->span, label->is_default
                          ? "duplicate default label" : "duplicate case value after conversion to the switch type");
        }
    }
}

static bool sc_array_bound(ScTypeChecker *tc, ScExpr *expr, ScSpan span, uint64_t *length) {
    if (expr == nullptr) {
        sc_diag_error(tc->ctx->diag, "SC0206", span, "fixed arrays require a specified bound");
        return false;
    }
    bool was_checking_bound = tc->checking_array_bound;
    tc->checking_array_bound = true;
    ScType *type = sc_check_expr(tc, expr);
    tc->checking_array_bound = was_checking_bound;
    if (type == tc->ctx->ty_error) return false;
    ScCType ctype = sc_ctype_of_type(tc->ctx->target, type);
    ScConstVal folded = {};
    if (!sc_ctype_is_int(ctype) || !sc_fold(tc, expr, SC_FOLD_INTEGER_CONSTANT, &folded)) {
        sc_diag_error(tc->ctx->diag, "SC0206", expr->span,
                      "array bound must be a valid integer constant expression; variable-length arrays are forbidden");
        return false;
    }
    if (folded.v == 0 || (!folded.t.is_u && (int64_t)folded.v < 0)) {
        sc_diag_error(tc->ctx->diag, "SC0206", expr->span, "array bound must be positive");
        return false;
    }
    *length = folded.v;
    return true;
}

/* A tag initializer's value: an enumeration constant, which only a file-scope
 * constant symbol can name (a local of the same name would shadow it), or an
 * integer constant expression. */
static bool sc_fold_tag(ScTypeChecker *tc, const ScExpr *e, int64_t *out) {
    if (e->kind == SC_EXPR_IDENT) {
        const ScSymEntry *sym = sc_lookup_sym_scoped(tc, e->ident);
        return sym != nullptr && sym->is_const && sym->scope_depth == 0 &&
               sc_lookup_enum_val(tc->ctx, e->ident, out);
    }
    return sc_eval_const_int(tc, e, out);
}
/* M5b: bit width of an integer type usable as a C23 bitfield base, or 0 if not allowed. */
static uint32_t sc_bitfield_type_bits(const ScTargetInfo *t, const ScType *ty) {
    if (ty == nullptr) return 0;
    enum TcPrimKind pk = ty->kind == SC_TY_PRIM ? (enum TcPrimKind)ty->prim : TC_PRIM_VOID;
    uint32_t bitint_bits = ty->kind == SC_TY_BITINT ? ty->bitint.bits : 0U;
    uint32_t prim_bytes = ty->kind == SC_TY_PRIM ? (uint32_t)sc_layout_prim(t, ty->prim).size : 0U;
    return tc_bitfield_type_bits((enum TcTypeKind)ty->kind, pk, bitint_bits, prim_bytes);
}

/* M5b: validate `T name : N;` and record the width (layout assigns bit_offset). */
static void sc_check_bitfield_decl(ScTypeChecker *tc, const ScStructInfo *si, ScStructField *sf,
                                   const ScFieldDecl *fd) {
    ScDiagEngine *diag = tc->ctx->diag;
    sf->is_bitfield = true;
    sf->bit_width = 0;
    uint32_t type_bits = sc_bitfield_type_bits(tc->ctx->target, sf->type);
    struct TcBitfieldIn in = {
        .is_union_variant = fd->is_union_variant,
        .is_tagged_union = si->is_tagged_union,
        .is_union = si->is_union,
        .is_packed = si->is_packed,
        .type_bits = type_bits,
        .width_is_const_int = true,
        .width = 1,
        .has_name = false,
        .is_owned = false,
    };
    enum TcBitfieldErr err = tc_check_bitfield_decl(in);
    if (err == TC_BF_OK) {
        int64_t w = 0;
        ScType *width_type = sc_check_unevaluated(tc, fd->bit_width);
        in.width_is_const_int = sc_ctype_is_int(sc_ctype_of_type(tc->ctx->target, width_type)) &&
                                sc_eval_const_int(tc, fd->bit_width, &w);
        in.width = w;
        in.has_name = fd->name != SC_SYM_NONE;
        in.is_owned = sc_type_is_owned(sf->type);
        err = tc_check_bitfield_decl(in);
        if (err == TC_BF_OK) {
            sf->bit_width = (uint8_t)w;
            return;
        }
    }
    switch (err) {
        case TC_BF_UNION:
            sc_diag_error(diag, "SC0223", fd->span, "bitfields are not allowed in unions or tagged-union records");
            return;
        case TC_BF_PACKED:
            sc_diag_error(diag, "SC0223", fd->span, "bitfields in [[sc::packed]] records are not supported");
            return;
        case TC_BF_BAD_TYPE:
            sc_diag_error(diag, "SC0223", fd->span,
                          "bitfield type must be bool, an integer type, or _BitInt(N) with N <= 64");
            return;
        case TC_BF_NON_CONST:
            sc_diag_error(diag, "SC0223", fd->span, "bitfield width must be an integer constant expression");
            return;
        case TC_BF_BAD_WIDTH:
            sc_diag_error(diag, "SC0223", fd->span, "bitfield width is negative or exceeds the width of its type");
            return;
        case TC_BF_NAMED_ZERO:
            sc_diag_error(diag, "SC0223", fd->span, "a zero-width bitfield must be unnamed");
            return;
        case TC_BF_OWNED:
            sc_diag_error(diag, "SC0223", fd->span, "bitfield type must not be owned");
            return;
        case TC_BF_OK:
            return;
    }
}

/* ---------------------------------------------------------------------------
 * M5c: safe-mode contracts for the zero-libc sc_* built-ins.
 * Each contract is a row of sema/builtins.c.
 *
 * - (ptr, len) built-ins need a proven byte extent for every pointer operand.
 *   Type checking records the obligation and CFG range analysis discharges it.
 * - NUL-terminated string built-ins accept literals and checked CRT arguments.
 *   A local `const char *` initialized from one retains that proof if it is
 *   never reassigned or address-taken (resolved at function end).
 * - Raw page lifetime operations are disabled. Use `arena A`.
 * ------------------------------------------------------------------------- */

static void sc_check_builtin_contract(ScTypeChecker *tc, ScExpr *call, const ScBuiltin *builtin) {
    const char *fname = builtin->name;
    const ScBuiltinContract *r = &builtin->contract;
    ScDiagEngine *diag = tc->ctx->diag;
    char msg[256];
    if (r->gated) {
        snprintf(msg, sizeof msg, "%s manages unchecked page lifetimes; use `arena A` for checked allocation", fname);
        sc_diag_error(diag, "SC0225", call->span, msg);
        return;
    }
    if (tc->unevaluated) return;
    for (int k = 0; k < 2; ++k) {
        int idx = r->str_args[k];
        if (idx < 0 || (size_t)idx >= call->call.arg_count) continue;
        const ScExpr *a = call->call.args[idx];
        if (sc_require_cstr(tc, a, false)) continue;
        snprintf(msg, sizeof msg,
                 "%s needs a NUL-terminated string: use a literal, a checked argv string, "
                 "or an unmodified `const char *` copy", fname);
        sc_diag_error(diag, "SC0225", a->span, msg);
    }
    if (r->len_arg >= 0 && call->call.extent_check == nullptr) {
        ScExtentCheck *check = sc_arena_alloc(tc->ctx->arena, ScExtentCheck);
        *check = sc_extent_check(call, builtin);
        check->next = tc->ctx->extent_checks;
        tc->ctx->extent_checks = check;
        call->call.extent_check = check;
    }
}

/* The type of one call of a built-in whose row leaves types to the arguments. */
static ScType *sc_builtin_call_type(ScArena *a, const ScBuiltin *row, ScType *ret) {
    ScType *t = sc_arena_alloc(a, ScType);
    t->kind = SC_TY_FUNC;
    t->func.builtin = row;
    t->func.has_body = true;
    t->func.needs_direct_call = true;
    t->func.ret = ret;
    t->func.param_count = row->sig.param_count;
    t->func.params = sc_arena_alloc_array(a, ScType *, row->sig.param_count);
    return t;
}

static bool sc_is_error_type(const ScType *t) { return t == nullptr || t->kind == SC_TY_ERROR; }

/* sc_thread_spawn(fn, arg) and sc_thread_scope_spawn(&scope, fn, arg). Returns
 * nullptr if there is an error, as do the next two. */
static ScType *sc_check_spawn_call(ScTypeChecker *tc, ScExpr *e, const ScBuiltin *row) {
    ScArena *a = tc->ctx->arena;
    ScDiagEngine *diag = tc->ctx->diag;
    bool scoped = row->id == SC_BI_THREAD_SCOPE_SPAWN;
    struct TcSpawnIn in = {
        .scoped = scoped,
        .arg_count = e->call.arg_count,
        .expected_params = row->sig.param_count,
    };
    const ScExpr *fn = nullptr;
    ScExpr *arg = nullptr;
    ScType *fn_ty = nullptr;
    if (e->call.arg_count == row->sig.param_count) {
        if (scoped) {
            const ScType *scope = e->call.args[0]->ty;
            in.scope_is_error = sc_is_error_type(scope);
            if (!in.scope_is_error) {
                in.scope_kind = (enum TcTypeKind)scope->kind;
                in.scope_is_owned = scope->kind == SC_TY_PTR && scope->ptr.is_owned;
                in.scope_has_inner = scope->kind == SC_TY_PTR && scope->ptr.inner != nullptr;
                if (in.scope_has_inner) {
                    in.scope_inner_const = scope->ptr.inner->is_const;
                    in.scope_inner_kind = (enum TcTypeKind)scope->ptr.inner->kind;
                    in.scope_inner_is_thread_scope = scope->ptr.inner->kind == SC_TY_STRUCT &&
                                                     scope->ptr.inner->record != nullptr &&
                                                     scope->ptr.inner->record->is_thread_scope;
                }
            }
        }
        fn = e->call.args[scoped ? 1 : 0];
        arg = e->call.args[scoped ? 2 : 1];
        in.fn_arg_is_error = sc_is_error_type(fn->ty);
        if (!in.fn_arg_is_error) {
            fn_ty = fn->ty->kind == SC_TY_PTR ? fn->ty->ptr.inner : fn->ty;
            if (fn_ty != nullptr) {
                in.fn_ty_kind = (enum TcTypeKind)fn_ty->kind;
                if (fn_ty->kind == SC_TY_FUNC) {
                    in.fn_is_foreign_or_filc = fn_ty->func.is_foreign || fn_ty->func.is_filc_extern;
                    in.fn_is_unsafe = fn_ty->func.is_unsafe;
                    in.fn_is_variadic = fn_ty->func.is_variadic;
                    in.fn_needs_direct_call = fn_ty->func.needs_direct_call;
                    in.fn_requires_lock_count = fn_ty->func.requires_lock_count;
                    in.fn_param_count = fn_ty->func.param_count;
                    in.fn_has_ret = fn_ty->func.ret != nullptr;
                    if (in.fn_has_ret) {
                        in.fn_ret_kind = (enum TcTypeKind)fn_ty->func.ret->kind;
                        in.fn_ret_prim = fn_ty->func.ret->kind == SC_TY_PRIM
                                             ? (enum TcPrimKind)fn_ty->func.ret->prim
                                             : TC_PRIM_VOID;
                    }
                }
            }
        }
    }
    enum TcSpawnErr err = tc_check_spawn_call(in);
    switch (err) {
        case TC_SPAWN_OK:
            break;
        case TC_SPAWN_SILENT_ERROR:
            return nullptr;
        case TC_SPAWN_ARITY_SCOPED:
            sc_diag_error(diag, "SC0214", e->span,
                          "sc_thread_scope_spawn requires exactly 3 arguments: (&scope, fn, arg)");
            return nullptr;
        case TC_SPAWN_ARITY_UNSCOPED:
            sc_diag_error(diag, "SC0214", e->span,
                          "sc_thread_spawn requires exactly 2 arguments: (fn, arg)");
            return nullptr;
        case TC_SPAWN_BAD_SCOPE:
            sc_diag_error(diag, "SC0703", e->call.args[0]->span,
                          "sc_thread_scope_spawn first argument must be a mutable pointer to ScThreadScope");
            return nullptr;
        case TC_SPAWN_NOT_FUNC:
            sc_diag_error(diag, "SC0214", fn->span, "thread spawn callee must be a function or function pointer");
            return nullptr;
        case TC_SPAWN_FOREIGN:
            sc_diag_error(diag, "SC0226", fn->span, "cannot spawn an unchecked foreign function");
            return nullptr;
        case TC_SPAWN_UNSAFE:
            sc_diag_error(diag, "SC0204", fn->span, "cannot spawn a compiler-reserved unsafe function");
            return nullptr;
        case TC_SPAWN_VARIADIC:
            sc_diag_error(diag, "SC0205", fn->span, "cannot spawn a variadic function");
            return nullptr;
        case TC_SPAWN_DIRECT_BUILTIN:
            sc_diag_error(diag, "SC0225", fn->span, "cannot spawn a direct-call built-in function");
            return nullptr;
        case TC_SPAWN_REQUIRES_LOCK:
            sc_diag_emit(diag, SC_DIAG_ERROR, "SC0703", fn->span,
                         "cannot spawn a [[sc::requires_lock]] function on another thread", nullptr, 0,
                         "mutex ownership is thread-local and cannot transfer across thread spawn boundaries",
                         "acquire the mutex inside the spawned thread using ScLockGuard / sc_lock_acquire");
            return nullptr;
        case TC_SPAWN_BAD_PARAM_COUNT:
            sc_diag_error(diag, "SC0214", fn->span, "spawned thread function must accept exactly 1 argument");
            return nullptr;
        case TC_SPAWN_BAD_RET_TYPE:
            sc_diag_error(diag, "SC0214", fn->span,
                          "spawned thread function must return void or a scalar integer/bool/enum type");
            return nullptr;
    }
    ScType *type = sc_builtin_call_type(a, row, sc_builtin_ctype(a, tc->ctx, row->sig.ret));
    ScType **param = type->func.params;
    if (scoped) *param++ = sc_builtin_ctype(a, tc->ctx, row->sig.params[0]);
    param[0] = sc_make_ptr(a, fn_ty, false, false);
    param[1] = fn_ty->func.params[0];
    if (sc_type_is_owned(param[1])) sc_plan_temporary_move(tc, arg);
    return type;
}

/* sc_cell_get(&cell), sc_cell_set(&cell, value), sc_cell_replace(&cell, value) */
static ScType *sc_check_cell_call(ScTypeChecker *tc, const ScExpr *e, const ScBuiltin *row) {
    ScArena *a = tc->ctx->arena;
    struct TcCellIn in = {
        .arg_count = e->call.arg_count,
        .expected_params = row->sig.param_count,
    };
    const ScType *cell = e->call.arg_count == row->sig.param_count ? e->call.args[0]->ty : nullptr;
    if (cell != nullptr) {
        in.has_arg0_type = true;
        in.arg0_kind = (enum TcTypeKind)cell->kind;
        if (cell->kind == SC_TY_PTR && cell->ptr.inner != nullptr) {
            in.arg0_has_inner = true;
            in.arg0_inner_kind = (enum TcTypeKind)cell->ptr.inner->kind;
            in.arg0_inner_is_cell = cell->ptr.inner->kind == SC_TY_STRUCT &&
                                    cell->ptr.inner->record != nullptr &&
                                    cell->ptr.inner->record->is_cell;
        }
    }
    enum TcCellErr err = tc_check_cell_call(in);
    if (err == TC_CELL_ARITY) {
        sc_diag_error(tc->ctx->diag, "SC0704", e->span, "cell primitive called with wrong number of arguments");
        return nullptr;
    }
    if (err == TC_CELL_NOT_CELL_PTR) {
        sc_diag_error(tc->ctx->diag, "SC0704", e->call.args[0]->span,
                      "cell primitive requires a pointer to a [[sc::cell]] struct");
        return nullptr;
    }
    ScType *value = sc_arena_alloc(a, ScType);
    value->kind = SC_TY_STRUCT;
    value->record = cell->ptr.inner->record;
    ScType *type = sc_builtin_call_type(a, row, row->sig.ret == SC_BT_VOID ? tc->ctx->ty_void : value);
    type->func.params[0] = sc_make_ptr(a, sc_clone_with_const(a, value, true), false, false);
    if (row->sig.param_count == 2) type->func.params[1] = value;
    return type;
}

/* C23 <stdckdint.h>: bool ckd_add(T *result, a, b), ckd_sub, ckd_mul */
static ScType *sc_check_ckd_call(ScTypeChecker *tc, const ScExpr *e, const ScBuiltin *row) {
    ScArena *a = tc->ctx->arena;
    struct TcCkdIn in = {
        .arg_count = e->call.arg_count,
        .expected_params = row->sig.param_count,
    };
    const ScType *result = nullptr;
    if (e->call.arg_count == row->sig.param_count && row->sig.param_count == 3U) {
        for (size_t i = 0; i < 3; ++i) {
            const ScType *arg = e->call.args[i]->ty;
            if (arg != nullptr && arg->kind == SC_TY_ERROR) in.any_arg_error = true;
        }
        result = e->call.args[0]->ty;
        if (result != nullptr) {
            in.arg0_has_type = true;
            in.arg0_kind = (enum TcTypeKind)result->kind;
            if (result->kind == SC_TY_PTR && result->ptr.inner != nullptr) {
                in.arg0_has_inner = true;
                in.arg0_inner_const = result->ptr.inner->is_const;
                in.arg0_inner_kind = (enum TcTypeKind)result->ptr.inner->kind;
                in.arg0_inner_prim = result->ptr.inner->kind == SC_TY_PRIM
                                         ? (enum TcPrimKind)result->ptr.inner->prim
                                         : TC_PRIM_VOID;
            }
        }
        const ScType *a1 = e->call.args[1]->ty;
        const ScType *a2 = e->call.args[2]->ty;
        in.arg1_kind = a1 != nullptr ? (enum TcTypeKind)a1->kind : TC_TY_ERROR;
        in.arg1_prim = (a1 != nullptr && a1->kind == SC_TY_PRIM) ? (enum TcPrimKind)a1->prim : TC_PRIM_VOID;
        in.arg2_kind = a2 != nullptr ? (enum TcTypeKind)a2->kind : TC_TY_ERROR;
        in.arg2_prim = (a2 != nullptr && a2->kind == SC_TY_PRIM) ? (enum TcPrimKind)a2->prim : TC_PRIM_VOID;
    }
    enum TcCkdErr err = tc_check_ckd_call(in);
    switch (err) {
        case TC_CKD_OK:
            break;
        case TC_CKD_SILENT_ERROR:
            return nullptr;
        case TC_CKD_ARITY:
            sc_diag_error(tc->ctx->diag, "SC0214", e->span, "checked arithmetic built-in requires exactly 3 arguments");
            return nullptr;
        case TC_CKD_BAD_RESULT_PTR:
            sc_diag_error(tc->ctx->diag, "SC0214", e->call.args[0]->span,
                          "checked arithmetic result argument must be a non-const pointer to a standard signed or unsigned integer type");
            return nullptr;
        case TC_CKD_BAD_ARG1:
            sc_diag_error(tc->ctx->diag, "SC0214", e->call.args[1]->span,
                          "checked arithmetic operand must have a standard signed or unsigned integer type");
            return nullptr;
        case TC_CKD_BAD_ARG2:
            sc_diag_error(tc->ctx->diag, "SC0214", e->call.args[2]->span,
                          "checked arithmetic operand must have a standard signed or unsigned integer type");
            return nullptr;
    }
    ScType *type = sc_builtin_call_type(a, row, tc->ctx->ty_bool);
    type->func.params[0] = sc_make_ptr(a, sc_clone_with_const(a, result->ptr.inner, false), false, false);
    type->func.params[1] = e->call.args[1]->ty;
    type->func.params[2] = e->call.args[2]->ty;
    return type;
}

/* Check a call of a built-in beyond what every call needs. Returns the type of
 * the function called, or nullptr if there is an error. */
static ScType *sc_check_builtin_call(ScTypeChecker *tc, ScExpr *e, const ScBuiltin *row) {
    switch (row->id) {
    case SC_BI_THREAD_SPAWN:
    case SC_BI_THREAD_SCOPE_SPAWN: return sc_check_spawn_call(tc, e, row);
    case SC_BI_CELL_GET:
    case SC_BI_CELL_SET:
    case SC_BI_CELL_REPLACE: return sc_check_cell_call(tc, e, row);
    case SC_BI_CKD_ADD:
    case SC_BI_CKD_SUB:
    case SC_BI_CKD_MUL: return sc_check_ckd_call(tc, e, row);
    case SC_BI_MUTEX_LOCK:
    case SC_BI_MUTEX_UNLOCK:
        sc_check_manual_lock(tc, e, row);
        return e->call.callee->ty;
    default:
        sc_check_builtin_contract(tc, e, row);
        return e->call.callee->ty;
    }
}

/* M5c: resolve deferred string-provenance checks at the end of a function body. */
static void sc_flush_string_proofs(ScTypeChecker *tc) {
    for (const ScCstrUse *use = tc->cstr_uses; use != nullptr; use = use->next) {
        for (const ScCstrProof *proof = use->proof; proof != nullptr; proof = proof->source) {
            if (tc->decl_mutated[proof->decl_id]) {
                sc_diag_error(tc->ctx->diag, "SC0225", use->span,
                              "NUL termination cannot be proven: the string or one of its source locals "
                              "was reassigned or address-taken");
                break;
            }
        }
    }
    tc->cstr_uses = nullptr;
}

static void sc_check_stmt_impl(ScTypeChecker *tc, ScStmt *s);

static void sc_check_stmt(ScTypeChecker *tc, ScStmt *s) {
    if (s == nullptr) return;
    ScDiagEngine *diag = tc->ctx->diag;
    if (!sc_recursion_enter(diag, s->span)) return;
    const ScJumpScope *parent = tc->jump_scope;
    if (s->kind == SC_STMT_BLOCK || s->kind == SC_STMT_FOR || s->kind == SC_STMT_SWITCH) {
        ScJumpScope *scope = sc_arena_alloc(tc->ctx->arena, ScJumpScope);
        *scope = (ScJumpScope){ .parent = parent, .depth = tc->scope_depth + 1 };
        tc->jump_scope = scope;
    }
    sc_check_stmt_impl(tc, s);
    tc->jump_scope = parent;
    sc_recursion_leave(diag);
}

static void sc_check_stmt_impl(ScTypeChecker *tc, ScStmt *s) {
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            tc->scope_depth++;
            for (size_t i = 0; i < s->block.count; ++i) {
                sc_check_stmt(tc, s->block.stmts[i]);
            }
            /* A function body's end also leaves the parameters' scope. */
            bool body = tc->function != nullptr && s == tc->function->func.body;
            s->exit = sc_exit_plan_here(tc, body ? tc->param_depth - 1 : tc->scope_depth - 1, false, s->span);
            sc_pop_scope(tc);
            break;
        }
        case SC_STMT_VAR: {
            if (s->var.is_static && !s->var.is_const) {
                sc_diag_error(tc->ctx->diag, "SC0207", s->span,
                              "unsynchronized mutable static variable is forbidden in safe mode");
            }
            /* Null until the initializer gives `auto` its type. */
            ScType *ty = s->var.type->kind == SC_AST_TY_AUTO ? nullptr : sc_resolve_type(tc, s->var.type);
            if (s->var.is_static) ty = sc_static_type(tc, ty, s->var.is_const);
            if (!sc_require_complete_record(tc, ty, s->span)) return;
            /* M5d: a second declaration of a name in the same block scope
             * (C 6.7p3) was accepted and silently shadowed in native code. */
            for (size_t i = tc->sym_count; i > 0 && tc->syms[i - 1].scope_depth == tc->scope_depth; --i) {
                if (tc->syms[i - 1].name == s->var.name && tc->scope_depth > 0) {
                    sc_diag_error(tc->ctx->diag, "SC0227", s->span, "redeclaration of a variable in the same scope");
                    break;
                }
            }
            const ScCstrProof *cstr_source = nullptr;
            if (s->var.init != nullptr) {
                tc->initializing_name = s->var.name;
                tc->initializing_static = s->var.is_static;
                ScType *ity = sc_check_initializer(tc, s->var.init, ty);
                tc->initializing_static = false;
                cstr_source = sc_local_cstr(tc, s->var.init);
                tc->initializing_name = SC_SYM_NONE;
                if (ty == nullptr) {
                    /* C23 `auto x = expr;` type inference */
                    ty = sc_auto_type(tc, s->var.init, ity);
                    if (s->var.is_const) ty = sc_clone_with_const(tc->ctx->arena, ty, true);
                    if (s->var.type->is_volatile) ty = sc_qualify_volatile(tc->ctx->arena, ty);
                }
                s->var.resolved_type = ty;
                sc_check_init_value(tc, ty, ity, s->span);
            } else {
                if (ty == nullptr) {
                    sc_diag_error(tc->ctx->diag, "SC0214", s->span,
                                  "auto variable requires an initializer");
                    ty = tc->ctx->ty_error;
                }
                s->var.resolved_type = ty;
                /* A static has no definite-init tracking: it starts zero-filled. */
                if (s->var.is_static) sc_reject_zeroed(tc, ty, s->span, "this static");
            }
            /* A deferred body can run while a later declaration is still
             * visible. Give the hiding local a fresh lowering name, keeping
             * its source name for lookup and redeclaration diagnostics. */
            bool rename = tc->function != nullptr && tc->function->func.has_defer &&
                          sc_lookup_sym_scoped(tc, s->var.name) != nullptr;
            ScSymEntry *entry = sc_push_sym(tc, s->var.name, ty, s->var.is_const);
            entry->local_decl = s;
            entry->is_static_storage = s->var.is_static;
            if (rename) {
                s->var.renamed_for_defer = true;
                ScInterner *in = tc->ctx->intern;
                uint32_t before = in->count;
                char buf[64];
                for (uint32_t suffix = 0; ; ++suffix) {
                    snprintf(buf, sizeof buf, "_sc_local_%u_%u", entry->decl_id, suffix);
                    s->var.name = sc_intern(in, buf);
                    if (s->var.name > before) break;
                    if (suffix == UINT32_MAX) abort();
                }
            }
            uint64_t bits;
            if (sc_constexpr_value(tc, s->var.type, ty, s->var.init, &bits)) {
                entry->int_constant = bits;
                entry->has_int_constant = true;
            }
            sc_record_static_value(tc, entry, s->var.type, s->var.init);
            sc_check_const_array_owner(tc, ty, s->var.is_const, s->span);
            if (s->var.is_static) {
                sc_check_array_storage(tc, ty, s->span);
            } else if (sc_type_is_owned(ty)) {
                ScOwnedLifetime *lifetime = sc_arena_alloc(tc->ctx->arena, ScOwnedLifetime);
                *lifetime = (ScOwnedLifetime){ .scope_depth = tc->scope_depth, .prev = tc->owned_lifetime };
                tc->owned_lifetime = lifetime;
            }
            if (ty->kind == SC_TY_ARRAY && sc_type_needs_drop(ty)) {
                if (s->var.init == nullptr) {
                    sc_diag_error(tc->ctx->diag, "SC0301", s->span, "an owning array must be initialized at its declaration");
                } else if (s->var.init->kind != SC_EXPR_INIT_LIST) {
                    sc_diag_error(tc->ctx->diag, "SC0214", s->span, "an owning array requires a brace initializer");
                }
            }
            if (!s->var.is_static) sc_exit_push_drop(tc, s->var.name, ty, s, s->span);
            if (!s->var.is_static) s->var.vrp_binding = sc_record_vrp_binding(tc, ty);
            if (!s->var.is_static && sc_is_char_pointer(ty) && ty->ptr.inner->is_const && s->var.init != nullptr &&
                (s->var.init->kind == SC_EXPR_STR || sc_crt_string(s->var.init) || cstr_source != nullptr)) {
                ScSymEntry *entry = &tc->syms[tc->sym_count - 1];
                ScCstrProof *proof = sc_arena_alloc(tc->ctx->arena, ScCstrProof);
                *proof = (ScCstrProof){ .decl_id = entry->decl_id, .source = cstr_source,
                                        .from_crt = cstr_source != nullptr ? cstr_source->from_crt : sc_crt_string(s->var.init) };
                entry->cstr_proof = proof;
            }
            break;
        }
        case SC_STMT_EXPR:
            (void)sc_check_expr(tc, s->expr.expr);
            if (s->expr.expr->kind == SC_EXPR_BINARY && s->expr.expr->binary.overwrite != nullptr) {
                s->expr.expr->binary.overwrite->in_value = false;
                s->expr.overwrite = sc_overwrite_block(tc, s->expr.expr);
            }
            break;
        case SC_STMT_IF:
            sc_check_condition(tc, s->if_s.cond);
            sc_check_stmt(tc, s->if_s.then_br);
            sc_check_stmt(tc, s->if_s.else_br);
            break;
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE: {
            (void)sc_check_expr(tc, s->while_s.cond);
            uint32_t outer_break = tc->break_depth, outer_continue = tc->continue_depth;
            tc->break_depth = tc->continue_depth = tc->scope_depth;
            sc_check_stmt(tc, s->while_s.body);
            tc->break_depth = outer_break;
            tc->continue_depth = outer_continue;
            break;
        }
        case SC_STMT_FOR: {
            tc->scope_depth++;
            sc_check_stmt(tc, s->for_s.init);
            (void)sc_check_expr(tc, s->for_s.cond);
            (void)sc_check_expr(tc, s->for_s.step);
            /* break and continue stay in the scope of the for's own declaration */
            uint32_t outer_break = tc->break_depth, outer_continue = tc->continue_depth;
            tc->break_depth = tc->continue_depth = tc->scope_depth;
            sc_check_stmt(tc, s->for_s.body);
            tc->break_depth = outer_break;
            tc->continue_depth = outer_continue;
            s->exit = sc_exit_plan_here(tc, tc->scope_depth - 1, false, s->span);
            sc_pop_scope(tc);
            break;
        }
        case SC_STMT_RETURN: {
            if (tc->in_defer) {
                sc_diag_error(tc->ctx->diag, "SC0221", s->span, "return cannot leave a defer body");
            }
            /* M5d: C 6.8.6.4p1 and an assignable return value. Before v5.3.0
             * `return;` in an int function and `return pt;` (a struct) from
             * one were accepted. */
            const ScType *want = tc->current_ret_type;
            bool want_void = want == nullptr || (want->kind == SC_TY_PRIM && want->prim == SC_PRIM_VOID);
            if (s->ret.expr == nullptr && !want_void) {
                sc_diag_error(tc->ctx->diag, "SC0232", s->span, "`return;` without a value in a function returning a value");
            }
            if (s->ret.expr != nullptr) {
                ScType *rty = sc_check_expr(tc, s->ret.expr);
                sc_mutex_moves(tc, rty, s->ret.expr->span);
                if (want != nullptr) rty = sc_adopt_text(tc, s->ret.expr, want);
                if (want != nullptr && sc_type_is_owned(want)) sc_plan_temporary_move(tc, s->ret.expr);
                if (want != nullptr && rty != tc->ctx->ty_error) {
                    if (want_void ? !(rty->kind == SC_TY_PRIM && rty->prim == SC_PRIM_VOID)
                                  : !sc_assignable_but_null(want, rty, false)) {
                        if (!want_void && sc_owner_into_borrow(want, rty)) {
                            sc_diag_error(tc->ctx->diag, "SC0214", s->ret.expr->span, SC_OWNER_INTO_BORROW);
                        } else {
                            sc_diag_error(tc->ctx->diag, "SC0232", s->ret.expr->span,
                                          "returned value does not match the function's return type");
                        }
                    }
                }
                if (tc->current_ret_type != nullptr &&
                    tc->current_ret_type->kind == SC_TY_PTR && rty->kind == SC_TY_PTR) {
                    ScSymId want_lt = tc->current_ret_type->ptr.lifetime;
                    ScSymId got_lt = rty->ptr.lifetime;
                    /* regionck decides whether a value returned as _Static is. */
                    if (want_lt != SC_SYM_NONE && !rty->ptr.is_static_lt &&
                        got_lt != SC_SYM_NONE && got_lt != want_lt) {
                        sc_diag_error(tc->ctx->diag, "SC0404", s->ret.expr->span,
                                      "returned pointer lifetime does not match function return lifetime");
                    }
                }
            }
            s->exit = sc_exit_plan_here(tc, tc->param_depth - 1, true, s->span);
            if (s->ret.expr != nullptr && s->ret.expr->kind == SC_EXPR_IDENT) {
                /* The returned variable goes to the caller: the innermost one of that name. */
                for (uint32_t i = 0; i < s->exit.count; ++i) {
                    ScExitAction *a = &s->exit.actions[i];
                    if (a->kind == SC_EXIT_DROP && a->name == s->ret.expr->ident) {
                        a->returned = true;
                        break;
                    }
                }
            }
            break;
        }
        case SC_STMT_LABEL:
        case SC_STMT_GOTO: {
            if (tc->in_defer) {
                sc_diag_error(tc->ctx->diag, "SC0221", s->span, "label or goto is not allowed inside a defer body");
            }
            if (s->kind == SC_STMT_LABEL) {
                for (const ScJumpSite *label = tc->labels; label != nullptr; label = label->next) {
                    if (label->stmt->label_s.label != s->label_s.label) continue;
                    sc_diag_error(tc->ctx->diag, "SC0227", s->span, "duplicate label in the same function");
                    break;
                }
            }
            ScJumpSite **sites = s->kind == SC_STMT_LABEL ? &tc->labels : &tc->gotos;
            ScJumpSite *site = sc_arena_alloc(tc->ctx->arena, ScJumpSite);
            *site = (ScJumpSite){ .stmt = s, .arena = tc->current_arena, .scope = tc->jump_scope,
                                 .scope_depth = tc->scope_depth, .owned_lifetime = tc->owned_lifetime, .next = *sites };
            if (s->kind == SC_STMT_GOTO) {
                /* The label may come later: keep the cleanup stack for the plan. */
                site->exits = sc_exits_snapshot(&tc->exits, tc->ctx->arena);
                sc_exit_mark_shadowed(tc, site->exits.entries, site->exits.count);
            }
            *sites = site;
            if (s->kind == SC_STMT_LABEL) sc_check_stmt(tc, s->label_s.stmt);
            break;
        }
        case SC_STMT_DEFER: {
            bool was_deferred = tc->in_defer;
            uint32_t outer_break = tc->break_depth, outer_continue = tc->continue_depth;
            tc->function->func.has_defer = true;
            tc->in_defer = true;
            tc->break_depth = tc->continue_depth = UINT32_MAX;
            sc_check_stmt(tc, s->defer_s.body);
            tc->break_depth = outer_break;
            tc->continue_depth = outer_continue;
            tc->in_defer = was_deferred;
            ScOwnedLifetime *lifetime = sc_arena_alloc(tc->ctx->arena, ScOwnedLifetime);
            *lifetime = (ScOwnedLifetime){ .scope_depth = tc->scope_depth, .prev = tc->owned_lifetime };
            tc->owned_lifetime = lifetime;
            sc_exits_push(&tc->exits, (ScExitAction){ .kind = SC_EXIT_DEFER, .stmt = s->defer_s.body,
                                                      .depth = tc->scope_depth });
            break;
        }
        case SC_STMT_ARENA:
            s->arena_s.parent_arena = tc->current_arena;
            tc->current_arena = s;
            /* A jump out of the arena's body frees it after that scope's cleanup. */
            sc_exits_push(&tc->exits, (ScExitAction){ .kind = SC_EXIT_ARENA, .stmt = s,
                                                      .depth = tc->scope_depth + 1 });
            sc_check_stmt(tc, s->arena_s.body);
            sc_exits_pop(&tc->exits, tc->scope_depth + 1);
            tc->current_arena = s->arena_s.parent_arena;
            break;
        case SC_STMT_ARENA_RESET:
        case SC_STMT_ARENA_FREE:
            s->arena_op.region = sc_lookup_arena(tc, s->arena_op.name);
            if (s->arena_op.region == nullptr) {
                sc_diag_error(tc->ctx->diag, "SC0403", s->span,
                              "arena operation requires a lexically enclosing arena");
            }
            break;
        case SC_STMT_SWITCH: {
            ScExpr *cond = s->switch_s.cond;
            ScType *cond_type = sc_check_expr(tc, cond);
            ScCType ctype = sc_ctype_promote(sc_ctype_of_expr(tc->ctx->target, tc->ctx->diag, cond));
            if (cond_type != tc->ctx->ty_error && (!sc_ctype_is_int(ctype) || ctype.bits > 64)) {
                sc_diag_error(tc->ctx->diag, "SC0124", cond->span,
                              "switch requires an integer controlling expression up to 64 bits wide");
            }
            tc->scope_depth++;
            uint32_t outer_break = tc->break_depth;
            tc->break_depth = tc->scope_depth;
            for (size_t ci = 0; ci < s->switch_s.case_count; ++ci) {
                ScSwitchCase *c = &s->switch_s.cases[ci];
                sc_check_switch_label(tc, s->switch_s.cases, ci, ctype);
                for (size_t si = 0; si < c->stmt_count; ++si) {
                    ScStmt *cs = c->stmts[si];
                    sc_check_stmt(tc, cs);
                    /* Control enters a case at any label, so cleanup registered
                     * directly in one has no single point to run. */
                    bool owned_var = cs->kind == SC_STMT_VAR && !cs->var.is_static &&
                                     sc_type_is_owned(cs->var.resolved_type);
                    if (owned_var || cs->kind == SC_STMT_DEFER) {
                        sc_diag_error(tc->ctx->diag, "SC0236", cs->span,
                                      "put a `defer` or an owned variable in a switch case inside a block");
                    }
                }
            }
            tc->break_depth = outer_break;
            s->exit = sc_exit_plan_here(tc, tc->scope_depth - 1, false, s->span);
            sc_pop_scope(tc);
            break;
        }
        case SC_STMT_STATIC_ASSERT: {
            (void)sc_check_expr(tc, s->static_assert_s.cond);
            int64_t val = 0;
            if (!sc_eval_const_int(tc, s->static_assert_s.cond, &val) || val == 0) {
                const char *msg = s->static_assert_s.msg != SC_SYM_NONE
                                      ? sc_intern_str(tc->ctx->intern, s->static_assert_s.msg)
                                      : "static_assert condition failed";
                sc_diag_error(tc->ctx->diag, "SC0220", s->span, msg);
            }
            break;
        }
        case SC_STMT_BREAK:
        case SC_STMT_CONTINUE: {
            uint32_t target = s->kind == SC_STMT_BREAK ? tc->break_depth : tc->continue_depth;
            if (target != UINT32_MAX) s->exit = sc_exit_plan_here(tc, target, true, s->span);
            else if (tc->in_defer) {
                sc_diag_error(tc->ctx->diag, "SC0221", s->span, "break or continue cannot leave a defer body");
            }
            break;
        }
    }
    if (s->kind == SC_STMT_WHILE || s->kind == SC_STMT_DO_WHILE) sc_check_truth(tc, s->while_s.cond);
    if (s->kind == SC_STMT_FOR) sc_check_truth(tc, s->for_s.cond);
    sc_finish_full_exprs(tc, s);
}

/* What a guard or a thread scope refers to: the borrow and region checks read it from the type
 * (ADR 0010). It has no name, so a program cannot reach it. */
static void sc_runtime_holds(ScArena *a, ScStructInfo *record, ScType *referenced) {
    record->field_count = 1;
    record->fields = sc_arena_alloc_array(a, ScStructField, 1);
    record->fields[0] = (ScStructField){ .name = SC_SYM_NONE, .type = sc_make_ptr(a, referenced, false, false) };
    record->has_reference_fields = true;
}

static void sc_register_builtins(ScTypeChecker *tc) {
    ScArena *a = tc->ctx->arena;
    ScInterner *in = tc->ctx->intern;

    /* void *_Owned _Nullable malloc(size_t) */
    ScType *malloc_ty = sc_arena_alloc(a, ScType);
    malloc_ty->kind = SC_TY_FUNC;
    malloc_ty->func.is_foreign = true;
    malloc_ty->func.ret = sc_make_ptr(a, tc->ctx->ty_void, true, true);
    malloc_ty->func.param_count = 1;
    malloc_ty->func.params = sc_arena_alloc_array(a, ScType *, 1);
    malloc_ty->func.params[0] = tc->ctx->ty_usize;
    sc_push_sym(tc, sc_intern(in, "malloc"), malloc_ty, true);

    /* void free(void *_Owned _Nullable) */
    ScType *free_ty = sc_arena_alloc(a, ScType);
    free_ty->kind = SC_TY_FUNC;
    free_ty->func.is_foreign = true;
    free_ty->func.ret = tc->ctx->ty_void;
    free_ty->func.param_count = 1;
    free_ty->func.params = sc_arena_alloc_array(a, ScType *, 1);
    free_ty->func.params[0] = sc_make_ptr(a, tc->ctx->ty_void, true, true);
    sc_push_sym(tc, sc_intern(in, "free"), free_ty, true);

    /* int puts(const char *) */
    ScType *puts_ty = sc_arena_alloc(a, ScType);
    puts_ty->kind = SC_TY_FUNC;
    puts_ty->func.is_foreign = true;
    puts_ty->func.ret = tc->ctx->ty_i32;
    puts_ty->func.param_count = 1;
    puts_ty->func.params = sc_arena_alloc_array(a, ScType *, 1);
    puts_ty->func.params[0] = sc_make_ptr(a, sc_make_prim(a, SC_PRIM_CHAR, true), false, false);
    sc_push_sym(tc, sc_intern(in, "puts"), puts_ty, true);

    /* Built-in synchronization records: ScMutex and RAII ScLockGuard */
    ScStructInfo *mtx_rec = sc_arena_alloc(a, ScStructInfo);
    mtx_rec->name = sc_intern(in, "ScMutex");
    mtx_rec->value_nesting_depth = 1;
    mtx_rec->byte_size = 64;
    mtx_rec->byte_align = 8;
    mtx_rec->layout_computed = true;
    mtx_rec->is_mutex = true;
    mtx_rec->holds_mutex = true;
    mtx_rec->is_runtime_builtin = true;
    tc->ctx->mutex_record = mtx_rec;

    ScStructInfo *guard_rec = sc_arena_alloc(a, ScStructInfo);
    guard_rec->name = sc_intern(in, "ScLockGuard");
    guard_rec->value_nesting_depth = 1;
    guard_rec->byte_size = tc->ctx->target->ptr_size;
    guard_rec->byte_align = (uint32_t)tc->ctx->target->ptr_align;
    guard_rec->layout_computed = true;
    guard_rec->is_lock_guard = true;
    guard_rec->is_runtime_builtin = true;
    sc_runtime_holds(a, guard_rec, sc_runtime_type(a, mtx_rec));
    guard_rec->drop_fn = sc_intern(in, SC_BUILTINS[SC_BI_LOCK_RELEASE].name);
    guard_rec->reaches_destructor = true;
    tc->ctx->lock_guard_record = guard_rec;

    ScStructInfo *handle_rec = sc_arena_alloc(a, ScStructInfo);
    handle_rec->name = sc_intern(in, "ScJoinHandle");
    handle_rec->value_nesting_depth = 1;
    handle_rec->byte_size = tc->ctx->target->ptr_size * 2;
    handle_rec->byte_align = (uint32_t)tc->ctx->target->ptr_align;
    handle_rec->layout_computed = true;
    handle_rec->is_join_handle = true;
    handle_rec->is_runtime_builtin = true;
    handle_rec->drop_fn = sc_intern(in, SC_BUILTINS[SC_BI_THREAD_DROP_HANDLE].name);
    handle_rec->reaches_destructor = true;
    tc->ctx->join_handle_record = handle_rec;

    ScStructInfo *scope_rec = sc_arena_alloc(a, ScStructInfo);
    scope_rec->name = sc_intern(in, "ScThreadScope");
    scope_rec->value_nesting_depth = 1;
    scope_rec->byte_size = tc->ctx->target->ptr_size * 2;
    scope_rec->byte_align = (uint32_t)tc->ctx->target->ptr_align;
    scope_rec->layout_computed = true;
    scope_rec->is_thread_scope = true;
    scope_rec->is_runtime_builtin = true;
    sc_runtime_holds(a, scope_rec, tc->ctx->ty_void);
    scope_rec->drop_fn = sc_intern(in, SC_BUILTINS[SC_BI_THREAD_SCOPE_DROP].name);
    scope_rec->reaches_destructor = true;
    tc->ctx->thread_scope_record = scope_rec;


    if (tc->td_count > SIZE_MAX - 4U) abort();
    if (tc->td_count + 4U > tc->td_cap) {
        struct TcGrowPlan g = tc_plan_grow(tc->td_count + 3U, tc->td_cap, 16U, sizeof(ScTypedefEntry));
        if (!g.ok) abort();
        ScTypedefEntry *nt = realloc(tc->typedefs, g.bytes);
        if (nt == nullptr) abort();
        tc->typedefs = nt;
        tc->td_cap = g.new_cap;
    }
    tc->typedefs[tc->td_count++] = (ScTypedefEntry){ .name = mtx_rec->name, .type = sc_runtime_type(a, mtx_rec) };
    tc->typedefs[tc->td_count++] = (ScTypedefEntry){ .name = guard_rec->name, .type = sc_runtime_type(a, guard_rec) };
    tc->typedefs[tc->td_count++] = (ScTypedefEntry){ .name = handle_rec->name, .type = sc_runtime_type(a, handle_rec) };
    tc->typedefs[tc->td_count++] = (ScTypedefEntry){ .name = scope_rec->name, .type = sc_runtime_type(a, scope_rec) };

    for (size_t i = 0; i < SC_BUILTIN_COUNT; ++i) {
        const ScBuiltin *row = &SC_BUILTINS[i];
        const ScBuiltinContract *contract = &row->contract;
        ScType *ft = sc_arena_alloc(a, ScType);
        ft->kind = SC_TY_FUNC;
        ft->func.builtin = row;
        ft->func.has_body = row->home != SC_BH_SAFEC23;
        ft->func.needs_direct_call = row->home != SC_BH_SAFEC23 || contract->len_arg >= 0 ||
                                     contract->str_args[0] >= 0 || contract->gated;
        ft->func.ret = row->sig.ret == SC_BT_ANY ? tc->ctx->ty_void : sc_builtin_ctype(a, tc->ctx, row->sig.ret);
        if (row->id == SC_BI_WRITE_STDOUT) tc->stdout_type = ft;
        if (row->id == SC_BI_WRITE_STDERR) tc->stderr_type = ft;
        if (row->sig.param_count > 0 && !sc_builtin_is_generic(row)) {
            ft->func.param_count = row->sig.param_count;
            ft->func.params = sc_arena_alloc_array(a, ScType *, row->sig.param_count);
            for (uint8_t p = 0; p < row->sig.param_count; ++p) {
                ft->func.params[p] = sc_builtin_ctype(a, tc->ctx, row->sig.params[p]);
            }
        }
        sc_push_sym(tc, sc_intern(in, row->name), ft, true);
    }

    /* Unchecked int printf(const char *, ...) */
    ScType *printf_ty = sc_arena_alloc(a, ScType);
    printf_ty->kind = SC_TY_FUNC;
    printf_ty->func.ret = tc->ctx->ty_i32;
    printf_ty->func.is_foreign = true;
    printf_ty->func.is_variadic = true;
    sc_push_sym(tc, sc_intern(in, "printf"), printf_ty, true);
}

/* Token equality cannot establish that two drop attributes name the same
 * function. Keep the discarded definitions until static names are resolved. */
typedef struct ScRepeatedDrop {
    const ScDecl *decl;
    struct ScRepeatedDrop *next;
} ScRepeatedDrop;

static ScSymId sc_resolved_drop(const ScTypeChecker *tc, ScSymId name) {
    if (name == SC_SYM_NONE) return name;
    const ScSymEntry *fn = sc_lookup_sym_scoped(tc, name);
    return fn != nullptr && fn->emitted_name != SC_SYM_NONE ? fn->emitted_name : name;
}

/* Each input preprocesses headers independently. In the whole-program type
 * namespace identical tag definitions from distinct inputs share one layout.
 * Compare expanded tokens so a different header macro cannot change a layout
 * after references to it have already been resolved. */
static bool sc_merge_tags(ScSemaContext *ctx, ScTranslationUnit *tu, ScRepeatedDrop **drops) {
    ScDiagEngine *diag = ctx->diag;
    size_t n = tu->decl_count;
    if (n == 0U) return true;
    size_t total_toks = 0U;
    for (size_t i = 0U; i < n; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_STRUCT || d->kind == SC_DECL_ENUM) {
            total_toks += d->tag_token_count;
        }
    }
    struct TcTagDeclDesc decl_stack[128];
    enum TcTagMergeFlag flag_stack[128];
    struct TcTagTok tok_stack[256];
    struct TcTagDeclDesc *decls = n <= 128U ? decl_stack : malloc(n * sizeof(*decls));
    enum TcTagMergeFlag *flags = n <= 128U ? flag_stack : malloc(n * sizeof(*flags));
    struct TcTagTok *toks = total_toks <= 256U ? tok_stack : malloc(total_toks * sizeof(*toks));
    if (decls == nullptr || flags == nullptr || (total_toks > 0U && toks == nullptr)) abort();

    size_t tok_pos = 0U;
    for (size_t i = 0U; i < n; ++i) {
        const ScDecl *d = tu->decls[i];
        enum TcTagDeclKind kind = d->kind == SC_DECL_STRUCT ? TC_TDECL_STRUCT
                                : d->kind == SC_DECL_ENUM ? TC_TDECL_ENUM
                                : TC_TDECL_OTHER;
        size_t tlen = (kind != TC_TDECL_OTHER) ? d->tag_token_count : 0U;
        decls[i] = (struct TcTagDeclDesc){
            .kind = kind,
            .name = d->name,
            .tag_input = d->tag_input,
            .is_forward = d->kind == SC_DECL_STRUCT && d->record.is_forward,
            .is_union = d->kind == SC_DECL_STRUCT && d->record.is_union,
            .is_packed = d->kind == SC_DECL_STRUCT && d->record.is_packed,
            .tok_off = tok_pos,
            .tok_len = tlen,
        };
        for (size_t k = 0U; k < tlen; ++k) {
            toks[tok_pos++] = tc_tag_tok_from_sc(&d->tag_tokens[k]);
        }
    }

    struct TcTagMergeOut res = tc_merge_tags_plan(
        (sc_slice_c_struct_TcTagDeclDesc){ .ptr = decls, .len = n },
        (sc_slice_c_struct_TcTagTok){ .ptr = toks, .len = total_toks },
        (sc_slice_enum_TcTagMergeFlag){ .ptr = flags, .len = n });
    if (res.err != TC_TME_OK) {
        sc_diag_error(diag, "SC0227", tu->decls[res.err_decl_idx]->span,
                      res.err == TC_TME_FORWARD_CONFLICT
                          ? "forward declaration conflicts with the kind of this tag"
                          : "conflicting or repeated tag definition");
        if (decls != decl_stack) free(decls);
        if (flags != flag_stack) free(flags);
        if (toks != tok_stack) free(toks);
        return false;
    }

    size_t count = 0U;
    for (size_t i = 0U; i < n; ++i) {
        ScDecl *d = tu->decls[i];
        if (((uint8_t)flags[i] & (uint8_t)TC_TMF_SET_HAS_FORWARD) != 0U) {
            d->record.has_forward = true;
        }
        if (((uint8_t)flags[i] & (uint8_t)TC_TMF_DROP_REPEATED) == 0U) {
            tu->decls[count++] = d;
        } else if (d->kind == SC_DECL_STRUCT && !d->record.is_forward &&
                   (d->record.drop_fn != SC_SYM_NONE || d->record.drop_ptr_fn != SC_SYM_NONE)) {
            ScRepeatedDrop *entry = sc_arena_alloc(ctx->arena, ScRepeatedDrop);
            *entry = (ScRepeatedDrop){ .decl = d, .next = *drops };
            *drops = entry;
        }
    }
    tu->decl_count = count;
    if (decls != decl_stack) free(decls);
    if (flags != flag_stack) free(flags);
    if (toks != tok_stack) free(toks);
    return true;
}

static bool sc_supported_packed_field(const ScTargetInfo *target, ScType *type) {
    /* Array indexing and slicing can form pointers to their elements. Each
     * such element must be usable at the record's one-byte alignment. */
    bool top_is_array = type->kind == SC_TY_ARRAY;
    uint32_t top_align = top_is_array ? (uint32_t)sc_layout_of(target, type).align : 0U;
    bool any_volatile = false;
    for (;;) {
        if (type->is_volatile) any_volatile = true;
        if (type->kind != SC_TY_ARRAY) break;
        type = type->array.elem;
    }
    return tc_supported_packed_field((struct TcPackedFieldIn){
        .top_is_array = top_is_array,
        .top_align = top_align,
        .any_volatile = any_volatile,
        .leaf_kind = (enum TcTypeKind)type->kind,
        .leaf_prim = type->kind == SC_TY_PRIM ? (enum TcPrimKind)type->prim : TC_PRIM_VOID,
        .leaf_is_packed = type->kind == SC_TY_STRUCT && type->record->is_packed,
        .leaf_byte_align = type->kind == SC_TY_STRUCT ? type->record->byte_align : 0U,
    });
}

static void sc_check_global(ScTypeChecker *tc, ScDecl *d) {
    bool inferred = d->global.type->kind == SC_AST_TY_AUTO; /* sc_global_type then checks the initializer. */
    ScType *type = sc_global_type(tc, d);
    if (!sc_require_complete_record(tc, type, d->span)) return;
    bool is_builtin_mutex = (type->kind == SC_TY_STRUCT && type->record != nullptr &&
                             type->record->is_mutex);
    if (!d->global.is_const && !d->global.is_atomic && !d->global.is_thread_local &&
        d->global.guarded_by == SC_SYM_NONE && !is_builtin_mutex) {
        sc_diag_error(tc->ctx->diag, "SC0207", d->span,
                      "unsynchronized mutable global variable is forbidden in safe mode");
    }
    if (d->global.is_atomic && type->kind != SC_TY_ERROR && !sc_type_is_atomic_scalar(type)) {
        sc_diag_error(tc->ctx->diag, "SC0702", d->span,
                      "_Atomic globals are restricted to lock-free scalar integer and bool types");
    }
    if (d->global.is_thread_local && sc_type_holds_mutex(type)) {
        sc_diag_emit(tc->ctx->diag, SC_DIAG_ERROR, "SC0703", d->span, "a ScMutex cannot be thread_local", nullptr, 0,
                     "each thread would lock its own copy, so it would protect nothing",
                     "declare the mutex without thread_local");
    }
    d->global.resolved_type = type;
    sc_check_array_storage(tc, type, d->span);
    if (inferred) {
        /* Its type is the initializer's. */
    } else if (d->global.init != nullptr) {
        tc->initializing_static = true;
        ScType *ity = sc_check_initializer(tc, d->global.init, type);
        tc->initializing_static = false;
        sc_check_init_value(tc, type, ity, d->span);
    } else {
        sc_reject_zeroed(tc, type, d->span, "this global");
    }
    ScSymId emitted = sc_decl_emitted_name(d);
    ScSymEntry *entry = sc_push_sym(tc, emitted, type, d->global.is_const);
    entry->orig_name = d->name;
    entry->emitted_name = (emitted != d->name) ? emitted : SC_SYM_NONE;
    entry->tu_id = d->tu_id;
    entry->is_tu_private = d->global.is_static;
    entry->required_guard = d->global.guarded_by;
    entry->is_static_storage = true;
    entry->is_atomic = d->global.is_atomic;
    entry->is_thread_local = d->global.is_thread_local;
    uint64_t bits;
    if (sc_constexpr_value(tc, d->global.type, type, d->global.init, &bits)) {
        entry->int_constant = bits;
        entry->has_int_constant = true;
    }
    sc_record_static_value(tc, entry, d->global.type, d->global.init);
}

bool sc_typecheck(ScArena *arena,
                  ScInterner *intern,
                  ScDiagEngine *diag,
                  const ScTargetInfo *target,
                  ScTranslationUnit *tu,
                  ScSemaContext *out_ctx) {
    memset(out_ctx, 0, sizeof(*out_ctx));
    out_ctx->arena = arena;
    out_ctx->intern = intern;
    out_ctx->diag = diag;
    out_ctx->target = target;
    ScRepeatedDrop *repeated_drops = nullptr;
    if (!sc_merge_tags(out_ctx, tu, &repeated_drops)) return false;

    out_ctx->ty_void = sc_make_prim(arena, SC_PRIM_VOID, false);
    out_ctx->ty_bool = sc_make_prim(arena, SC_PRIM_BOOL, false);
    out_ctx->ty_char = sc_make_prim(arena, SC_PRIM_CHAR, false);
    out_ctx->ty_i32 = sc_make_prim(arena, SC_PRIM_I32, false);
    out_ctx->ty_u32 = sc_make_prim(arena, SC_PRIM_U32, false);
    out_ctx->ty_i64 = sc_make_prim(arena, SC_PRIM_I64, false);
    out_ctx->ty_u64 = sc_make_prim(arena, SC_PRIM_U64, false);
    out_ctx->ty_usize = sc_make_prim(arena, SC_PRIM_USIZE, false);
    out_ctx->ty_f32 = sc_make_prim(arena, SC_PRIM_F32, false);
    out_ctx->ty_f64 = sc_make_prim(arena, SC_PRIM_F64, false);
    out_ctx->ty_nullptr = sc_arena_alloc(arena, ScType);
    out_ctx->ty_nullptr->kind = SC_TY_NULLPTR;
    out_ctx->ty_error = sc_arena_alloc(arena, ScType);
    out_ctx->ty_error->kind = SC_TY_ERROR;

    ScTypeChecker tc = { .ctx = out_ctx, .tu = tu };
    sc_register_builtins(&tc);

    /* Pass 1: Register all enum and struct/union names */
    for (size_t i = 0; i < tu->decl_count; ++i) {
        ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_ENUM) {
            ScEnumInfo *ei = sc_arena_alloc(arena, ScEnumInfo);
            ei->name = d->name;
            ei->underlying = (d->enum_d.underlying_type != nullptr &&
                              d->enum_d.underlying_type->kind == SC_AST_TY_PRIM)
                                 ? d->enum_d.underlying_type->prim
                                 : SC_PRIM_I32;
            ei->variants = d->enum_d.variants;
            ei->variant_count = d->enum_d.variant_count;
            if (out_ctx->enum_count >= out_ctx->enum_cap) {
                struct TcGrowPlan g = tc_plan_grow(out_ctx->enum_count, out_ctx->enum_cap, 8U, sizeof(ScEnumInfo *));
                if (!g.ok) abort();
                ScEnumInfo **ne = realloc(out_ctx->enums, g.bytes);
                if (ne == nullptr) abort();
                out_ctx->enums = ne;
                out_ctx->enum_cap = g.new_cap;
            }
            out_ctx->enums[out_ctx->enum_count++] = ei;

            ScType *ety = sc_arena_alloc(arena, ScType);
            ety->kind = SC_TY_ENUM;
            ety->is_const = true;
            ety->enum_info = ei;
            for (size_t v = 0; v < ei->variant_count; ++v) {
                bool dup = false;
                for (size_t pv = 0; pv < v && !dup; ++pv) {
                    if (ei->variants[pv].name == ei->variants[v].name) dup = true;
                }
                for (size_t pe = 0; pe + 1 < out_ctx->enum_count && !dup; ++pe) {
                    const ScEnumInfo *prev_e = out_ctx->enums[pe];
                    for (size_t pv = 0; pv < prev_e->variant_count; ++pv) {
                        if (prev_e->variants[pv].name == ei->variants[v].name) {
                            dup = true;
                            break;
                        }
                    }
                }
                if (dup) {
                    sc_diag_error(diag, "SC0227", ei->variants[v].span,
                                  "colliding enum variant name");
                    continue;
                }
                ScSymEntry *entry = sc_push_sym(&tc, ei->variants[v].name, ety, true);
                entry->int_constant = (uint64_t)ei->variants[v].value;
                entry->has_int_constant = true;
            }
        } else if (d->kind == SC_DECL_STRUCT) {
            if (d->record.is_union && !d->record.is_forward) {
                sc_diag_error(diag, "SC0201", d->span,
                              "untagged C union declaration is forbidden in safe mode");
            }
            ScStructInfo *si = sc_arena_alloc(arena, ScStructInfo);
            si->name = d->name;
            si->decl_span = d->span;
            si->decl_tu_id = d->tu_id;
            si->is_union = d->record.is_union;
            si->completion_order = d->record.is_forward ? SIZE_MAX : d->record.has_forward ? i : 0;
            si->is_packed = d->record.is_packed;
            si->is_cell = d->record.is_cell;
            si->is_interior_mutable = d->record.is_cell || d->record.is_forward;
            si->tagged_by = d->record.tagged_by;
            si->is_tagged_union = (d->record.tagged_by != SC_SYM_NONE);
            si->drop_fn = d->record.drop_fn;
            si->drop_ptr_fn = d->record.drop_ptr_fn;
            if (out_ctx->struct_count >= out_ctx->struct_cap) {
                struct TcGrowPlan g = tc_plan_grow(out_ctx->struct_count, out_ctx->struct_cap, 16U, sizeof(ScStructInfo *));
                if (!g.ok) abort();
                ScStructInfo **ns = realloc(out_ctx->structs, g.bytes);
                if (ns == nullptr) abort();
                out_ctx->structs = ns;
                out_ctx->struct_cap = g.new_cap;
            }
            out_ctx->structs[out_ctx->struct_count++] = si;
        }
    }

    /* Pass 2: Resolve typedefs and struct fields in source order. */
    tc.earlier_decls = tu->decls;
    tc.earlier_constants = sc_arena_alloc_array(arena, ScEarlyConstant, tu->decl_count);
    for (size_t i = 0; i < tu->decl_count && !diag->recursion_limit_exceeded; ++i) {
        tc.earlier_decl_count = i;
        tc.decl_order = i;
        ScDecl *d = tu->decls[i];
        tc.current_tu_id = d->tu_id;
        if (d->kind == SC_DECL_TYPEDEF) {
            ScType *t = sc_resolve_type(&tc, d->typedef_d.type);
            bool existing_td = false;
            for (size_t k = 0; k < tc.td_count; ++k) {
                if (tc.typedefs[k].name == d->name) {
                    if (!sc_typedef_types_same(tc.typedefs[k].type, t)) {
                        sc_diag_error(diag, "SC0227", d->span, "conflicting typedef redefinition");
                    }
                    existing_td = true;
                    break;
                }
            }
            if (!existing_td) {
                if (tc.td_count >= tc.td_cap) {
                    struct TcGrowPlan g = tc_plan_grow(tc.td_count, tc.td_cap, 16U, sizeof(ScTypedefEntry));
                    if (!g.ok) abort();
                    ScTypedefEntry *nt = realloc(tc.typedefs, g.bytes);
                    if (nt == nullptr) abort();
                    tc.typedefs = nt;
                    tc.td_cap = g.new_cap;
                }
                tc.typedefs[tc.td_count++] = (ScTypedefEntry){ .name = d->name, .type = t };
            }
        } else if (d->kind == SC_DECL_STRUCT && !d->record.is_forward) {
            ScStructInfo *si = sc_lookup_struct(out_ctx, d->name);
            uint32_t value_depth = 1;
            si->field_count = d->record.field_count;
            if (si->is_packed && (si->field_count == 0 || d->record.is_cell || si->is_tagged_union ||
                                  si->drop_fn != SC_SYM_NONE || si->drop_ptr_fn != SC_SYM_NONE)) {
                sc_diag_error(diag, "SC0245", d->span,
                              "a packed record must be nonempty and cannot use Cell, tagged unions or custom destruction");
            }
            if (si->field_count > 0) {
                si->fields = sc_arena_alloc_array(arena, ScStructField, si->field_count);
                for (size_t f = 0; f < si->field_count; ++f) {
                    ScType *ft = sc_resolve_type(&tc, d->record.fields[f].type);
                    if (diag->recursion_limit_exceeded) goto cleanup;
                    uint32_t field_depth = sc_value_type_nesting(ft);
                    if (field_depth == 0) {
                        sc_diag_error(diag, "SC0233", d->record.fields[f].span,
                                      "record field has incomplete type");
                        ft = out_ctx->ty_error;
                    } else if (field_depth >= diag->recursion_limit) {
                        sc_diag_recursion_limit(diag, d->record.fields[f].span);
                        goto cleanup;
                    } else if (field_depth >= value_depth) {
                        value_depth = field_depth + 1;
                    }
                    if (si->is_packed && d->record.fields[f].bit_width == nullptr &&
                        !sc_supported_packed_field(out_ctx->target, ft)) {
                        sc_diag_error(diag, "SC0245", d->record.fields[f].span,
                                      "packed fields require a non-volatile integer, a packed record or an array of byte-aligned such elements");
                    }
                    int64_t wval = 0;
                    if (d->record.fields[f].is_union_variant) {
                        if (!si->is_tagged_union) {
                            sc_diag_error(diag, "SC0201", d->record.fields[f].span,
                                          "union inside struct requires [[sc::tagged_by(tag_field)]]");
                        } else if (d->record.fields[f].when_variant == SC_SYM_NONE ||
                                   !sc_lookup_enum_val(out_ctx, d->record.fields[f].when_variant, &wval)) {
                            sc_diag_error(diag, "SC0504", d->record.fields[f].span,
                                          "tagged-union variant requires valid [[sc::when(ENUM_VAL)]]");
                        }
                    }
                    si->fields[f] = (ScStructField){
                        .name = d->record.fields[f].name,
                        .type = ft,
                        .index = (uint32_t)f,
                        .is_union_variant = d->record.fields[f].is_union_variant,
                        .when_variant = d->record.fields[f].when_variant,
                        .when_val = wval,
                        .is_count_locked = (d->record.fields[f].counted_by != SC_SYM_NONE ||
                                            d->record.fields[f].sized_by != SC_SYM_NONE),
                    };
                    if (d->record.fields[f].bit_width != nullptr) {
                        sc_check_bitfield_decl(&tc, si, &si->fields[f], &d->record.fields[f]);
                        if (diag->recursion_limit_exceeded) goto cleanup;
                    }
                    if (si->is_tagged_union && d->record.fields[f].name == si->tagged_by) {
                        si->tag_field_idx = (uint32_t)f;
                    }
                    if (sc_type_is_owned(ft)) {
                        si->has_owned_fields = true;
                    }
                    si->has_owning_array |= sc_type_contains_owning_array(ft);
                    sc_check_const_array_owner(&tc, ft, false, d->record.fields[f].span);
                    /* ADR 0001 decision 4: the destructor gets a borrow and can
                     * release a field only by _Take, which needs a _Nullable
                     * place (an owned slice it frees through `.ptr`). */
                    if ((d->record.drop_fn != SC_SYM_NONE || d->record.drop_ptr_fn != SC_SYM_NONE) &&
                        (sc_type_is_owned(ft) || sc_type_contains_owning_array(ft)) &&
                        !(ft->kind == SC_TY_PTR && ft->ptr.is_nullable) &&
                        ft->kind != SC_TY_SLICE) {
                        sc_diag_error(diag, "SC0238", d->record.fields[f].span,
                                      "an owned field of a struct with a custom destructor must be a _Nullable "
                                      "owned pointer or an owned slice, so the destructor can release it");
                    }
                    si->has_reference_fields |= sc_type_contains_reference(ft);
                    si->holds_mutex |= sc_type_holds_mutex(ft);
                    const ScType *leaf = ft;
                    while (leaf->kind == SC_TY_ARRAY && leaf->array.elem != nullptr) leaf = leaf->array.elem;
                    si->has_const_member |= sc_type_quals(ft).is_const ||
                                            (leaf->kind == SC_TY_STRUCT && leaf->record->has_const_member);
                    if (sc_type_is_interior_mutable(ft)) {
                        si->is_interior_mutable = true;
                    }
                }
                /* Symmetric lock on counted_by / sized_by partner length fields (Q10) */
                for (size_t f = 0; f < si->field_count; ++f) {
                    ScSymId partner = d->record.fields[f].counted_by != SC_SYM_NONE
                                          ? d->record.fields[f].counted_by
                                          : d->record.fields[f].sized_by;
                    if (partner != SC_SYM_NONE) {
                        for (size_t k = 0; k < si->field_count; ++k) {
                            if (si->fields[k].name == partner) {
                                si->fields[k].is_count_locked = true;
                            }
                        }
                    }
                }
            }
            si->value_nesting_depth = value_depth;
            sc_layout_compute_struct(out_ctx->target, si);
            if (si->byte_size > sc_max_object_bytes) {
                sc_diag_error(diag, "SC0206", d->span, "record size exceeds the supported object layout");
            }
        }
    }
    tc.earlier_decl_count = 0;

    if (diag->recursion_limit_exceeded) goto cleanup;
    /* Reference fields can point to records completed later. Propagate the
     * interior-mutability flag through these edges before checking functions. */
    bool changed;
    do {
        changed = false;
        for (size_t i = out_ctx->struct_count; i > 0; --i) {
            ScStructInfo *record = out_ctx->structs[i - 1];
            if (record->is_interior_mutable) continue;
            for (size_t f = 0; f < record->field_count; ++f) {
                if (sc_type_is_interior_mutable(record->fields[f].type)) {
                    record->is_interior_mutable = true;
                    changed = true;
                    break;
                }
            }
        }
    } while (changed);
    sc_glue_settle_destructors(out_ctx);

    /* Q7 (MSC-017): Enforce Copy-only payload invariant on [[sc::cell]] structs. */
    for (size_t i = 0; i < out_ctx->struct_count; ++i) {
        const ScStructInfo *si = out_ctx->structs[i];
        if (!si->is_cell) continue;
        if (si->drop_fn != SC_SYM_NONE || si->drop_ptr_fn != SC_SYM_NONE) {
            sc_diag_error(diag, "SC0704", si->decl_span,
                          "[[sc::cell]] struct must be Copy-only and cannot declare [[sc::drop]] or [[sc::drop_ptr]]");
        }
        if (si->is_tagged_union || si->is_union) {
            sc_diag_error(diag, "SC0704", si->decl_span,
                          "[[sc::cell]] cannot be applied to a tagged union");
        }
        for (size_t f = 0; f < si->field_count; ++f) {
            const ScType *ft = si->fields[f].type;
            /* Unwrap fixed arrays to inspect element type. */
            while (ft != nullptr && ft->kind == SC_TY_ARRAY) ft = ft->array.elem;
            if (ft == nullptr || ft->kind == SC_TY_ERROR) continue;
            bool bad = false;
            const char *reason = nullptr;
            if (sc_type_is_owned(ft) || sc_type_contains_owning_array(ft)) {
                bad = true;
                reason = "[[sc::cell]] field must be Copy-only and cannot hold _Owned or droppable types";
            } else if (ft->kind == SC_TY_PTR || ft->kind == SC_TY_SLICE || sc_type_contains_reference(ft)) {
                bad = true;
                reason = "[[sc::cell]] field must be Copy-only and cannot contain references or pointers";
            } else if (ft->kind == SC_TY_STRUCT && ft->record != nullptr) {
                /* Transitive check for nested tagged unions, custom drops, or runtime builtins. */
                const ScStructInfo *stack[64];
                size_t sp = 0;
                stack[sp++] = ft->record;
                while (sp > 0 && !bad) {
                    const ScStructInfo *r = stack[--sp];
                    if (r->is_tagged_union || r->is_union) {
                        bad = true;
                        reason = "[[sc::cell]] field cannot contain a tagged union";
                    } else if (r->drop_fn != SC_SYM_NONE || r->drop_ptr_fn != SC_SYM_NONE ||
                               r->has_owned_fields || r->has_owning_array) {
                        bad = true;
                        reason = "[[sc::cell]] field cannot contain owned or custom-drop types";
                    } else if (r->has_reference_fields) {
                        bad = true;
                        reason = "[[sc::cell]] field cannot contain references";
                    } else if (r->is_runtime_builtin) {
                        bad = true;
                        reason = "[[sc::cell]] field cannot contain synchronization primitives";
                    } else {
                        for (size_t k = 0; k < r->field_count && sp < 64; ++k) {
                            const ScType *sf = r->fields[k].type;
                            while (sf != nullptr && sf->kind == SC_TY_ARRAY) sf = sf->array.elem;
                            if (sf != nullptr && sf->kind == SC_TY_STRUCT && sf->record != nullptr) {
                                stack[sp++] = sf->record;
                            }
                        }
                    }
                }
            } else if (ft->kind != SC_TY_PRIM && ft->kind != SC_TY_ENUM && ft->kind != SC_TY_BITINT) {
                bad = true;
                reason = "[[sc::cell]] field must have a Copy-only value type";
            } else if (ft->kind == SC_TY_PRIM && ft->prim == SC_PRIM_VOID) {
                bad = true;
                reason = "[[sc::cell]] field cannot have type void";
            }
            if (bad) {
                sc_diag_error(diag, "SC0704", si->decl_span, reason);
            }
        }
    }

    /* Pass 3: Register function signatures & globals */
    bool mangle_private = tu->module_ids != nullptr || tu->tu_count > 1;
    for (size_t i = 0; i < tu->decl_count && !diag->recursion_limit_exceeded; ++i) {
        ScDecl *d = tu->decls[i];
        tc.decl_order = i;
        tc.current_tu_id = d->tu_id;
        if (d->kind == SC_DECL_FUNC) {
            bool mangle_static = mangle_private && d->func.is_static &&
                                 strcmp(sc_intern_str(intern, d->name), "main") != 0;
            d->emitted_name = mangle_static ? sc_mangle_tu_sym(out_ctx, tu, d) : d->name;
            if (d->func.is_variadic) {
                sc_diag_error(diag, "SC0205", d->span,
                              "C variadic function definition is forbidden in safe mode");
            }
            ScType *ft = sc_arena_alloc(arena, ScType);
            ft->kind = SC_TY_FUNC;
            ft->func.ret = sc_resolve_type(&tc, d->func.ret_type);
            if (d->func.body != nullptr) sc_require_complete_record(&tc, ft->func.ret, d->span);
            if (ft->func.ret != nullptr && ft->func.ret->kind == SC_TY_ARRAY) {
                sc_diag_error(diag, "SC0214", d->span, "a function cannot return an array by value");
            }
            d->func.resolved_signature = ft;
            d->func.resolved_ret_type = ft->func.ret;
            ft->func.param_count = d->func.param_count;
            ft->func.is_unsafe = d->func.is_unsafe;
            ft->func.is_variadic = d->func.is_variadic;
            ft->func.requires_lock_count = d->func.requires_lock_count;
            for (uint8_t li = 0; li < d->func.requires_lock_count; ++li) {
                ft->func.requires_locks[li] = d->func.requires_locks[li];
            }
            const ScDecl *prior = nullptr; /* The first declaration of the same function. */
            size_t agreed = 0;
            for (; agreed < i; ++agreed) {
                const ScDecl *prev = tu->decls[agreed];
                if (prev->name != d->name) continue;
                if (prev->kind == SC_DECL_FUNC) {
                    if ((prev->func.is_static || d->func.is_static) && prev->tu_id != d->tu_id) continue;
                    if (prev->tu_id == d->tu_id && prev->func.is_static != d->func.is_static) {
                        sc_diag_error(diag, "SC0227", d->span,
                                      "conflicting static and non-static function declarations in the same translation unit");
                        break;
                    }
                    if (!sc_func_locks_equal(prev->func.requires_locks, prev->func.requires_lock_count,
                                             d->func.requires_locks, d->func.requires_lock_count)) {
                        sc_diag_error(diag, "SC0703", d->span,
                                      "function declaration disagrees with prior declaration on [[sc::requires_lock]]");
                        break;
                    }
                    if (prev->tu_id == d->tu_id && prev->func.is_filc_extern != d->func.is_filc_extern) {
                        sc_diag_error(diag, "SC0227", d->span,
                                      "conflicting [[sc::filc_extern]] and non-[[sc::filc_extern]] declarations in the same translation unit");
                        break;
                    }
                    if (prev->func.body != nullptr && d->func.body != nullptr) {
                        sc_diag_error(diag, "SC0227", d->span,
                                      d->func.is_static
                                          ? "duplicate static function definition in the same translation unit"
                                          : "duplicate non-static function definition");
                        break;
                    }
                    if (prior == nullptr) prior = prev;
                } else if (prev->kind == SC_DECL_GLOBAL) {
                    if ((!prev->global.is_static && !d->func.is_static) || prev->tu_id == d->tu_id) {
                        sc_diag_error(diag, "SC0227", d->span, "redefinition of symbol as a different kind");
                        break;
                    }
                }
            }
            ft->func.has_body = d->func.body != nullptr;
            if (!ft->func.has_body) {
                /* Contract text documents the boundary but cannot validate a foreign body. */
                for (size_t k = 0; k < tu->decl_count; ++k) {
                    const ScDecl *o = tu->decls[k];
                    if (o->kind != SC_DECL_FUNC || o->name != d->name || o->func.body == nullptr) continue;
                    if (d->func.is_static || o->func.is_static) {
                        if (!d->func.is_static || !o->func.is_static || o->tu_id != d->tu_id) continue;
                    }
                    ft->func.has_body = true;
                    ft->func.is_unsafe |= o->func.is_unsafe;
                }
                if (d->func.is_filc_extern) {
                    const char *fname = sc_intern_str(intern, d->name);
                    if (ft->func.has_body) {
                        sc_diag_error(diag, "SC0227", d->span,
                                      "[[sc::filc_extern]] declaration conflicts with a Safe C23 function definition");
                        ft->func.is_foreign = true;
                    } else if (strcmp(fname, "main") == 0) {
                        sc_diag_error(diag, "SC0226", d->span,
                                      "main cannot be declared [[sc::filc_extern]]");
                        ft->func.is_foreign = true;
                    } else if (sc_tu_allows_filc_extern(tu, d->tu_id, fname)) {
                        ft->func.is_filc_extern = true;
                        ft->func.is_foreign = false;
                    } else {
                        sc_diag_error(diag, "SC0226", d->span,
                                      "[[sc::filc_extern]] requires a filc-c package listing this symbol in [filc_c].exported_symbols");
                        ft->func.is_foreign = true;
                    }
                } else {
                    ft->func.is_foreign = !ft->func.has_body;
                }
            }
            if (d->func.param_count > 0) {
                ft->func.params = sc_arena_alloc_array(arena, ScType *, d->func.param_count);
                for (size_t p = 0; p < d->func.param_count; ++p) {
                    ScAstType *param = d->func.params[p].type;
                    if (p == 1 && param != nullptr && param->kind == SC_AST_TY_ARRAY && param->array.len_expr == nullptr &&
                        sc_is_crt_main(&tc, d) && ft->func.params[0]->kind == SC_TY_PRIM &&
                        ft->func.params[0]->prim == SC_PRIM_I32) {
                        /* `char *argv[]` is adjusted to `char **argv` at the CRT ABI boundary. */
                        ScType *elem = sc_resolve_type(&tc, param->array.elem);
                        if (sc_is_char_pointer(elem)) {
                            ft->func.params[p] = sc_make_ptr(arena, elem, false, false);
                        } else {
                            sc_diag_error(diag, "SC0214", param->span, "main's array-form argv requires char pointer elements");
                            ft->func.params[p] = out_ctx->ty_error;
                        }
                    } else {
                        ft->func.params[p] = sc_resolve_type(&tc, param);
                    }
                    d->func.params[p].resolved_type = ft->func.params[p];
                    if (d->func.body != nullptr) {
                        sc_require_complete_record(&tc, ft->func.params[p], d->func.params[p].span);
                    }
                }
            }
            /* Calls are checked against whichever declaration is in scope, and
             * the body against its own, so all of them have to agree. */
            if (agreed == i && prior != nullptr && !sc_types_equal(prior->func.resolved_signature, ft)) {
                sc_diag_error(diag, "SC0227", d->span,
                              "function declaration does not match the earlier one's return type or parameters");
            }
            ScSymEntry *entry = sc_push_sym(&tc, d->emitted_name, ft, true);
            entry->orig_name = d->name;
            entry->emitted_name = mangle_static ? d->emitted_name : SC_SYM_NONE;
            entry->tu_id = d->tu_id;
            entry->is_tu_private = d->func.is_static || d->func.is_filc_extern;
        } else if (d->kind == SC_DECL_STATIC_ASSERT) {
            (void)sc_check_expr(&tc, d->static_assert_d.cond);
            int64_t val = 0;
            if (!sc_eval_const_int(&tc, d->static_assert_d.cond, &val) || val == 0) {
                const char *msg = d->static_assert_d.msg != SC_SYM_NONE
                                      ? sc_intern_str(intern, d->static_assert_d.msg)
                                      : "static_assert condition failed";
                sc_diag_error(diag, "SC0220", d->span, msg);
            }
        } else if (d->kind == SC_DECL_GLOBAL) {
            bool mangle_static = mangle_private && d->global.is_static;
            d->emitted_name = mangle_static ? sc_mangle_tu_sym(out_ctx, tu, d) : d->name;
            for (size_t k = 0; k < i; ++k) {
                const ScDecl *prev = tu->decls[k];
                if (prev->name != d->name) continue;
                if (prev->kind == SC_DECL_GLOBAL) {
                    if (!prev->global.is_static && !d->global.is_static) {
                        sc_diag_error(diag, "SC0227", d->span, "duplicate non-static global definition");
                        break;
                    }
                    if (prev->tu_id == d->tu_id) {
                        sc_diag_error(diag, "SC0227", d->span,
                                      "duplicate static global definition in the same translation unit");
                        break;
                    }
                } else if (prev->kind == SC_DECL_FUNC) {
                    if ((!prev->func.is_static && !d->global.is_static) || prev->tu_id == d->tu_id) {
                        sc_diag_error(diag, "SC0227", d->span, "redefinition of symbol as a different kind");
                        break;
                    }
                }
            }
            sc_check_global(&tc, d);
        }
    }

    /* Rewrite lock and custom-destructor references targeting TU-private static
     * symbols to their mangled emitted names so downstream checks and drop glue
     * match unambiguously across TUs. */
    if (mangle_private) {
        for (size_t i = 0; i < tu->decl_count; ++i) {
            ScDecl *d = tu->decls[i];
            tc.current_tu_id = d->tu_id;
            if (d->kind == SC_DECL_GLOBAL && d->global.guarded_by != SC_SYM_NONE) {
                const ScSymEntry *mtx = sc_lookup_sym_scoped(&tc, d->global.guarded_by);
                if (mtx != nullptr && mtx->emitted_name != SC_SYM_NONE) {
                    d->global.guarded_by = mtx->emitted_name;
                    ScSymId gname = sc_decl_emitted_name(d);
                    for (size_t s = 0; s < tc.sym_count; ++s) {
                        if (tc.syms[s].scope_depth == 0 && tc.syms[s].name == gname) {
                            tc.syms[s].required_guard = mtx->emitted_name;
                        }
                    }
                }
            } else if (d->kind == SC_DECL_FUNC && d->func.requires_lock_count > 0) {
                for (uint8_t li = 0; li < d->func.requires_lock_count; ++li) {
                    const ScSymEntry *mtx = sc_lookup_sym_scoped(&tc, d->func.requires_locks[li]);
                    if (mtx != nullptr && mtx->emitted_name != SC_SYM_NONE) {
                        d->func.requires_locks[li] = mtx->emitted_name;
                        if (d->func.resolved_signature != nullptr) {
                            d->func.resolved_signature->func.requires_locks[li] = mtx->emitted_name;
                        }
                    }
                }
                /* The spelling check in pass 3 precedes static name resolution.
                 * All earlier declarations now carry their resolved locks. */
                if (d->func.is_static) continue;
                for (size_t j = 0; j < i; ++j) {
                    const ScDecl *prior = tu->decls[j];
                    if (prior->kind != SC_DECL_FUNC || prior->func.is_static || prior->name != d->name) continue;
                    if (!sc_func_locks_equal(prior->func.requires_locks, prior->func.requires_lock_count,
                                             d->func.requires_locks, d->func.requires_lock_count)) {
                        sc_diag_error(diag, "SC0703", d->span,
                                      "[[sc::requires_lock]] resolves to different mutexes across declarations");
                    }
                    break;
                }
            }
        }
        for (size_t i = 0; i < out_ctx->struct_count; ++i) {
            ScStructInfo *si = out_ctx->structs[i];
            tc.current_tu_id = si->decl_tu_id;
            si->drop_fn = sc_resolved_drop(&tc, si->drop_fn);
            si->drop_ptr_fn = sc_resolved_drop(&tc, si->drop_ptr_fn);
        }
        for (const ScRepeatedDrop *entry = repeated_drops; entry != nullptr; entry = entry->next) {
            const ScDecl *d = entry->decl;
            const ScStructInfo *si = sc_lookup_struct(out_ctx, d->name);
            tc.current_tu_id = d->tu_id;
            if (si->drop_fn != sc_resolved_drop(&tc, d->record.drop_fn) ||
                si->drop_ptr_fn != sc_resolved_drop(&tc, d->record.drop_ptr_fn)) {
                sc_diag_error(diag, "SC0227", d->span,
                              "repeated record definition resolves to a different destructor");
            }
        }
    }

    /* Pass 4: Type-check all function bodies */
    tc.global_sym_count = tc.sym_count;
    for (size_t i = 0; i < tu->decl_count && !diag->recursion_limit_exceeded; ++i) {
        ScDecl *d = tu->decls[i];
        tc.decl_order = i;
        tc.current_tu_id = d->tu_id;
        if (d->kind == SC_DECL_FUNC && d->func.body != nullptr) {
            tc.function = d;
            d->func.vrp_bindings = nullptr;
            d->func.vrp_binding_count = 0;
            tc.current_ret_type = d->func.resolved_ret_type;
            tc.labels = nullptr;
            tc.gotos = nullptr;
            tc.crt_argc = nullptr;
            tc.crt_argv_escape = nullptr;
            tc.crt_argv_checked = false;
            tc.scope_depth++;
            tc.param_depth = tc.scope_depth;
            tc.break_depth = tc.continue_depth = UINT32_MAX;
            size_t first_param = tc.sym_count;
            for (size_t p = 0; p < d->func.param_count; ++p) {
                if (d->func.params[p].name != SC_SYM_NONE) {
                    sc_push_sym(&tc, d->func.params[p].name,
                                d->func.params[p].resolved_type,
                                d->func.params[p].resolved_type->is_const);
                    tc.syms[tc.sym_count - 1].is_array_param = d->func.params[p].resolved_type->kind == SC_TY_ARRAY;
                    (void)sc_record_vrp_binding(&tc, d->func.params[p].resolved_type);
                    if (!tc.syms[tc.sym_count - 1].is_array_param) {
                        sc_exit_push_drop(&tc, d->func.params[p].name, d->func.params[p].resolved_type,
                                          &d->func.params[p], d->func.params[p].span);
                    }
                }
            }
            if (sc_is_crt_main(&tc, d) && tc.sym_count == first_param + 2) {
                const ScSymEntry *count = &tc.syms[first_param], *vector = &tc.syms[first_param + 1];
                const ScType *type = vector->type;
                if (count->type->kind == SC_TY_PRIM && count->type->prim == SC_PRIM_I32 &&
                    type->kind == SC_TY_PTR && !type->ptr.is_owned && sc_is_char_pointer(type->ptr.inner)) {
                    tc.crt_argc = sc_arena_alloc(arena, ScExpr);
                    *tc.crt_argc = (ScExpr){ .kind = SC_EXPR_IDENT, .span = d->span, .ident = count->name,
                                           .ty = count->type, .vrp_binding = count->vrp_binding };
                    tc.crt_argc_decl = count->decl_id;
                    tc.crt_argv_decl = vector->decl_id;
                }
            }
            sc_check_stmt(&tc, d->func.body);
            if (tc.crt_argv_checked) {
                tc.crt_main_uses_argv = true;
                if (tc.crt_argv_escape != nullptr) {
                    sc_diag_error(diag, "SC0202", tc.crt_argv_escape->span,
                                  "argv may only be subscripted in a main function that uses checked argv access");
                }
                if (tc.decl_mutated[tc.crt_argc_decl]) {
                    sc_diag_error(diag, "SC0202", d->span, "checked argv access requires argc to remain unmodified");
                }
            }
            sc_flush_string_proofs(&tc);
            /* Q9: A jump cannot enter a deeper block or a different arena. */
            for (ScJumpSite *jump = tc.gotos; jump != nullptr; jump = jump->next) {
                ScJumpSite *label = tc.labels;
                while (label != nullptr && label->stmt->label_s.label != jump->stmt->goto_s.label) {
                    label = label->next;
                }
                if (label == nullptr) {
                    sc_diag_error(diag, "SC0222", jump->stmt->span, "goto references undeclared label");
                    continue;
                }
                const ScStmt *arena = jump->arena;
                while (arena != nullptr && arena != label->arena) arena = arena->arena_s.parent_arena;
                const ScJumpScope *scope = jump->scope;
                while (scope != nullptr && scope->depth > label->scope_depth) scope = scope->parent;
                if (label->scope_depth > jump->scope_depth || scope != label->scope || arena != label->arena) {
                    sc_diag_error(diag, "SC0221", jump->stmt->span,
                                  "goto cannot jump into a nested block or arena scope (Q9)");
                }
                /* Exited scopes run cleanup. A declaration or defer in a surviving
                 * scope cannot be skipped or rerun, including its hidden drop flag. */
                const ScOwnedLifetime *lifetime = jump->owned_lifetime;
                while (lifetime != nullptr && lifetime->scope_depth > label->scope_depth) lifetime = lifetime->prev;
                if (lifetime != label->owned_lifetime) {
                    sc_diag_error(diag, "SC0221", jump->stmt->span, "goto cannot cross an owned variable's declaration in a surviving scope");
                }
                jump->stmt->goto_s.target_arena = label->arena;
                jump->stmt->goto_s.target_depth = label->scope_depth;
                jump->stmt->exit = sc_exits_plan(&jump->exits, tc.ctx->arena, label->scope_depth, true);
                sc_exit_check_plan(&tc, jump->stmt->exit, jump->stmt->span);
            }
            sc_pop_scope(&tc);
        }
    }
    if (tc.crt_main_uses_argv && tc.crt_main_reference != nullptr) {
        sc_diag_error(diag, "SC0202", tc.crt_main_reference->span, "main with checked argv access is a CRT entry point only");
    }

    if (!sc_diag_has_errors(diag)) sc_glue_build_functions(&tc);

cleanup:
    sc_exits_free(&tc.exits);
    free(tc.syms);
    free(tc.typedefs);
    free(tc.decl_mutated);
    return !sc_diag_has_errors(diag);
}

void sc_sema_destroy(ScSemaContext *ctx) {
    free(ctx->structs);
    free(ctx->enums);
    ctx->structs = nullptr;
    ctx->enums = nullptr;
    ctx->struct_count = ctx->struct_cap = 0;
    ctx->enum_count = ctx->enum_cap = 0;
}

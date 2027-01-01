/*
 * The C API of sema/checks.h over the Safe C23 safety-check and lowering-plan
 * engine in checks.sc. This host owns ScExpr/ScType/ScExtentCheck pointer
 * marshaling, stack/heap flattening buffers, and the verbatim
 * --expressions/expression_rules.h-verified sc_subslice_capture_first, while
 * delegating index/order/call/extent/byte-call/arithmetic planning to
 * checks.sc.
 *
 * build/safec23 links this file with selfhost/checks_sc.o. Stage 0 links
 * checks.c.
 */

#include "sema/checks.h"

#include "sema/ast_query.h"
#include "sema/type.h"
#include "checks_sc.h" /* Generated from checks.sc by the bootstrap. */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static_assert((int)CK_EXPR_INT == SC_EXPR_INT);
static_assert((int)CK_EXPR_FLOAT == SC_EXPR_FLOAT);
static_assert((int)CK_EXPR_BOOL == SC_EXPR_BOOL);
static_assert((int)CK_EXPR_CHAR == SC_EXPR_CHAR);
static_assert((int)CK_EXPR_STR == SC_EXPR_STR);
static_assert((int)CK_EXPR_NULLPTR == SC_EXPR_NULLPTR);
static_assert((int)CK_EXPR_IDENT == SC_EXPR_IDENT);
static_assert((int)CK_EXPR_UNARY == SC_EXPR_UNARY);
static_assert((int)CK_EXPR_BINARY == SC_EXPR_BINARY);
static_assert((int)CK_EXPR_TERNARY == SC_EXPR_TERNARY);
static_assert((int)CK_EXPR_CALL == SC_EXPR_CALL);
static_assert((int)CK_EXPR_MEMBER == SC_EXPR_MEMBER);
static_assert((int)CK_EXPR_INDEX == SC_EXPR_INDEX);
static_assert((int)CK_EXPR_SUBSLICE == SC_EXPR_SUBSLICE);
static_assert((int)CK_EXPR_TAKE == SC_EXPR_TAKE);
static_assert((int)CK_EXPR_BIT_CAST == SC_EXPR_BIT_CAST);
static_assert((int)CK_EXPR_CAST == SC_EXPR_CAST);
static_assert((int)CK_EXPR_TYPE_QUERY == SC_EXPR_TYPE_QUERY);
static_assert((int)CK_EXPR_SIZEOF_EXPR == SC_EXPR_SIZEOF_EXPR);
static_assert((int)CK_EXPR_INIT_LIST == SC_EXPR_INIT_LIST);
static_assert((int)CK_EXPR_ARENA_ALLOC == SC_EXPR_ARENA_ALLOC);
static_assert((int)CK_EXPR_DROP_FREE == SC_EXPR_DROP_FREE);
static_assert((int)CK_EXPR_GENERIC == SC_EXPR_GENERIC);

static_assert((int)CK_TY_ERROR == SC_TY_ERROR);
static_assert((int)CK_TY_PRIM == SC_TY_PRIM);
static_assert((int)CK_TY_STRUCT == SC_TY_STRUCT);
static_assert((int)CK_TY_ENUM == SC_TY_ENUM);
static_assert((int)CK_TY_PTR == SC_TY_PTR);
static_assert((int)CK_TY_ARRAY == SC_TY_ARRAY);
static_assert((int)CK_TY_SLICE == SC_TY_SLICE);
static_assert((int)CK_TY_BITINT == SC_TY_BITINT);
static_assert((int)CK_TY_NULLPTR == SC_TY_NULLPTR);
static_assert((int)CK_TY_FUNC == SC_TY_FUNC);

static_assert((int)CK_PRIM_VOID == SC_PRIM_VOID);
static_assert((int)CK_PRIM_BOOL == SC_PRIM_BOOL);
static_assert((int)CK_PRIM_CHAR == SC_PRIM_CHAR);
static_assert((int)CK_PRIM_I8 == SC_PRIM_I8);
static_assert((int)CK_PRIM_U8 == SC_PRIM_U8);
static_assert((int)CK_PRIM_I16 == SC_PRIM_I16);
static_assert((int)CK_PRIM_U16 == SC_PRIM_U16);
static_assert((int)CK_PRIM_I32 == SC_PRIM_I32);
static_assert((int)CK_PRIM_U32 == SC_PRIM_U32);
static_assert((int)CK_PRIM_LONG == SC_PRIM_LONG);
static_assert((int)CK_PRIM_ULONG == SC_PRIM_ULONG);
static_assert((int)CK_PRIM_LLONG == SC_PRIM_LLONG);
static_assert((int)CK_PRIM_ULLONG == SC_PRIM_ULLONG);
static_assert((int)CK_PRIM_I64 == SC_PRIM_I64);
static_assert((int)CK_PRIM_U64 == SC_PRIM_U64);
static_assert((int)CK_PRIM_ISIZE == SC_PRIM_ISIZE);
static_assert((int)CK_PRIM_USIZE == SC_PRIM_USIZE);
static_assert((int)CK_PRIM_F32 == SC_PRIM_F32);
static_assert((int)CK_PRIM_F64 == SC_PRIM_F64);

static_assert((int)CK_TOK_EOF == SC_TOK_EOF);
static_assert((int)CK_TOK_PLUS == SC_TOK_PLUS);
static_assert((int)CK_TOK_PLUSPLUS == SC_TOK_PLUSPLUS);
static_assert((int)CK_TOK_PLUS_EQ == SC_TOK_PLUS_EQ);
static_assert((int)CK_TOK_MINUS == SC_TOK_MINUS);
static_assert((int)CK_TOK_MINUSMINUS == SC_TOK_MINUSMINUS);
static_assert((int)CK_TOK_MINUS_EQ == SC_TOK_MINUS_EQ);
static_assert((int)CK_TOK_STAR == SC_TOK_STAR);
static_assert((int)CK_TOK_STAR_EQ == SC_TOK_STAR_EQ);
static_assert((int)CK_TOK_SLASH == SC_TOK_SLASH);
static_assert((int)CK_TOK_SLASH_EQ == SC_TOK_SLASH_EQ);
static_assert((int)CK_TOK_PERCENT == SC_TOK_PERCENT);
static_assert((int)CK_TOK_PERCENT_EQ == SC_TOK_PERCENT_EQ);
static_assert((int)CK_TOK_AMP == SC_TOK_AMP);
static_assert((int)CK_TOK_AMPAMP == SC_TOK_AMPAMP);
static_assert((int)CK_TOK_AMP_EQ == SC_TOK_AMP_EQ);
static_assert((int)CK_TOK_PIPE == SC_TOK_PIPE);
static_assert((int)CK_TOK_PIPEPIPE == SC_TOK_PIPEPIPE);
static_assert((int)CK_TOK_PIPE_EQ == SC_TOK_PIPE_EQ);
static_assert((int)CK_TOK_CARET == SC_TOK_CARET);
static_assert((int)CK_TOK_CARET_EQ == SC_TOK_CARET_EQ);
static_assert((int)CK_TOK_TILDE == SC_TOK_TILDE);
static_assert((int)CK_TOK_BANG == SC_TOK_BANG);
static_assert((int)CK_TOK_BANG_EQ == SC_TOK_BANG_EQ);
static_assert((int)CK_TOK_EQ == SC_TOK_EQ);
static_assert((int)CK_TOK_EQEQ == SC_TOK_EQEQ);
static_assert((int)CK_TOK_LT == SC_TOK_LT);
static_assert((int)CK_TOK_LT_EQ == SC_TOK_LT_EQ);
static_assert((int)CK_TOK_LSHIFT == SC_TOK_LSHIFT);
static_assert((int)CK_TOK_LSHIFT_EQ == SC_TOK_LSHIFT_EQ);
static_assert((int)CK_TOK_GT == SC_TOK_GT);
static_assert((int)CK_TOK_GT_EQ == SC_TOK_GT_EQ);
static_assert((int)CK_TOK_RSHIFT == SC_TOK_RSHIFT);
static_assert((int)CK_TOK_RSHIFT_EQ == SC_TOK_RSHIFT_EQ);

static_assert((int)CK_INDEX_RAW == SC_INDEX_RAW);
static_assert((int)CK_INDEX_CSTR == SC_INDEX_CSTR);
static_assert((int)CK_INDEX_ARGV == SC_INDEX_ARGV);
static_assert((int)CK_INDEX_ARRAY == SC_INDEX_ARRAY);
static_assert((int)CK_INDEX_SLICE == SC_INDEX_SLICE);

static_assert((int)CK_ARITH_NONE == SC_ARITH_NONE);
static_assert((int)CK_ARITH_DIVISOR == SC_ARITH_DIVISOR);
static_assert((int)CK_ARITH_SHIFT == SC_ARITH_SHIFT);

static_assert((int)CK_C_OTHER == SC_C_OTHER);
static_assert((int)CK_C_INT == SC_C_INT);
static_assert((int)CK_C_BOOL == SC_C_BOOL);
static_assert((int)CK_C_FLOAT == SC_C_FLOAT);

static_assert(SC_BUILTIN_MAX_PARAMS == 3);
static_assert(sizeof(((ScExtentCheck *)nullptr)->buffers) / sizeof(((ScExtentCheck *)nullptr)->buffers[0]) == 2);
static_assert(sizeof(((ScByteCallPlan *)nullptr)->steps) / sizeof(((ScByteCallPlan *)nullptr)->steps[0]) == 5);

static constexpr uint32_t CK_HOST_NONE = 4294967295U;
static constexpr size_t CK_STACK_CAP = 64U;

[[noreturn]] static void sc_checks_oom(void) {
    fputs("safec23: fatal: out of memory in checks engine\n", stderr);
    abort();
}

static size_t ck_grow_cap(size_t cap, size_t elem_size) {
    const size_t max_size = (size_t)0U - (size_t)1U;
    if (cap > max_size / 2U) sc_checks_oom();
    const size_t next = cap * 2U;
    if (next > max_size / elem_size) sc_checks_oom();
    return next;
}

static struct CkIndexCheckDesc ck_index_check_desc(const ScExpr *e) {
    struct CkIndexCheckDesc d = {};
    if (e == nullptr) return d;
    d.cstr_bytes = e->index.cstr_bytes;
    d.bounds_elided = e->index.bounds_elided;
    d.has_crt_argc = e->index.crt_argc != nullptr;
    if (e->index.base != nullptr && e->index.base->ty != nullptr) {
        d.has_base_type = true;
        d.base_type_kind = (enum CkTypeKind)e->index.base->ty->kind;
    }
    return d;
}

static struct CkPlaceStep *ck_collect_place(const ScExpr *e, struct CkPlaceStep stack_buf[static CK_STACK_CAP],
                                            struct CkPlaceStep **heap_out, size_t *len_out) {
    *heap_out = nullptr;
    struct CkPlaceStep *buf = stack_buf;
    size_t len = 0U;
    size_t cap = CK_STACK_CAP;

    const ScExpr *cur = e;
    while (cur != nullptr) {
        if (len == cap) {
            const size_t next_cap = ck_grow_cap(cap, sizeof(struct CkPlaceStep));
            struct CkPlaceStep *next = nullptr;
            if (*heap_out == nullptr) {
                next = malloc(next_cap * sizeof(struct CkPlaceStep));
                if (next == nullptr) sc_checks_oom();
                memcpy(next, stack_buf, len * sizeof(struct CkPlaceStep));
            } else {
                next = realloc(*heap_out, next_cap * sizeof(struct CkPlaceStep));
                if (next == nullptr) {
                    free(*heap_out);
                    sc_checks_oom();
                }
            }
            *heap_out = next;
            buf = next;
            cap = next_cap;
        }
        struct CkPlaceStep st = { .kind = (enum CkExprKind)cur->kind };
        if (cur->kind == SC_EXPR_IDENT) {
            st.is_array_param = cur->is_array_param;
            buf[len++] = st;
            break;
        }
        if (cur->kind == SC_EXPR_MEMBER) {
            st.is_arrow = cur->member.is_arrow;
            buf[len++] = st;
            if (cur->member.is_arrow) break;
            cur = cur->member.base;
            continue;
        }
        if (cur->kind == SC_EXPR_INDEX) {
            st.index_is_int = cur->index.index != nullptr && cur->index.index->kind == SC_EXPR_INT;
            st.index_desc = ck_index_check_desc(cur);
            buf[len++] = st;
            if (!st.index_is_int) break;
            cur = cur->index.base;
            continue;
        }
        buf[len++] = st;
        break;
    }

    *len_out = len;
    return buf;
}

bool sc_has_effects(const ScExpr *e) {
    if (e == nullptr) return false;

    struct CkEffectNode stack_nodes[CK_STACK_CAP];
    struct CkEffectNode *heap_nodes = nullptr;
    struct CkEffectNode *nodes = stack_nodes;
    size_t node_len = 0U;
    size_t node_cap = CK_STACK_CAP;

    const ScExpr *stack_work[CK_STACK_CAP];
    const ScExpr **heap_work = nullptr;
    const ScExpr **work = stack_work;
    size_t work_len = 0U;
    size_t work_cap = CK_STACK_CAP;

    work[work_len++] = e;
    while (work_len > 0U) {
        const ScExpr *cur = work[--work_len];
        if (cur == nullptr) continue;

        if (node_len == node_cap) {
            const size_t next_cap = ck_grow_cap(node_cap, sizeof(struct CkEffectNode));
            struct CkEffectNode *next = nullptr;
            if (heap_nodes == nullptr) {
                next = malloc(next_cap * sizeof(struct CkEffectNode));
                if (next == nullptr) {
                    free(heap_work);
                    sc_checks_oom();
                }
                memcpy(next, stack_nodes, node_len * sizeof(struct CkEffectNode));
            } else {
                next = realloc(heap_nodes, next_cap * sizeof(struct CkEffectNode));
                if (next == nullptr) {
                    free(heap_nodes);
                    free(heap_work);
                    sc_checks_oom();
                }
            }
            heap_nodes = next;
            nodes = next;
            node_cap = next_cap;
        }

        struct CkEffectNode node = { .kind = (enum CkExprKind)cur->kind, .op = CK_TOK_EOF };
        if (cur->kind == SC_EXPR_UNARY) node.op = (enum CkTokKind)cur->unary.op;
        else if (cur->kind == SC_EXPR_BINARY) node.op = (enum CkTokKind)cur->binary.op;
        nodes[node_len++] = node;

        const size_t ops = sc_operand_count(cur);
        for (size_t i = 0U; i < ops; ++i) {
            const ScExpr *child = sc_operand(cur, i);
            if (child == nullptr) continue;
            if (work_len == work_cap) {
                const size_t next_cap = ck_grow_cap(work_cap, sizeof(const ScExpr *));
                const ScExpr **next = nullptr;
                if (heap_work == nullptr) {
                    next = malloc(next_cap * sizeof(const ScExpr *));
                    if (next == nullptr) {
                        free(heap_nodes);
                        sc_checks_oom();
                    }
                    memcpy(next, stack_work, work_len * sizeof(const ScExpr *));
                } else {
                    next = realloc(heap_work, next_cap * sizeof(const ScExpr *));
                    if (next == nullptr) {
                        free(heap_nodes);
                        free(heap_work);
                        sc_checks_oom();
                    }
                }
                heap_work = next;
                work = next;
                work_cap = next_cap;
            }
            work[work_len++] = child;
        }
    }

    const sc_slice_c_struct_CkEffectNode slice = { .ptr = nodes, .len = node_len };
    const bool result = ck_has_effects(slice, node_len);
    free(heap_nodes);
    free(heap_work);
    return result;
}

ScIndexPlan sc_index_plan(const ScExpr *e, bool retain_bounds_checks) {
    const ScExpr *base = e->index.base;
    const ScExpr *index = e->index.index;
    const bool base_eff = sc_has_effects(base);
    const bool index_eff = base_eff ? false : sc_has_effects(index);
    const struct CkIndexDesc desc = {
        .check = ck_index_check_desc(e),
        .base_has_effects = base_eff,
        .index_has_effects = index_eff,
        .index_is_int = index != nullptr && index->kind == SC_EXPR_INT,
    };

    struct CkPlaceStep stack_place[CK_STACK_CAP];
    struct CkPlaceStep *heap_place = nullptr;
    const struct CkPlaceStep *place_ptr = stack_place;
    size_t place_len = 0U;
    if (!base_eff && index_eff) {
        place_ptr = ck_collect_place(base, stack_place, &heap_place, &place_len);
    }

    const sc_slice_c_struct_CkPlaceStep place_slice = { .ptr = place_ptr, .len = place_len };
    const struct CkIndexPlan p = ck_index_plan(desc, place_slice, place_len, retain_bounds_checks);
    free(heap_place);

    return (ScIndexPlan){
        .kind = (ScIndexKind)p.kind,
        .check_bounds = p.check_bounds,
        .argv_count = p.has_argv_count ? e->index.crt_argc : nullptr,
        .base_first = p.base_first,
    };
}

bool sc_assign_target_first(const ScExpr *e) {
    const ScExpr *lhs = e->binary.lhs;
    const bool has_overwrite = e->binary.overwrite != nullptr;
    return ck_assign_target_first(
        has_overwrite,
        has_overwrite ? sc_address_calls(lhs) : false,
        has_overwrite ? false : sc_has_effects(lhs));
}

bool sc_assign_value_first(const ScExpr *e) {
    const bool lhs_eff = sc_has_effects(e->binary.lhs);
    const bool rhs_eff = lhs_eff ? false : sc_has_effects(e->binary.rhs);

    struct CkPlaceStep stack_place[CK_STACK_CAP];
    struct CkPlaceStep *heap_place = nullptr;
    const struct CkPlaceStep *place_ptr = stack_place;
    size_t place_len = 0U;
    if (!lhs_eff && rhs_eff) {
        place_ptr = ck_collect_place(e->binary.lhs, stack_place, &heap_place, &place_len);
    }

    const sc_slice_c_struct_CkPlaceStep place_slice = { .ptr = place_ptr, .len = place_len };
    const bool result = ck_assign_value_first(lhs_eff, rhs_eff, place_slice, place_len);
    free(heap_place);
    return result;
}

static struct CkCallDesc ck_call_desc(const ScExpr *call, const ScType **callee_out) {
    struct CkCallDesc desc = {};
    const ScType *callee = call->call.callee->ty;
    *callee_out = callee;
    if (callee != nullptr) {
        desc.has_callee_type = true;
        desc.callee_type_kind = (enum CkTypeKind)callee->kind;
        if (callee->kind == SC_TY_PTR && callee->ptr.inner != nullptr) {
            desc.has_inner_type = true;
            desc.inner_type_kind = (enum CkTypeKind)callee->ptr.inner->kind;
        }
    }
    return desc;
}

ScCallPlan sc_call_plan(const ScExpr *call) {
    const ScType *callee = nullptr;
    const struct CkCallDesc desc = ck_call_desc(call, &callee);
    const struct CkCallPlan p = ck_call_plan(desc);
    const ScType *sig = nullptr;
    if (p.has_signature) sig = p.through_pointer ? callee->ptr.inner : callee;
    return (ScCallPlan){
        .signature = sig,
        .through_pointer = p.through_pointer,
    };
}

ScType *sc_call_param(const ScExpr *call, size_t i) {
    const ScType *callee = nullptr;
    const struct CkCallDesc desc = ck_call_desc(call, &callee);
    const struct CkCallPlan p = ck_call_plan(desc);
    const ScType *sig = p.has_signature ? (p.through_pointer ? callee->ptr.inner : callee) : nullptr;
    const size_t param_count = sig != nullptr ? sig->func.param_count : 0U;
    return ck_call_param(desc, param_count, i) ? sig->func.params[i] : nullptr;
}

bool sc_call_holds_arg(const ScExpr *call, size_t i) {
    const ScTypeKind kind = call->call.args[i]->ty->kind;
    const size_t arg_count = call->call.arg_count;

    uint8_t stack_eff[CK_STACK_CAP];
    uint8_t *heap_eff = nullptr;
    uint8_t *eff = stack_eff;
    size_t eff_len = 0U;

    if ((kind == SC_TY_STRUCT || kind == SC_TY_SLICE) && i + 1U < arg_count) {
        eff_len = arg_count;
        if (eff_len > CK_STACK_CAP) {
            heap_eff = malloc(eff_len);
            if (heap_eff == nullptr) sc_checks_oom();
            eff = heap_eff;
        }
        memset(eff, 0, i + 1U);
        for (size_t j = i + 1U; j < arg_count; ++j) {
            eff[j] = sc_has_effects(call->call.args[j]) ? 1U : 0U;
        }
    }

    const sc_slice_c_uint8_t slice = { .ptr = eff, .len = eff_len };
    const bool result = ck_call_holds_arg((enum CkTypeKind)kind, i, arg_count, slice);
    free(heap_eff);
    return result;
}

static struct CkExtentArgDesc ck_extent_arg_desc(const ScExpr *buffer) {
    struct CkExtentArgDesc d = {};
    if (buffer == nullptr) return d;
    d.expr_kind = (enum CkExprKind)buffer->kind;
    if (buffer->kind != SC_EXPR_UNARY) return d;
    d.unary_op = (enum CkTokKind)buffer->unary.op;
    if (buffer->unary.operand == nullptr) return d;
    const ScExpr *index = buffer->unary.operand;
    d.has_operand = true;
    d.operand_kind = (enum CkExprKind)index->kind;
    if (index->kind != SC_EXPR_INDEX || index->index.base == nullptr) return d;
    const ScType *type = index->index.base->ty;
    if (type == nullptr) return d;
    d.has_base_type = true;
    d.base_type_kind = (enum CkTypeKind)type->kind;
    if (type->kind != SC_TY_SLICE || type->slice.elem == nullptr) return d;
    const ScType *element = type->slice.elem;
    d.has_elem_type = true;
    d.elem_type_kind = (enum CkTypeKind)element->kind;
    if (element->kind == SC_TY_PRIM) d.elem_prim = (enum CkPrimKind)element->prim;
    return d;
}

ScExtentCheck sc_extent_check(ScExpr *call, const ScBuiltin *builtin) {
    const ScBuiltinContract *contract = &builtin->contract;
    const size_t arg_count = call->call.arg_count;

    struct CkExtentArgDesc stack_args[16];
    struct CkExtentArgDesc *heap_args = nullptr;
    struct CkExtentArgDesc *args_buf = stack_args;
    size_t args_len = 0U;

    if (contract->len_arg >= 0 && arg_count > 0U) {
        args_len = arg_count;
        if (args_len > 16U) {
            const size_t max_size = (size_t)0U - (size_t)1U;
            if (args_len > max_size / sizeof(struct CkExtentArgDesc)) sc_checks_oom();
            heap_args = calloc(args_len, sizeof(struct CkExtentArgDesc));
            if (heap_args == nullptr) sc_checks_oom();
            args_buf = heap_args;
        } else {
            memset(stack_args, 0, args_len * sizeof(struct CkExtentArgDesc));
        }
        for (size_t p = 0U; p < 2U; ++p) {
            const int arg = contract->ptr_args[p];
            if (arg >= 0 && (size_t)arg < arg_count && call->call.args != nullptr) {
                args_buf[(size_t)arg] = ck_extent_arg_desc(call->call.args[(size_t)arg]);
            }
        }
    }

    const sc_slice_c_struct_CkExtentArgDesc slice = { .ptr = args_buf, .len = args_len };
    const struct CkExtentPlan plan = ck_extent_check(
        contract->ptr_args[0], contract->ptr_args[1], contract->len_arg, arg_count, slice);
    free(heap_args);

    ScExtentCheck check = { .call = call, .length_arg = plan.length_arg, .buffer_count = plan.buffer_count };
    for (size_t p = 0U; p < plan.buffer_count; ++p) {
        const size_t arg = plan.buffers[p].arg;
        check.buffers[p] = (ScExtentBuffer){
            .arg = arg,
            .byte_index = plan.buffers[p].has_byte_index ? call->call.args[arg]->unary.operand : nullptr,
        };
    }
    return check;
}

ScByteCallPlan sc_byte_call_plan(const ScExpr *call) {
    ScByteCallPlan out = {};
    const ScExtentCheck *check = call->call.extent_check;
    struct CkExtentBufferPlan bufs[2] = {};
    size_t buf_count = 0U;
    if (check != nullptr) {
        buf_count = check->buffer_count <= 2U ? (size_t)check->buffer_count : 2U;
        for (size_t p = 0U; p < buf_count; ++p) {
            bufs[p] = (struct CkExtentBufferPlan){
                .arg = check->buffers[p].arg,
                .has_byte_index = check->buffers[p].byte_index != nullptr,
            };
        }
    }

    const sc_slice_c_struct_CkExtentBufferPlan slice = { .ptr = bufs, .len = buf_count };
    const struct CkByteCallPlan p = ck_byte_call_plan(
        check != nullptr, check != nullptr ? check->length_arg : (int8_t)-1,
        call->call.arg_count, buf_count, slice);

    if (check == nullptr) return out;
    for (size_t i = 0U; i < SC_BUILTIN_MAX_PARAMS; ++i) {
        out.indices[i] = p.index_bufs[i] != CK_HOST_NONE ? check->buffers[p.index_bufs[i]].byte_index : nullptr;
    }
    out.step_count = p.step_count;
    out.length_arg = p.length_arg;
    for (size_t s = 0U; s < p.step_count; ++s) {
        out.steps[s] = (ScByteCallStep){
            .arg = p.steps[s].arg,
            .byte_index = p.steps[s].index_buf != CK_HOST_NONE ? check->buffers[p.steps[s].index_buf].byte_index : nullptr,
            .check_extent = p.steps[s].check_extent,
        };
    }
    return out;
}

static struct CkScalar ck_from_ctype(ScCType t) {
    return (struct CkScalar){
        .kind = (enum CkScalarKind)t.kind,
        .bits = t.bits,
        .is_u = t.is_u,
        .bit_precise = t.bit_precise,
    };
}

static ScCType ck_to_ctype(struct CkScalar s) {
    return (ScCType){
        .kind = (ScCKind)s.kind,
        .bits = s.bits,
        .is_u = s.is_u,
        .bit_precise = s.bit_precise,
    };
}

static ScArithPlan ck_to_arith_plan(struct CkArithPlan p) {
    return (ScArithPlan){
        .type = ck_to_ctype(p.type),
        .check = (ScArithCheck)p.check,
        .trap_overflow = p.trap_overflow,
        .wraps = p.wraps,
    };
}

ScArithCheck sc_arith_check(ScTokKind op) {
    return (ScArithCheck)ck_arith_check((enum CkTokKind)op);
}

ScTokKind sc_arith_base_op(ScTokKind op) {
    return (ScTokKind)ck_arith_base_op((enum CkTokKind)op);
}

bool sc_arith_traps(ScCType type, bool trap_overflow) {
    return ck_arith_traps(ck_from_ctype(type), trap_overflow);
}

ScArithPlan sc_arith_plan(ScTokKind op, ScCType lhs, ScCType rhs, bool trap_overflow) {
    const bool both_int = sc_ctype_is_int(lhs) && sc_ctype_is_int(rhs);
    const struct CkScalar promoted_lhs = both_int ? ck_from_ctype(sc_ctype_promote(lhs)) : (struct CkScalar){};
    const struct CkScalar common_type = both_int ? ck_from_ctype(sc_ctype_common(lhs, rhs)) : (struct CkScalar){};
    return ck_to_arith_plan(ck_arith_plan(
        (enum CkTokKind)op, ck_from_ctype(lhs), ck_from_ctype(rhs),
        promoted_lhs, common_type, trap_overflow));
}

ScArithPlan sc_arith_plan_incdec(ScTokKind op, ScCType operand, bool trap_overflow) {
    static constexpr ScCType c_int = { SC_C_INT, 32, false, false };
    const bool is_int = sc_ctype_is_int(operand);
    const struct CkScalar promoted_op = is_int ? ck_from_ctype(sc_ctype_promote(operand)) : (struct CkScalar){};
    const struct CkScalar common_int = is_int ? ck_from_ctype(sc_ctype_common(operand, c_int)) : (struct CkScalar){};
    return ck_to_arith_plan(ck_arith_plan_incdec(
        (enum CkTokKind)op, ck_from_ctype(operand), promoted_op, common_int, trap_overflow));
}

ScArithPlan sc_arith_plan_negate(ScCType operand, bool trap_overflow) {
    const ScCType p = sc_ctype_promote(operand);
    const struct CkScalar promoted_op = ck_from_ctype(p);
    const struct CkScalar common_self = sc_ctype_is_int(p) ? ck_from_ctype(sc_ctype_common(p, p)) : (struct CkScalar){};
    return ck_to_arith_plan(ck_arith_plan_negate(promoted_op, common_self, trap_overflow));
}

/* The address of a named fixed array cannot change. Otherwise keep the
 * compact bounds-first form only for side-effect-free named paths and
 * literals. Computed bases must run before either bound, even on a trap. */
bool sc_subslice_capture_first(const ScExpr *e) {
    const ScExpr *base = e->subslice.base;
    if (base->kind == SC_EXPR_IDENT && base->ty->kind == SC_TY_ARRAY) return false;
    const ScExpr *parts[] = {base, e->subslice.lo, e->subslice.hi};
    for (size_t i = 0; i < 3; ++i) {
        const ScExpr *p = parts[i];
        while (p->kind == SC_EXPR_MEMBER) {
            if (p->ty->is_volatile) return true;
            p = p->member.base;
        }
        if (p->ty->is_volatile) return true;
        if (p->kind != SC_EXPR_IDENT && p->kind != SC_EXPR_INT) return true;
    }
    return false;
}

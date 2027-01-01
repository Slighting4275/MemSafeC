/* See selfhost_checks.h. */

#include "selfhost_checks.h"
#include "checks_sc.h"
#include "common/target.h"
#include "selfhost_target.h"
#include "sema/checks.h"
#include "sema/type.h"
#include "test_process.h"

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Forward declarations for Stage 0's src/sema/checks.c twin. */
bool stage0_subslice_capture_first(const ScExpr *e);
ScIndexPlan stage0_index_plan(const ScExpr *index, bool retain_bounds_checks);
bool stage0_has_effects(const ScExpr *e);
bool stage0_assign_target_first(const ScExpr *assign);
bool stage0_assign_value_first(const ScExpr *assign);
ScCallPlan stage0_call_plan(const ScExpr *call);
ScType *stage0_call_param(const ScExpr *call, size_t i);
bool stage0_call_holds_arg(const ScExpr *call, size_t i);
ScExtentCheck stage0_extent_check(ScExpr *call, const ScBuiltin *builtin);
ScByteCallPlan stage0_byte_call_plan(const ScExpr *call);
ScArithCheck stage0_arith_check(ScTokKind op);
ScTokKind stage0_arith_base_op(ScTokKind op);
ScArithPlan stage0_arith_plan(ScTokKind op, ScCType lhs, ScCType rhs, bool trap_overflow);
ScArithPlan stage0_arith_plan_incdec(ScTokKind op, ScCType operand, bool trap_overflow);
ScArithPlan stage0_arith_plan_negate(ScCType operand, bool trap_overflow);
bool stage0_arith_traps(ScCType type, bool trap_overflow);

#define sc_subslice_capture_first stage0_subslice_capture_first
#define sc_index_plan stage0_index_plan
#define sc_has_effects stage0_has_effects
#define sc_assign_target_first stage0_assign_target_first
#define sc_assign_value_first stage0_assign_value_first
#define sc_call_plan stage0_call_plan
#define sc_call_param stage0_call_param
#define sc_call_holds_arg stage0_call_holds_arg
#define sc_extent_check stage0_extent_check
#define sc_byte_call_plan stage0_byte_call_plan
#define sc_arith_check stage0_arith_check
#define sc_arith_base_op stage0_arith_base_op
#define sc_arith_plan stage0_arith_plan
#define sc_arith_plan_incdec stage0_arith_plan_incdec
#define sc_arith_plan_negate stage0_arith_plan_negate
#define sc_arith_traps stage0_arith_traps
#include "sema/checks.c"
#undef sc_subslice_capture_first
#undef sc_index_plan
#undef sc_has_effects
#undef sc_assign_target_first
#undef sc_assign_value_first
#undef sc_call_plan
#undef sc_call_param
#undef sc_call_holds_arg
#undef sc_extent_check
#undef sc_byte_call_plan
#undef sc_arith_check
#undef sc_arith_base_op
#undef sc_arith_plan
#undef sc_arith_plan_incdec
#undef sc_arith_plan_negate
#undef sc_arith_traps

typedef struct ChecksApi {
    bool (*subslice_capture_first)(const ScExpr *e);
    ScIndexPlan (*index_plan)(const ScExpr *e, bool retain_bounds_checks);
    bool (*has_effects)(const ScExpr *e);
    bool (*assign_target_first)(const ScExpr *e);
    bool (*assign_value_first)(const ScExpr *e);
    ScCallPlan (*call_plan)(const ScExpr *call);
    ScType *(*call_param)(const ScExpr *call, size_t i);
    bool (*call_holds_arg)(const ScExpr *call, size_t i);
    ScExtentCheck (*extent_check)(ScExpr *call, const ScBuiltin *builtin);
    ScByteCallPlan (*byte_call_plan)(const ScExpr *call);
    ScArithCheck (*arith_check)(ScTokKind op);
    ScTokKind (*arith_base_op)(ScTokKind op);
    ScArithPlan (*arith_plan)(ScTokKind op, ScCType lhs, ScCType rhs, bool trap_overflow);
    ScArithPlan (*arith_plan_incdec)(ScTokKind op, ScCType operand, bool trap_overflow);
    ScArithPlan (*arith_plan_negate)(ScCType operand, bool trap_overflow);
    bool (*arith_traps)(ScCType type, bool trap_overflow);
} ChecksApi;

static void init_expr(ScExpr *o, ScExprKind kind) {
    memset(o, 0, sizeof *o);
    o->kind = kind;
}

static void init_type(ScType *o, ScTypeKind kind) {
    memset(o, 0, sizeof *o);
    o->kind = kind;
}

static void init_prim_type(ScType *o, ScPrimKind prim) {
    init_type(o, SC_TY_PRIM);
    o->prim = prim;
}

static bool same_ctype(ScCType a, ScCType b) {
    return a.kind == b.kind && a.bits == b.bits && a.is_u == b.is_u && a.bit_precise == b.bit_precise;
}

static bool same_arith_plan(ScArithPlan a, ScArithPlan b) {
    return same_ctype(a.type, b.type) && a.check == b.check &&
           a.trap_overflow == b.trap_overflow && a.wraps == b.wraps;
}

static bool same_index_plan(ScIndexPlan a, ScIndexPlan b) {
    return a.kind == b.kind && a.check_bounds == b.check_bounds &&
           a.argv_count == b.argv_count && a.base_first == b.base_first;
}

static bool same_extent_check(const ScExtentCheck *a, const ScExtentCheck *b) {
    if (a->call != b->call || a->length_arg != b->length_arg || a->buffer_count != b->buffer_count) return false;
    for (size_t i = 0; i < a->buffer_count; ++i) {
        if (a->buffers[i].arg != b->buffers[i].arg || a->buffers[i].byte_index != b->buffers[i].byte_index) return false;
    }
    return true;
}

static bool same_byte_call_plan(const ScByteCallPlan *a, const ScByteCallPlan *b) {
    if (a->step_count != b->step_count || a->length_arg != b->length_arg) return false;
    for (size_t i = 0; i < SC_BUILTIN_MAX_PARAMS; ++i) {
        if (a->indices[i] != b->indices[i]) return false;
    }
    for (size_t i = 0; i < a->step_count; ++i) {
        if (a->steps[i].arg != b->steps[i].arg ||
            a->steps[i].byte_index != b->steps[i].byte_index ||
            a->steps[i].check_extent != b->steps[i].check_extent) return false;
    }
    return true;
}

static size_t compare_all(const ChecksApi *a, const ChecksApi *b, size_t *total) {
    size_t failed = 0;

    ScType ty_i32, ty_u8, ty_char, ty_i8, ty_u16, ty_struct, ty_array, ty_slice_u8, ty_slice_char, ty_slice_i32, ty_ptr_i32, ty_ptr_slice;
    init_prim_type(&ty_i32, SC_PRIM_I32);
    init_prim_type(&ty_u8, SC_PRIM_U8);
    init_prim_type(&ty_char, SC_PRIM_CHAR);
    init_prim_type(&ty_i8, SC_PRIM_I8);
    init_prim_type(&ty_u16, SC_PRIM_U16);
    init_type(&ty_struct, SC_TY_STRUCT);
    init_type(&ty_array, SC_TY_ARRAY); ty_array.array.elem = &ty_i32; ty_array.array.len = 4;
    init_type(&ty_slice_u8, SC_TY_SLICE); ty_slice_u8.slice.elem = &ty_u8;
    init_type(&ty_slice_char, SC_TY_SLICE); ty_slice_char.slice.elem = &ty_char;
    init_type(&ty_slice_i32, SC_TY_SLICE); ty_slice_i32.slice.elem = &ty_i32;
    init_type(&ty_ptr_i32, SC_TY_PTR); ty_ptr_i32.ptr.inner = &ty_i32;
    init_type(&ty_ptr_slice, SC_TY_PTR); ty_ptr_slice.ptr.inner = &ty_slice_u8;

    ScType ty_vol_i32 = ty_i32; ty_vol_i32.is_volatile = true;
    ScType ty_vol_struct = ty_struct; ty_vol_struct.is_volatile = true;
    ScType ty_vol_slice = ty_slice_u8; ty_vol_slice.is_volatile = true;

    ScExpr lit0, lit1, id_i32, id_arr, id_arr_param, id_slice, id_struct, id_vol_i32, id_vol_struct, call_expr, inc_expr;
    init_expr(&lit0, SC_EXPR_INT); lit0.ty = &ty_i32; lit0.int_lit.val = 0;
    init_expr(&lit1, SC_EXPR_INT); lit1.ty = &ty_i32; lit1.int_lit.val = 1;
    init_expr(&id_i32, SC_EXPR_IDENT); id_i32.ty = &ty_i32;
    init_expr(&id_arr, SC_EXPR_IDENT); id_arr.ty = &ty_array;
    init_expr(&id_arr_param, SC_EXPR_IDENT); id_arr_param.ty = &ty_array; id_arr_param.is_array_param = true;
    init_expr(&id_slice, SC_EXPR_IDENT); id_slice.ty = &ty_slice_u8;
    init_expr(&id_struct, SC_EXPR_IDENT); id_struct.ty = &ty_struct;
    init_expr(&id_vol_i32, SC_EXPR_IDENT); id_vol_i32.ty = &ty_vol_i32;
    init_expr(&id_vol_struct, SC_EXPR_IDENT); id_vol_struct.ty = &ty_vol_struct;
    init_expr(&call_expr, SC_EXPR_CALL); call_expr.ty = &ty_i32; call_expr.call.callee = &id_i32;
    init_expr(&inc_expr, SC_EXPR_UNARY); inc_expr.ty = &ty_i32; inc_expr.unary.op = SC_TOK_PLUSPLUS; inc_expr.unary.operand = &id_i32;

    /* ==== Family 1: sc_subslice_capture_first (volatile nested members, fixed arrays, slices, computed bases/bounds) ==== */
    {
        ScExpr mem_plain, mem_outer_vol, mem_mid_vol, mem_inner_vol, mem_deep_plain, mem_computed;
        init_expr(&mem_plain, SC_EXPR_MEMBER); mem_plain.ty = &ty_slice_u8; mem_plain.member.base = &id_struct;
        init_expr(&mem_outer_vol, SC_EXPR_MEMBER); mem_outer_vol.ty = &ty_vol_slice; mem_outer_vol.member.base = &id_struct;
        ScExpr mid_vol;
        init_expr(&mid_vol, SC_EXPR_MEMBER); mid_vol.ty = &ty_vol_struct; mid_vol.member.base = &id_struct;
        init_expr(&mem_mid_vol, SC_EXPR_MEMBER); mem_mid_vol.ty = &ty_slice_u8; mem_mid_vol.member.base = &mid_vol;
        init_expr(&mem_inner_vol, SC_EXPR_MEMBER); mem_inner_vol.ty = &ty_slice_u8; mem_inner_vol.member.base = &id_vol_struct;
        ScExpr mid_plain;
        init_expr(&mid_plain, SC_EXPR_MEMBER); mid_plain.ty = &ty_struct; mid_plain.member.base = &id_struct;
        init_expr(&mem_deep_plain, SC_EXPR_MEMBER); mem_deep_plain.ty = &ty_slice_u8; mem_deep_plain.member.base = &mid_plain;
        init_expr(&mem_computed, SC_EXPR_MEMBER); mem_computed.ty = &ty_slice_u8; mem_computed.member.base = &call_expr;

        ScExpr mem_bound_vol;
        init_expr(&mem_bound_vol, SC_EXPR_MEMBER); mem_bound_vol.ty = &ty_vol_i32; mem_bound_vol.member.base = &id_struct;
        ScExpr mem_bound_plain;
        init_expr(&mem_bound_plain, SC_EXPR_MEMBER); mem_bound_plain.ty = &ty_i32; mem_bound_plain.member.base = &id_struct;

        ScExpr *bases[] = {
            &id_arr, &id_slice, &mem_plain, &mem_outer_vol, &mem_mid_vol,
            &mem_inner_vol, &mem_deep_plain, &mem_computed, &call_expr,
        };
        ScExpr *bounds[] = { &lit0, &id_i32, &id_vol_i32, &mem_bound_plain, &mem_bound_vol, &call_expr };
        for (size_t bi = 0; bi < sizeof bases / sizeof *bases; ++bi) {
            for (size_t li = 0; li < sizeof bounds / sizeof *bounds; ++li) {
                for (size_t hi = 0; hi < sizeof bounds / sizeof *bounds; ++hi) {
                    ScExpr sub;
                    init_expr(&sub, SC_EXPR_SUBSLICE);
                    sub.ty = &ty_slice_u8;
                    sub.subslice.base = bases[bi];
                    sub.subslice.lo = bounds[li];
                    sub.subslice.hi = bounds[hi];
                    ++*total;
                    if (a->subslice_capture_first(&sub) != b->subslice_capture_first(&sub)) ++failed;
                }
            }
        }
    }

    /* ==== Family 2: sc_index_plan across all ScIndexKind, elision/retain flags, effects, and deep fixed places ==== */
    {
        ScExpr id_raw, id_null_ty, call_slice, call_arr, mem_arr, mem_arrow_arr;
        init_expr(&id_raw, SC_EXPR_IDENT); id_raw.ty = &ty_ptr_i32;
        init_expr(&id_null_ty, SC_EXPR_IDENT); id_null_ty.ty = nullptr;
        init_expr(&call_slice, SC_EXPR_CALL); call_slice.ty = &ty_slice_u8; call_slice.call.callee = &id_i32;
        init_expr(&call_arr, SC_EXPR_CALL); call_arr.ty = &ty_array; call_arr.call.callee = &id_i32;
        init_expr(&mem_arr, SC_EXPR_MEMBER); mem_arr.ty = &ty_array; mem_arr.member.base = &id_struct;
        init_expr(&mem_arrow_arr, SC_EXPR_MEMBER); mem_arrow_arr.ty = &ty_array; mem_arrow_arr.member.base = &id_struct; mem_arrow_arr.member.is_arrow = true;

        /* Nested array-of-array fixed vs non-fixed index base */
        ScType ty_arr2;
        init_type(&ty_arr2, SC_TY_ARRAY); ty_arr2.array.elem = &ty_array; ty_arr2.array.len = 2;
        ScExpr id_arr2, idx_fixed_inner, idx_var_inner, idx_cstr_inner, idx_argv_inner;
        init_expr(&id_arr2, SC_EXPR_IDENT); id_arr2.ty = &ty_arr2;
        init_expr(&idx_fixed_inner, SC_EXPR_INDEX); idx_fixed_inner.ty = &ty_array; idx_fixed_inner.index.base = &id_arr2; idx_fixed_inner.index.index = &lit1;
        init_expr(&idx_var_inner, SC_EXPR_INDEX); idx_var_inner.ty = &ty_array; idx_var_inner.index.base = &id_arr2; idx_var_inner.index.index = &id_i32;
        init_expr(&idx_cstr_inner, SC_EXPR_INDEX); idx_cstr_inner.ty = &ty_array; idx_cstr_inner.index.base = &id_arr2; idx_cstr_inner.index.index = &lit1; idx_cstr_inner.index.cstr_bytes = true;
        init_expr(&idx_argv_inner, SC_EXPR_INDEX); idx_argv_inner.ty = &ty_array; idx_argv_inner.index.base = &id_arr2; idx_argv_inner.index.index = &lit1; idx_argv_inner.index.crt_argc = &id_i32;

        /* Deep (>64) member chain exercising heap fallback in ck_collect_place */
        ScExpr deep_chain[72];
        for (size_t k = 0; k < 72; ++k) {
            init_expr(&deep_chain[k], SC_EXPR_MEMBER);
            deep_chain[k].ty = (k == 71) ? &ty_array : &ty_struct;
            deep_chain[k].member.base = (k == 0) ? &id_struct : &deep_chain[k - 1];
        }

        ScExpr *bases[] = {
            &id_arr, &id_arr_param, &id_slice, &id_raw, &id_null_ty,
            &call_slice, &call_arr, &mem_arr, &mem_arrow_arr,
            &idx_fixed_inner, &idx_var_inner, &idx_cstr_inner, &idx_argv_inner, &deep_chain[71],
        };
        ScExpr *indices[] = { &lit0, &id_i32, &inc_expr, &call_expr };

        for (size_t bi = 0; bi < sizeof bases / sizeof *bases; ++bi) {
            for (size_t ii = 0; ii < sizeof indices / sizeof *indices; ++ii) {
                for (unsigned mode = 0; mode < 3; ++mode) {
                    for (unsigned elided = 0; elided < 2; ++elided) {
                        for (unsigned retain = 0; retain < 2; ++retain) {
                            ScExpr idx;
                            init_expr(&idx, SC_EXPR_INDEX);
                            idx.ty = &ty_i32;
                            idx.index.base = bases[bi];
                            idx.index.index = indices[ii];
                            idx.index.cstr_bytes = (mode == 1);
                            idx.index.crt_argc = (mode == 2) ? &id_i32 : nullptr;
                            idx.index.bounds_elided = elided != 0U;
                            const ScIndexPlan pa = a->index_plan(&idx, retain != 0U);
                            const ScIndexPlan pb = b->index_plan(&idx, retain != 0U);
                            ++*total;
                            if (!same_index_plan(pa, pb)) ++failed;
                        }
                    }
                }
            }
        }
    }

    /* ==== Family 3: sc_has_effects, sc_assign_target_first (overwrite vs plain), sc_assign_value_first ==== */
    {
        /* All effectful vs pure expression forms, including deep >70-node tree for heap fallback */
        ScExpr take_e, arena_e, drop_e, dec_e, neg_e, add_e, assign_e, compound_e, deep_add[74];
        init_expr(&take_e, SC_EXPR_TAKE); take_e.take.place = &id_i32;
        init_expr(&arena_e, SC_EXPR_ARENA_ALLOC);
        init_expr(&drop_e, SC_EXPR_DROP_FREE); drop_e.drop_free.place = &id_i32;
        init_expr(&dec_e, SC_EXPR_UNARY); dec_e.unary.op = SC_TOK_MINUSMINUS; dec_e.unary.operand = &id_i32;
        init_expr(&neg_e, SC_EXPR_UNARY); neg_e.unary.op = SC_TOK_MINUS; neg_e.unary.operand = &id_i32;
        init_expr(&add_e, SC_EXPR_BINARY); add_e.binary.op = SC_TOK_PLUS; add_e.binary.lhs = &id_i32; add_e.binary.rhs = &lit1;
        init_expr(&assign_e, SC_EXPR_BINARY); assign_e.binary.op = SC_TOK_EQ; assign_e.binary.lhs = &id_i32; assign_e.binary.rhs = &lit1;
        init_expr(&compound_e, SC_EXPR_BINARY); compound_e.binary.op = SC_TOK_LSHIFT_EQ; compound_e.binary.lhs = &id_i32; compound_e.binary.rhs = &lit1;

        for (size_t k = 0; k < 74; ++k) {
            init_expr(&deep_add[k], SC_EXPR_BINARY);
            deep_add[k].binary.op = SC_TOK_PLUS;
            deep_add[k].binary.lhs = (k == 0) ? &id_i32 : &deep_add[k - 1];
            deep_add[k].binary.rhs = &lit1;
        }
        ScExpr deep_with_call = deep_add[73];
        ScExpr deep_leaf;
        init_expr(&deep_leaf, SC_EXPR_BINARY); deep_leaf.binary.op = SC_TOK_PLUS; deep_leaf.binary.lhs = &deep_add[72]; deep_leaf.binary.rhs = &call_expr;
        deep_with_call.binary.lhs = &deep_leaf;

        ScExpr *eff_cases[] = {
            nullptr, &lit0, &id_i32, &neg_e, &add_e, &call_expr, &take_e, &arena_e,
            &drop_e, &inc_expr, &dec_e, &assign_e, &compound_e, &deep_add[73], &deep_with_call,
        };
        for (size_t i = 0; i < sizeof eff_cases / sizeof *eff_cases; ++i) {
            ++*total;
            if (a->has_effects(eff_cases[i]) != b->has_effects(eff_cases[i])) ++failed;
        }

        /* Overwrite vs plain assignment target/value order:
         * Crucially, arr[i++] has sc_has_effects==true but sc_address_calls==false,
         * while arr[f()] has both true, and arr[i] has both false. */
        ScExpr idx_inc, idx_call, idx_plain, idx_slice_plain, deref_ptr;
        init_expr(&idx_inc, SC_EXPR_INDEX); idx_inc.ty = &ty_i32; idx_inc.index.base = &id_arr; idx_inc.index.index = &inc_expr;
        init_expr(&idx_call, SC_EXPR_INDEX); idx_call.ty = &ty_i32; idx_call.index.base = &id_arr; idx_call.index.index = &call_expr;
        init_expr(&idx_plain, SC_EXPR_INDEX); idx_plain.ty = &ty_i32; idx_plain.index.base = &id_arr; idx_plain.index.index = &lit0;
        init_expr(&idx_slice_plain, SC_EXPR_INDEX); idx_slice_plain.ty = &ty_u8; idx_slice_plain.index.base = &id_slice; idx_slice_plain.index.index = &lit0;
        init_expr(&deref_ptr, SC_EXPR_UNARY); deref_ptr.ty = &ty_i32; deref_ptr.unary.op = SC_TOK_STAR; deref_ptr.unary.operand = &id_i32;

        ScExpr *lhs_list[] = { &id_i32, &id_arr_param, &idx_plain, &idx_slice_plain, &deref_ptr, &idx_inc, &idx_call };
        ScExpr *rhs_list[] = { &lit1, &add_e, &inc_expr, &call_expr };
        int dummy_overwrite_storage = 0;
        struct ScExitAction *fake_overwrite = (struct ScExitAction *)&dummy_overwrite_storage;

        for (size_t li = 0; li < sizeof lhs_list / sizeof *lhs_list; ++li) {
            for (size_t ri = 0; ri < sizeof rhs_list / sizeof *rhs_list; ++ri) {
                for (unsigned ov = 0; ov < 2; ++ov) {
                    ScExpr asgn;
                    init_expr(&asgn, SC_EXPR_BINARY);
                    asgn.binary.op = SC_TOK_EQ;
                    asgn.binary.lhs = lhs_list[li];
                    asgn.binary.rhs = rhs_list[ri];
                    asgn.binary.overwrite = ov ? fake_overwrite : nullptr;
                    ++*total;
                    if (a->assign_target_first(&asgn) != b->assign_target_first(&asgn)) ++failed;
                    ++*total;
                    if (a->assign_value_first(&asgn) != b->assign_value_first(&asgn)) ++failed;
                }
            }
        }
    }

    /* ==== Family 4: sc_call_plan, sc_call_param, sc_call_holds_arg (including >64-arg heap fallback) ==== */
    {
        ScType *params3[3] = { &ty_i32, &ty_struct, &ty_slice_u8 };
        ScType fn_ty, ptr_fn_ty, ptr_null_ty, ptr_i32_ty;
        init_type(&fn_ty, SC_TY_FUNC); fn_ty.func.params = params3; fn_ty.func.param_count = 3;
        init_type(&ptr_fn_ty, SC_TY_PTR); ptr_fn_ty.ptr.inner = &fn_ty;
        init_type(&ptr_null_ty, SC_TY_PTR); ptr_null_ty.ptr.inner = nullptr;
        init_type(&ptr_i32_ty, SC_TY_PTR); ptr_i32_ty.ptr.inner = &ty_i32;

        ScType *callee_tys[] = { nullptr, &fn_ty, &ptr_fn_ty, &ptr_null_ty, &ptr_i32_ty, &ty_i32, &ty_struct };
        for (size_t ci = 0; ci < sizeof callee_tys / sizeof *callee_tys; ++ci) {
            ScExpr callee, call;
            init_expr(&callee, SC_EXPR_IDENT); callee.ty = callee_tys[ci];
            init_expr(&call, SC_EXPR_CALL); call.call.callee = &callee;
            const ScCallPlan pa = a->call_plan(&call);
            const ScCallPlan pb = b->call_plan(&call);
            ++*total;
            if (pa.signature != pb.signature || pa.through_pointer != pb.through_pointer) ++failed;
            for (size_t pi = 0; pi <= 4; ++pi) {
                ++*total;
                if (a->call_param(&call, pi) != b->call_param(&call, pi)) ++failed;
            }
        }

        /* sc_call_holds_arg: struct, slice, scalar, ptr; pure vs effectful trailing args; 72-arg heap fallback */
        ScExpr arg_struct, arg_slice, arg_scalar, arg_ptr;
        init_expr(&arg_struct, SC_EXPR_IDENT); arg_struct.ty = &ty_struct;
        init_expr(&arg_slice, SC_EXPR_IDENT); arg_slice.ty = &ty_slice_u8;
        init_expr(&arg_scalar, SC_EXPR_IDENT); arg_scalar.ty = &ty_i32;
        init_expr(&arg_ptr, SC_EXPR_IDENT); arg_ptr.ty = &ty_ptr_i32;

        ScExpr *small_args[4] = { &arg_struct, &arg_slice, &arg_scalar, &lit1 };
        ScExpr *small_args_eff[4] = { &arg_struct, &arg_slice, &arg_scalar, &call_expr };
        ScExpr *small_args_ptr[3] = { &arg_ptr, &arg_slice, &inc_expr };
        ScExpr call;
        init_expr(&call, SC_EXPR_CALL); call.call.callee = &id_i32;

        call.call.args = small_args; call.call.arg_count = 4;
        for (size_t i = 0; i < 4; ++i) { ++*total; if (a->call_holds_arg(&call, i) != b->call_holds_arg(&call, i)) ++failed; }
        call.call.args = small_args_eff; call.call.arg_count = 4;
        for (size_t i = 0; i < 4; ++i) { ++*total; if (a->call_holds_arg(&call, i) != b->call_holds_arg(&call, i)) ++failed; }
        call.call.args = small_args_ptr; call.call.arg_count = 3;
        for (size_t i = 0; i < 3; ++i) { ++*total; if (a->call_holds_arg(&call, i) != b->call_holds_arg(&call, i)) ++failed; }

        ScExpr *big_args[72];
        for (size_t i = 0; i < 72; ++i) big_args[i] = &arg_scalar;
        big_args[0] = &arg_struct;
        big_args[1] = &arg_slice;
        big_args[70] = &call_expr;
        call.call.args = big_args; call.call.arg_count = 72;
        for (size_t i = 0; i < 72; ++i) {
            ++*total;
            if (a->call_holds_arg(&call, i) != b->call_holds_arg(&call, i)) ++failed;
        }
        big_args[70] = &lit1;
        for (size_t i = 0; i < 3; ++i) {
            ++*total;
            if (a->call_holds_arg(&call, i) != b->call_holds_arg(&call, i)) ++failed;
        }
    }

    /* ==== Family 5: sc_extent_check and sc_byte_call_plan (all SC_BUILTINS, multi-extent, arg-before-extent order) ==== */
    {
        ScExpr id_s_u8, id_s_char, id_s_i32, id_s_i8, id_s_null;
        init_expr(&id_s_u8, SC_EXPR_IDENT); id_s_u8.ty = &ty_slice_u8;
        init_expr(&id_s_char, SC_EXPR_IDENT); id_s_char.ty = &ty_slice_char;
        init_expr(&id_s_i32, SC_EXPR_IDENT); id_s_i32.ty = &ty_slice_i32;
        ScType ty_slice_i8; init_type(&ty_slice_i8, SC_TY_SLICE); ty_slice_i8.slice.elem = &ty_i8;
        init_expr(&id_s_i8, SC_EXPR_IDENT); id_s_i8.ty = &ty_slice_i8;
        init_expr(&id_s_null, SC_EXPR_IDENT); id_s_null.ty = nullptr;

        ScExpr idx_u8, idx_char, idx_i32, idx_i8, idx_arr, idx_null;
        init_expr(&idx_u8, SC_EXPR_INDEX); idx_u8.index.base = &id_s_u8; idx_u8.index.index = &lit0;
        init_expr(&idx_char, SC_EXPR_INDEX); idx_char.index.base = &id_s_char; idx_char.index.index = &lit1;
        init_expr(&idx_i32, SC_EXPR_INDEX); idx_i32.index.base = &id_s_i32; idx_i32.index.index = &lit0;
        init_expr(&idx_i8, SC_EXPR_INDEX); idx_i8.index.base = &id_s_i8; idx_i8.index.index = &lit0;
        init_expr(&idx_arr, SC_EXPR_INDEX); idx_arr.index.base = &id_arr; idx_arr.index.index = &lit0;
        init_expr(&idx_null, SC_EXPR_INDEX); idx_null.index.base = &id_s_null; idx_null.index.index = &lit0;

        ScExpr amp_u8, amp_char, amp_i32, amp_i8, amp_arr, amp_null, amp_ident, star_u8;
        init_expr(&amp_u8, SC_EXPR_UNARY); amp_u8.unary.op = SC_TOK_AMP; amp_u8.unary.operand = &idx_u8;
        init_expr(&amp_char, SC_EXPR_UNARY); amp_char.unary.op = SC_TOK_AMP; amp_char.unary.operand = &idx_char;
        init_expr(&amp_i32, SC_EXPR_UNARY); amp_i32.unary.op = SC_TOK_AMP; amp_i32.unary.operand = &idx_i32;
        init_expr(&amp_i8, SC_EXPR_UNARY); amp_i8.unary.op = SC_TOK_AMP; amp_i8.unary.operand = &idx_i8;
        init_expr(&amp_arr, SC_EXPR_UNARY); amp_arr.unary.op = SC_TOK_AMP; amp_arr.unary.operand = &idx_arr;
        init_expr(&amp_null, SC_EXPR_UNARY); amp_null.unary.op = SC_TOK_AMP; amp_null.unary.operand = &idx_null;
        init_expr(&amp_ident, SC_EXPR_UNARY); amp_ident.unary.op = SC_TOK_AMP; amp_ident.unary.operand = &id_i32;
        init_expr(&star_u8, SC_EXPR_UNARY); star_u8.unary.op = SC_TOK_STAR; star_u8.unary.operand = &idx_u8;

        ScExpr *buf_forms[] = { &amp_u8, &amp_char, &amp_i32, &amp_i8, &amp_arr, &amp_null, &amp_ident, &star_u8, &id_i32 };

        /* Every built-in contract against multiple argument shapes */
        for (size_t bi = 0; bi < SC_BUILTIN_COUNT; ++bi) {
            const ScBuiltin *builtin = &SC_BUILTINS[bi];
            for (size_t f0 = 0; f0 < sizeof buf_forms / sizeof *buf_forms; ++f0) {
                ScExpr *args3[3] = { buf_forms[f0], buf_forms[(f0 + 1) % (sizeof buf_forms / sizeof *buf_forms)], &lit1 };
                for (size_t ac = 0; ac <= 3; ++ac) {
                    ScExpr call;
                    init_expr(&call, SC_EXPR_CALL);
                    call.call.callee = &id_i32;
                    call.call.args = ac > 0 ? args3 : nullptr;
                    call.call.arg_count = ac;
                    ScExtentCheck ea = a->extent_check(&call, builtin);
                    ScExtentCheck eb = b->extent_check(&call, builtin);
                    ++*total;
                    if (!same_extent_check(&ea, &eb)) ++failed;

                    call.call.extent_check = &ea;
                    const ScByteCallPlan pa = a->byte_call_plan(&call);
                    const ScByteCallPlan pb = b->byte_call_plan(&call);
                    ++*total;
                    if (!same_byte_call_plan(&pa, &pb)) ++failed;
                }
            }
        }

        /* Explicit verification of multi-arg + multi-extent step ordering (e.g. sc_memcpy(dst, src, n)) */
        {
            const ScBuiltin *bi_memcpy = sc_builtin_find("sc_memcpy");
            REQUIRE(bi_memcpy != nullptr);
            ScExpr *args3[3] = { &amp_u8, &amp_char, &lit1 };
            ScExpr call;
            init_expr(&call, SC_EXPR_CALL);
            call.call.callee = &id_i32;
            call.call.args = args3;
            call.call.arg_count = 3;
            ScExtentCheck ea = a->extent_check(&call, bi_memcpy);
            ScExtentCheck eb = b->extent_check(&call, bi_memcpy);
            ++*total;
            if (!same_extent_check(&ea, &eb)) ++failed;

            call.call.extent_check = &ea;
            const ScByteCallPlan pa = a->byte_call_plan(&call);
            call.call.extent_check = &eb;
            const ScByteCallPlan pb = b->byte_call_plan(&call);
            ++*total;
            if (!same_byte_call_plan(&pa, &pb)) ++failed;
            if (pb.step_count != 5 || pb.length_arg != 2 ||
                pb.steps[0].check_extent || pb.steps[0].arg != 0 || pb.steps[0].byte_index != &idx_u8 ||
                pb.steps[1].check_extent || pb.steps[1].arg != 1 || pb.steps[1].byte_index != &idx_char ||
                pb.steps[2].check_extent || pb.steps[2].arg != 2 || pb.steps[2].byte_index != nullptr ||
                !pb.steps[3].check_extent || pb.steps[3].arg != 0 || pb.steps[3].byte_index != nullptr ||
                !pb.steps[4].check_extent || pb.steps[4].arg != 1 || pb.steps[4].byte_index != nullptr) {
                ++failed;
            }
            *total += 5;

            /* arg_count > SC_BUILTIN_MAX_PARAMS and extent_check == nullptr both yield empty plan */
            ScExpr *args4[4] = { &amp_u8, &amp_char, &lit1, &lit0 };
            call.call.args = args4; call.call.arg_count = 4;
            call.call.extent_check = &ea;
            const ScByteCallPlan oa = a->byte_call_plan(&call);
            const ScByteCallPlan ob = b->byte_call_plan(&call);
            ++*total;
            if (!same_byte_call_plan(&oa, &ob)) ++failed;

            call.call.arg_count = 3;
            call.call.extent_check = nullptr;
            const ScByteCallPlan na = a->byte_call_plan(&call);
            const ScByteCallPlan nb = b->byte_call_plan(&call);
            ++*total;
            if (!same_byte_call_plan(&na, &nb)) ++failed;
        }
    }

    /* ==== Family 6: Arithmetic plans across all 5 targets, all operators, _BitInt exemption, shifts, incdec, negate ==== */
    {
        static const ScTokKind OPS[] = {
            SC_TOK_EOF, SC_TOK_IDENT, SC_TOK_PLUS, SC_TOK_PLUSPLUS, SC_TOK_PLUS_EQ,
            SC_TOK_MINUS, SC_TOK_MINUSMINUS, SC_TOK_MINUS_EQ, SC_TOK_STAR, SC_TOK_STAR_EQ,
            SC_TOK_SLASH, SC_TOK_SLASH_EQ, SC_TOK_PERCENT, SC_TOK_PERCENT_EQ,
            SC_TOK_AMP, SC_TOK_AMPAMP, SC_TOK_AMP_EQ, SC_TOK_PIPE, SC_TOK_PIPEPIPE, SC_TOK_PIPE_EQ,
            SC_TOK_CARET, SC_TOK_CARET_EQ, SC_TOK_TILDE, SC_TOK_BANG, SC_TOK_BANG_EQ,
            SC_TOK_EQ, SC_TOK_EQEQ, SC_TOK_LT, SC_TOK_LT_EQ,
            SC_TOK_LSHIFT, SC_TOK_LSHIFT_EQ, SC_TOK_GT, SC_TOK_GT_EQ, SC_TOK_RSHIFT, SC_TOK_RSHIFT_EQ,
        };
        for (size_t oi = 0; oi < sizeof OPS / sizeof *OPS; ++oi) {
            ++*total;
            if (a->arith_check(OPS[oi]) != b->arith_check(OPS[oi])) ++failed;
            ++*total;
            if (a->arith_base_op(OPS[oi]) != b->arith_base_op(OPS[oi])) ++failed;
        }

        static const ScCType EXTRA_SCALARS[] = {
            { SC_C_OTHER, 0, false, false },
            { SC_C_OTHER, 64, true, false },
            { SC_C_BOOL, 8, true, false },
            { SC_C_INT, 0, false, false },
            { SC_C_INT, 0, false, true },
            { SC_C_INT, 7, false, true },
            { SC_C_INT, 7, true, true },
            { SC_C_INT, 32, false, true },
            { SC_C_INT, 32, true, true },
            { SC_C_INT, 64, false, true },
            { SC_C_INT, 128, false, true },
            { SC_C_FLOAT, 32, false, false },
            { SC_C_FLOAT, 64, false, false },
        };
        static const ScPrimKind TARGET_PRIMS[] = {
            SC_PRIM_BOOL, SC_PRIM_CHAR, SC_PRIM_I8, SC_PRIM_U8, SC_PRIM_I16, SC_PRIM_U16,
            SC_PRIM_I32, SC_PRIM_U32, SC_PRIM_LONG, SC_PRIM_ULONG, SC_PRIM_I64, SC_PRIM_U64,
            SC_PRIM_F32, SC_PRIM_F64,
        };
        static const ScTokKind ARITH_OPS[] = {
            SC_TOK_PLUS, SC_TOK_PLUS_EQ, SC_TOK_MINUS, SC_TOK_MINUS_EQ,
            SC_TOK_STAR, SC_TOK_STAR_EQ, SC_TOK_SLASH, SC_TOK_SLASH_EQ,
            SC_TOK_PERCENT, SC_TOK_PERCENT_EQ, SC_TOK_LSHIFT, SC_TOK_LSHIFT_EQ,
            SC_TOK_RSHIFT, SC_TOK_RSHIFT_EQ, SC_TOK_AMP, SC_TOK_PIPE_EQ, SC_TOK_CARET,
            SC_TOK_EQ, SC_TOK_LT,
        };

        for (size_t ti = 0; ti < SELFHOST_TARGET_COUNT; ++ti) {
            ScTargetInfo target = {};
            REQUIRE(sc_target_parse(SELFHOST_TRIPLES[ti], &target));
            ScCType scalars[sizeof TARGET_PRIMS / sizeof *TARGET_PRIMS + sizeof EXTRA_SCALARS / sizeof *EXTRA_SCALARS];
            size_t sc_count = 0;
            for (size_t pi = 0; pi < sizeof TARGET_PRIMS / sizeof *TARGET_PRIMS; ++pi) {
                ScType pt;
                init_prim_type(&pt, TARGET_PRIMS[pi]);
                scalars[sc_count++] = sc_ctype_of_type(&target, &pt);
            }
            for (size_t ei = 0; ei < sizeof EXTRA_SCALARS / sizeof *EXTRA_SCALARS; ++ei) {
                scalars[sc_count++] = EXTRA_SCALARS[ei];
            }

            for (size_t i = 0; i < sc_count; ++i) {
                for (unsigned trap = 0; trap < 2; ++trap) {
                    ++*total;
                    if (a->arith_traps(scalars[i], trap != 0U) != b->arith_traps(scalars[i], trap != 0U)) ++failed;

                    const ScArithPlan na = a->arith_plan_negate(scalars[i], trap != 0U);
                    const ScArithPlan nb = b->arith_plan_negate(scalars[i], trap != 0U);
                    ++*total;
                    if (!same_arith_plan(na, nb)) ++failed;

                    static const ScTokKind INC_OPS[2] = { SC_TOK_PLUSPLUS, SC_TOK_MINUSMINUS };
                    for (size_t io = 0; io < 2; ++io) {
                        const ScArithPlan ia = a->arith_plan_incdec(INC_OPS[io], scalars[i], trap != 0U);
                        const ScArithPlan ib = b->arith_plan_incdec(INC_OPS[io], scalars[i], trap != 0U);
                        ++*total;
                        if (!same_arith_plan(ia, ib)) ++failed;
                    }
                }
            }

            /* Pairwise binary & compound-assignment matrix (representative slice of scalars across targets) */
            static const size_t PAIR_IDX[] = { 0, 1, 2, 3, 6, 7, 8, 9, 10, 11, 12, 14, 17, 19, 21, 23 };
            for (size_t oi = 0; oi < sizeof ARITH_OPS / sizeof *ARITH_OPS; ++oi) {
                for (size_t li = 0; li < sizeof PAIR_IDX / sizeof *PAIR_IDX; ++li) {
                    for (size_t ri = 0; ri < sizeof PAIR_IDX / sizeof *PAIR_IDX; ++ri) {
                        const ScCType lhs = scalars[PAIR_IDX[li]];
                        const ScCType rhs = scalars[PAIR_IDX[ri]];
                        for (unsigned trap = 0; trap < 2; ++trap) {
                            const ScArithPlan pa = a->arith_plan(ARITH_OPS[oi], lhs, rhs, trap != 0U);
                            const ScArithPlan pb = b->arith_plan(ARITH_OPS[oi], lhs, rhs, trap != 0U);
                            ++*total;
                            if (!same_arith_plan(pa, pb)) ++failed;
                        }
                    }
                }
            }
        }
    }

    return failed;
}

/* ---- 13 Planted-fault detectors ---- */

static bool fault_volatile_nested_member(const ScExpr *e) {
    const ScExpr *base = e->subslice.base;
    if (base->kind == SC_EXPR_IDENT && base->ty->kind == SC_TY_ARRAY) return false;
    const ScExpr *parts[] = { base, e->subslice.lo, e->subslice.hi };
    for (size_t i = 0; i < 3; ++i) {
        const ScExpr *p = parts[i];
        while (p->kind == SC_EXPR_MEMBER) p = p->member.base; /* drops intermediate is_volatile */
        if (p->ty->is_volatile) return true;
        if (p->kind != SC_EXPR_IDENT && p->kind != SC_EXPR_INT) return true;
    }
    return false;
}

static ScIndexPlan fault_ignore_retain_bounds(const ScExpr *e, bool retain_bounds_checks) {
    (void)retain_bounds_checks;
    return sc_index_plan(e, false);
}

static ScIndexPlan fault_elide_cstr_bounds(const ScExpr *e, bool retain_bounds_checks) {
    ScIndexPlan p = sc_index_plan(e, retain_bounds_checks);
    if (p.kind == SC_INDEX_CSTR && e->index.bounds_elided && !retain_bounds_checks) p.check_bounds = false;
    return p;
}

static ScIndexPlan fault_array_param_fixed_place(const ScExpr *e, bool retain_bounds_checks) {
    ScIndexPlan p = sc_index_plan(e, retain_bounds_checks);
    if (e->index.base->kind == SC_EXPR_IDENT && e->index.base->is_array_param) p.base_first = false;
    return p;
}

static bool fault_overwrite_uses_has_effects(const ScExpr *e) {
    return sc_has_effects(e->binary.lhs);
}

static bool fault_value_first_on_fixed_place(const ScExpr *e) {
    return !sc_has_effects(e->binary.lhs) && sc_has_effects(e->binary.rhs);
}

static ScCallPlan fault_call_plan_no_pointer(const ScExpr *call) {
    ScCallPlan p = sc_call_plan(call);
    p.through_pointer = false;
    return p;
}

static bool fault_call_holds_drops_slice(const ScExpr *call, size_t i) {
    if (call->call.args[i]->ty->kind == SC_TY_SLICE) return false;
    return sc_call_holds_arg(call, i);
}

static ScExtentCheck fault_extent_rejects_char_slice(ScExpr *call, const ScBuiltin *builtin) {
    ScExtentCheck c = sc_extent_check(call, builtin);
    for (size_t i = 0; i < c.buffer_count; ++i) {
        if (c.buffers[i].byte_index != nullptr &&
            c.buffers[i].byte_index->index.base->ty->slice.elem->prim == SC_PRIM_CHAR) {
            c.buffers[i].byte_index = nullptr;
        }
    }
    return c;
}

static ScByteCallPlan fault_byte_call_interleaves_extent(const ScExpr *call) {
    ScByteCallPlan p = sc_byte_call_plan(call);
    if (p.step_count >= 5) {
        const ScByteCallStep tmp = p.steps[2];
        p.steps[2] = p.steps[3];
        p.steps[3] = tmp;
    }
    return p;
}

static bool fault_bitint_traps_overflow(ScCType type, bool trap_overflow) {
    return trap_overflow && sc_ctype_is_int(type) && !type.is_u;
}

static ScArithPlan fault_shift_uses_common_type(ScTokKind op, ScCType lhs, ScCType rhs, bool trap_overflow) {
    ScArithPlan p = sc_arith_plan(op, lhs, rhs, trap_overflow);
    ScTokKind base = sc_arith_base_op(op);
    if ((base == SC_TOK_LSHIFT || base == SC_TOK_RSHIFT) && sc_ctype_is_int(lhs) && sc_ctype_is_int(rhs)) {
        p.type = sc_ctype_common(lhs, rhs);
    }
    return p;
}

static ScArithPlan fault_negate_no_promote(ScCType operand, bool trap_overflow) {
    ScArithPlan p = sc_arith_plan_negate(operand, trap_overflow);
    if (sc_ctype_is_int(operand) && operand.bits == 8 && !operand.bit_precise) p.type = operand;
    return p;
}

static size_t run_planted_faults(const ChecksApi *oracle, const ChecksApi *shipped) {
    static constexpr unsigned FAULT_COUNT = 13U;
    size_t detected = 0;
    for (unsigned f = 0; f < FAULT_COUNT; ++f) {
        ChecksApi broken = *shipped;
        switch (f) {
            case 0: broken.subslice_capture_first = fault_volatile_nested_member; break;
            case 1: broken.index_plan = fault_ignore_retain_bounds; break;
            case 2: broken.index_plan = fault_elide_cstr_bounds; break;
            case 3: broken.index_plan = fault_array_param_fixed_place; break;
            case 4: broken.assign_target_first = fault_overwrite_uses_has_effects; break;
            case 5: broken.assign_value_first = fault_value_first_on_fixed_place; break;
            case 6: broken.call_plan = fault_call_plan_no_pointer; break;
            case 7: broken.call_holds_arg = fault_call_holds_drops_slice; break;
            case 8: broken.extent_check = fault_extent_rejects_char_slice; break;
            case 9: broken.byte_call_plan = fault_byte_call_interleaves_extent; break;
            case 10: broken.arith_traps = fault_bitint_traps_overflow; break;
            case 11: broken.arith_plan = fault_shift_uses_common_type; break;
            case 12: broken.arith_plan_negate = fault_negate_no_promote; break;
        }
        size_t ignored = 0;
        const size_t mismatches = compare_all(oracle, &broken, &ignored);
        REQUIRE(mismatches > 0);
        ++detected;
    }
    return detected;
}

/* ---- Harness query generator ---- */

static void write_index_check(FILE *q, struct CkIndexCheckDesc d) {
    REQUIRE(fprintf(q, " %u %u %u %u %u",
                    d.cstr_bytes ? 1U : 0U, d.bounds_elided ? 1U : 0U,
                    d.has_crt_argc ? 1U : 0U, d.has_base_type ? 1U : 0U,
                    (unsigned)d.base_type_kind) > 0);
}

static void write_place_step(FILE *q, struct CkPlaceStep s) {
    REQUIRE(fprintf(q, " %u %u %u %u",
                    (unsigned)s.kind, s.is_array_param ? 1U : 0U,
                    s.is_arrow ? 1U : 0U, s.index_is_int ? 1U : 0U) > 0);
    write_index_check(q, s.index_desc);
}

static void write_scalar(FILE *q, struct CkScalar s) {
    REQUIRE(fprintf(q, " %u %" PRIu32 " %u %u",
                    (unsigned)s.kind, s.bits, s.is_u ? 1U : 0U, s.bit_precise ? 1U : 0U) > 0);
}

static void write_arith_plan_ans(FILE *a, struct CkArithPlan p) {
    REQUIRE(fprintf(a, "%u %" PRIu32 " %u %u %u %u %u",
                    (unsigned)p.type.kind, p.type.bits, p.type.is_u ? 1U : 0U,
                    p.type.bit_precise ? 1U : 0U, (unsigned)p.check,
                    p.trap_overflow ? 1U : 0U, p.wraps ? 1U : 0U) > 0);
}

static struct CkScalar to_ck_scalar(ScCType t) {
    return (struct CkScalar){ (enum CkScalarKind)t.kind, t.bits, t.is_u, t.bit_precise };
}

static size_t emit_harness_cases(FILE *q, FILE *a) {
    size_t queries = 0;

    /* E queries: ck_has_effects */
    {
        static const struct CkEffectNode PURE[3] = {
            { CK_EXPR_BINARY, CK_TOK_PLUS }, { CK_EXPR_UNARY, CK_TOK_MINUS }, { CK_EXPR_IDENT, CK_TOK_EOF },
        };
        static const struct CkEffectNode CALL[2] = {
            { CK_EXPR_BINARY, CK_TOK_PLUS }, { CK_EXPR_CALL, CK_TOK_EOF },
        };
        static const struct CkEffectNode INC[2] = {
            { CK_EXPR_INT, CK_TOK_EOF }, { CK_EXPR_UNARY, CK_TOK_PLUSPLUS },
        };
        static const struct CkEffectNode ASSIGN[2] = {
            { CK_EXPR_INT, CK_TOK_EOF }, { CK_EXPR_BINARY, CK_TOK_PLUS_EQ },
        };
        static const struct CkEffectNode TAKE[1] = { { CK_EXPR_TAKE, CK_TOK_EOF } };
        static const struct CkEffectNode DROP[1] = { { CK_EXPR_DROP_FREE, CK_TOK_EOF } };
        static const struct CkEffectNode ARENA[1] = { { CK_EXPR_ARENA_ALLOC, CK_TOK_EOF } };
        const struct { const struct CkEffectNode *nodes; size_t len; } CASES[] = {
            { PURE, 0 }, { PURE, 3 }, { CALL, 2 }, { INC, 2 }, { ASSIGN, 2 }, { TAKE, 1 }, { DROP, 1 }, { ARENA, 1 },
        };
        for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) {
            REQUIRE(fprintf(q, "E %zu", CASES[i].len) > 0);
            for (size_t j = 0; j < CASES[i].len; ++j) {
                REQUIRE(fprintf(q, " %u %u", (unsigned)CASES[i].nodes[j].kind, (unsigned)CASES[i].nodes[j].op) > 0);
            }
            REQUIRE(fprintf(q, "\n") > 0);
            const bool res = ck_has_effects((sc_slice_c_struct_CkEffectNode){ CASES[i].nodes, CASES[i].len }, CASES[i].len);
            REQUIRE(fprintf(a, "%u\n", res ? 1U : 0U) > 0);
            ++queries;
        }
    }

    /* P queries: ck_is_fixed_place */
    static const struct CkPlaceStep STEP_ID = { .kind = CK_EXPR_IDENT, .is_array_param = false };
    static const struct CkPlaceStep STEP_PARAM = { .kind = CK_EXPR_IDENT, .is_array_param = true };
    static const struct CkPlaceStep STEP_DOT = { .kind = CK_EXPR_MEMBER, .is_arrow = false };
    static const struct CkPlaceStep STEP_ARROW = { .kind = CK_EXPR_MEMBER, .is_arrow = true };
    static const struct CkPlaceStep STEP_IDX_ARR = {
        .kind = CK_EXPR_INDEX, .index_is_int = true,
        .index_desc = { .has_base_type = true, .base_type_kind = CK_TY_ARRAY },
    };
    static const struct CkPlaceStep STEP_IDX_SLICE = {
        .kind = CK_EXPR_INDEX, .index_is_int = true,
        .index_desc = { .has_base_type = true, .base_type_kind = CK_TY_SLICE },
    };
    static const struct CkPlaceStep STEP_IDX_VAR = {
        .kind = CK_EXPR_INDEX, .index_is_int = false,
        .index_desc = { .has_base_type = true, .base_type_kind = CK_TY_ARRAY },
    };
    {
        const struct CkPlaceStep C0[1] = { STEP_ID };
        const struct CkPlaceStep C1[1] = { STEP_PARAM };
        const struct CkPlaceStep C2[3] = { STEP_DOT, STEP_IDX_ARR, STEP_ID };
        const struct CkPlaceStep C3[3] = { STEP_DOT, STEP_IDX_SLICE, STEP_ID };
        const struct CkPlaceStep C4[2] = { STEP_ARROW, STEP_ID };
        const struct CkPlaceStep C5[2] = { STEP_IDX_VAR, STEP_ID };
        const struct { const struct CkPlaceStep *s; size_t n; } CASES[] = {
            { C0, 0 }, { C0, 1 }, { C1, 1 }, { C2, 3 }, { C3, 3 }, { C4, 2 }, { C5, 2 },
        };
        for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) {
            REQUIRE(fprintf(q, "P %zu", CASES[i].n) > 0);
            for (size_t j = 0; j < CASES[i].n; ++j) write_place_step(q, CASES[i].s[j]);
            REQUIRE(fprintf(q, "\n") > 0);
            const bool res = ck_is_fixed_place((sc_slice_c_struct_CkPlaceStep){ CASES[i].s, CASES[i].n }, CASES[i].n);
            REQUIRE(fprintf(a, "%u\n", res ? 1U : 0U) > 0);
            ++queries;
        }
    }

    /* I queries: ck_index_plan */
    {
        const struct CkPlaceStep FIXED[2] = { STEP_DOT, STEP_ID };
        const struct CkPlaceStep NONFIXED[1] = { STEP_PARAM };
        static const struct CkIndexCheckDesc CHECKS[] = {
            { .cstr_bytes = true, .bounds_elided = true },
            { .has_crt_argc = true, .bounds_elided = true },
            { .has_crt_argc = true, .bounds_elided = false },
            { .has_base_type = true, .base_type_kind = CK_TY_ARRAY, .bounds_elided = true },
            { .has_base_type = true, .base_type_kind = CK_TY_SLICE, .bounds_elided = true },
            { .has_base_type = true, .base_type_kind = CK_TY_PTR, .bounds_elided = false },
        };
        for (size_t ci = 0; ci < sizeof CHECKS / sizeof *CHECKS; ++ci) {
            for (unsigned eff = 0; eff < 4; ++eff) {
                for (unsigned retain = 0; retain < 2; ++retain) {
                    const struct CkIndexDesc d = {
                        .check = CHECKS[ci],
                        .base_has_effects = (eff & 1U) != 0U,
                        .index_has_effects = (eff & 2U) != 0U,
                        .index_is_int = (ci % 2U) == 0U,
                    };
                    const struct CkPlaceStep *pl = (retain == 0U) ? FIXED : NONFIXED;
                    const size_t pl_len = (retain == 0U) ? 2U : 1U;
                    REQUIRE(fprintf(q, "I") > 0);
                    write_index_check(q, d.check);
                    REQUIRE(fprintf(q, " %u %u %u %u %zu",
                                    d.base_has_effects ? 1U : 0U, d.index_has_effects ? 1U : 0U,
                                    d.index_is_int ? 1U : 0U, retain, pl_len) > 0);
                    for (size_t j = 0; j < pl_len; ++j) write_place_step(q, pl[j]);
                    REQUIRE(fprintf(q, "\n") > 0);
                    const struct CkIndexPlan p = ck_index_plan(
                        d, (sc_slice_c_struct_CkPlaceStep){ pl, pl_len }, pl_len, retain != 0U);
                    REQUIRE(fprintf(a, "%u %u %u %u\n",
                                    (unsigned)p.kind, p.check_bounds ? 1U : 0U,
                                    p.has_argv_count ? 1U : 0U, p.base_first ? 1U : 0U) > 0);
                    ++queries;
                }
            }
        }
    }

    /* A queries: ck_assign_target_first + ck_assign_value_first */
    {
        const struct CkPlaceStep FIXED[1] = { STEP_ID };
        const struct CkPlaceStep NONFIXED[1] = { STEP_ARROW };
        for (unsigned mask = 0; mask < 16; ++mask) {
            const bool ov = (mask & 1U) != 0U;
            const bool ac = (mask & 2U) != 0U;
            const bool le = (mask & 4U) != 0U;
            const bool re = (mask & 8U) != 0U;
            for (unsigned fp = 0; fp < 2; ++fp) {
                const struct CkPlaceStep *pl = fp ? FIXED : NONFIXED;
                REQUIRE(fprintf(q, "A %u %u %u %u 1", ov ? 1U : 0U, ac ? 1U : 0U, le ? 1U : 0U, re ? 1U : 0U) > 0);
                write_place_step(q, pl[0]);
                REQUIRE(fprintf(q, "\n") > 0);
                const bool tf = ck_assign_target_first(ov, ac, le);
                const bool vf = ck_assign_value_first(le, re, (sc_slice_c_struct_CkPlaceStep){ pl, 1U }, 1U);
                REQUIRE(fprintf(a, "%u %u\n", tf ? 1U : 0U, vf ? 1U : 0U) > 0);
                ++queries;
            }
        }
    }

    /* C queries: ck_call_plan, ck_call_param, ck_call_holds_arg */
    {
        static const struct CkCallDesc DESCS[] = {
            { true, CK_TY_FUNC, false, CK_TY_ERROR },
            { true, CK_TY_PTR, true, CK_TY_FUNC },
            { true, CK_TY_PTR, true, CK_TY_PRIM },
            { true, CK_TY_PTR, false, CK_TY_ERROR },
            { false, CK_TY_ERROR, false, CK_TY_ERROR },
        };
        static const uint8_t EFF0[4] = { 0, 0, 0, 0 };
        static const uint8_t EFF1[4] = { 0, 0, 1, 0 };
        static const enum CkTypeKind ATYS[3] = { CK_TY_STRUCT, CK_TY_SLICE, CK_TY_PRIM };
        for (size_t di = 0; di < sizeof DESCS / sizeof *DESCS; ++di) {
            for (size_t ai = 0; ai < 3; ++ai) {
                const uint8_t *ef = (di % 2 == 0) ? EFF1 : EFF0;
                const size_t param_i = (di % 2 == 0) ? 1U : 3U;
                REQUIRE(fprintf(q, "C %u %u %u %u 2 %zu %u %zu 4 %u %u %u %u\n",
                                DESCS[di].has_callee_type ? 1U : 0U, (unsigned)DESCS[di].callee_type_kind,
                                DESCS[di].has_inner_type ? 1U : 0U, (unsigned)DESCS[di].inner_type_kind,
                                param_i, (unsigned)ATYS[ai], ai, ef[0], ef[1], ef[2], ef[3]) > 0);
                const struct CkCallPlan p = ck_call_plan(DESCS[di]);
                const bool cp = ck_call_param(DESCS[di], 2U, param_i);
                const bool ch = ck_call_holds_arg(ATYS[ai], ai, 4U, (sc_slice_c_uint8_t){ ef, 4U });
                REQUIRE(fprintf(a, "%u %u %u %u\n",
                                p.has_signature ? 1U : 0U, p.through_pointer ? 1U : 0U,
                                cp ? 1U : 0U, ch ? 1U : 0U) > 0);
                ++queries;
            }
        }
    }

    /* X queries: ck_extent_check */
    {
        static const struct CkExtentArgDesc ARGS[3] = {
            { CK_EXPR_UNARY, CK_TOK_AMP, true, CK_EXPR_INDEX, true, CK_TY_SLICE, true, CK_TY_PRIM, CK_PRIM_U8 },
            { CK_EXPR_UNARY, CK_TOK_AMP, true, CK_EXPR_INDEX, true, CK_TY_SLICE, true, CK_TY_PRIM, CK_PRIM_CHAR },
            { CK_EXPR_UNARY, CK_TOK_AMP, true, CK_EXPR_INDEX, true, CK_TY_SLICE, true, CK_TY_PRIM, CK_PRIM_I32 },
        };
        const struct { int8_t p0, p1, len; size_t ac; } CASES[] = {
            { 0, 1, 2, 3 }, { 0, 2, 1, 3 }, { 0, -1, 1, 2 }, { 0, 1, -1, 3 }, { 0, 4, 2, 3 },
        };
        for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) {
            REQUIRE(fprintf(q, "X %d %d %d %zu", (int)CASES[i].p0, (int)CASES[i].p1, (int)CASES[i].len, CASES[i].ac) > 0);
            for (size_t j = 0; j < CASES[i].ac; ++j) {
                REQUIRE(fprintf(q, " %u %u %u %u %u %u %u %u %u",
                                (unsigned)ARGS[j].expr_kind, (unsigned)ARGS[j].unary_op,
                                ARGS[j].has_operand ? 1U : 0U, (unsigned)ARGS[j].operand_kind,
                                ARGS[j].has_base_type ? 1U : 0U, (unsigned)ARGS[j].base_type_kind,
                                ARGS[j].has_elem_type ? 1U : 0U, (unsigned)ARGS[j].elem_type_kind,
                                (unsigned)ARGS[j].elem_prim) > 0);
            }
            REQUIRE(fprintf(q, "\n") > 0);
            const struct CkExtentPlan ep = ck_extent_check(
                CASES[i].p0, CASES[i].p1, CASES[i].len, CASES[i].ac,
                (sc_slice_c_struct_CkExtentArgDesc){ ARGS, CASES[i].ac });
            REQUIRE(fprintf(a, "%d %u", (int)ep.length_arg, (unsigned)ep.buffer_count) > 0);
            for (size_t j = 0; j < ep.buffer_count; ++j) {
                REQUIRE(fprintf(a, " %zu %u", ep.buffers[j].arg, ep.buffers[j].has_byte_index ? 1U : 0U) > 0);
            }
            REQUIRE(fprintf(a, "\n") > 0);
            ++queries;
        }
    }

    /* B queries: ck_byte_call_plan */
    {
        const struct CkExtentBufferPlan B_BOTH[2] = { { 0, true }, { 1, true } };
        const struct CkExtentBufferPlan B_ONE[2] = { { 0, false }, { 1, true } };
        const struct CkExtentBufferPlan B_NONE[2] = { { 0, false }, { 1, false } };
        const struct { bool has_ec; int8_t len; size_t ac, bc; const struct CkExtentBufferPlan *b; } CASES[] = {
            { false, 2, 3, 0, B_NONE },
            { true, 2, 4, 2, B_BOTH },
            { true, 2, 3, 2, B_NONE },
            { true, 2, 3, 2, B_ONE },
            { true, 2, 3, 2, B_BOTH },
            { true, 1, 2, 1, B_BOTH },
        };
        for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) {
            REQUIRE(fprintf(q, "B %u %d %zu %zu", CASES[i].has_ec ? 1U : 0U, (int)CASES[i].len, CASES[i].ac, CASES[i].bc) > 0);
            for (size_t j = 0; j < CASES[i].bc; ++j) {
                REQUIRE(fprintf(q, " %zu %u", CASES[i].b[j].arg, CASES[i].b[j].has_byte_index ? 1U : 0U) > 0);
            }
            REQUIRE(fprintf(q, "\n") > 0);
            const struct CkByteCallPlan bp = ck_byte_call_plan(
                CASES[i].has_ec, CASES[i].len, CASES[i].ac, CASES[i].bc,
                (sc_slice_c_struct_CkExtentBufferPlan){ CASES[i].b, CASES[i].bc });
            REQUIRE(fprintf(a, "%zu %zu %" PRIu32 " %" PRIu32 " %" PRIu32,
                            bp.step_count, bp.length_arg,
                            bp.index_bufs[0], bp.index_bufs[1], bp.index_bufs[2]) > 0);
            for (size_t j = 0; j < bp.step_count; ++j) {
                REQUIRE(fprintf(a, " %zu %" PRIu32 " %u",
                                bp.steps[j].arg, bp.steps[j].index_buf, bp.steps[j].check_extent ? 1U : 0U) > 0);
            }
            REQUIRE(fprintf(a, "\n") > 0);
            ++queries;
        }
    }

    /* R & N queries: arithmetic check/base_op/traps/plan/incdec/negate */
    {
        static const ScCType TYPES[] = {
            { SC_C_INT, 8, false, false },
            { SC_C_INT, 8, true, false },
            { SC_C_INT, 32, false, false },
            { SC_C_INT, 32, true, false },
            { SC_C_INT, 64, false, false },
            { SC_C_INT, 64, true, false },
            { SC_C_INT, 17, false, true },
            { SC_C_INT, 64, false, true },
            { SC_C_BOOL, 8, true, false },
            { SC_C_FLOAT, 64, false, false },
            { SC_C_OTHER, 64, true, false },
        };
        static const ScTokKind ROPS[] = {
            SC_TOK_PLUS, SC_TOK_MINUS_EQ, SC_TOK_STAR, SC_TOK_SLASH, SC_TOK_PERCENT_EQ,
            SC_TOK_LSHIFT, SC_TOK_RSHIFT_EQ, SC_TOK_AMP_EQ, SC_TOK_EQ,
        };
        for (size_t oi = 0; oi < sizeof ROPS / sizeof *ROPS; ++oi) {
            for (size_t li = 0; li < sizeof TYPES / sizeof *TYPES; ++li) {
                const ScCType lhs = TYPES[li];
                const ScCType rhs = TYPES[(li * 3 + oi) % (sizeof TYPES / sizeof *TYPES)];
                const struct CkScalar l = to_ck_scalar(lhs);
                const struct CkScalar r = to_ck_scalar(rhs);
                const struct CkScalar pl = to_ck_scalar(sc_ctype_promote(lhs));
                const struct CkScalar cm = to_ck_scalar(sc_ctype_common(lhs, rhs));
                const bool trap = ((oi + li) % 2U) == 0U;
                REQUIRE(fprintf(q, "R %u", (unsigned)ROPS[oi]) > 0);
                write_scalar(q, l); write_scalar(q, r); write_scalar(q, pl); write_scalar(q, cm);
                REQUIRE(fprintf(q, " %u\n", trap ? 1U : 0U) > 0);
                REQUIRE(fprintf(a, "%u %u %u ",
                                (unsigned)ck_arith_check((enum CkTokKind)ROPS[oi]),
                                (unsigned)ck_arith_base_op((enum CkTokKind)ROPS[oi]),
                                ck_arith_traps(l, trap) ? 1U : 0U) > 0);
                write_arith_plan_ans(a, ck_arith_plan((enum CkTokKind)ROPS[oi], l, r, pl, cm, trap));
                REQUIRE(fprintf(a, "\n") > 0);
                ++queries;
            }
        }
        static constexpr ScCType C_INT = { SC_C_INT, 32, false, false };
        for (size_t i = 0; i < sizeof TYPES / sizeof *TYPES; ++i) {
            const ScCType op = TYPES[i];
            const ScCType pop = sc_ctype_promote(op);
            const struct CkScalar so = to_ck_scalar(op);
            const struct CkScalar sp = to_ck_scalar(pop);
            const struct CkScalar ci = to_ck_scalar(sc_ctype_common(op, C_INT));
            const struct CkScalar cs = to_ck_scalar(sc_ctype_common(pop, pop));
            for (unsigned trap = 0; trap < 2; ++trap) {
                const enum CkTokKind tok = trap ? CK_TOK_PLUSPLUS : CK_TOK_MINUSMINUS;
                REQUIRE(fprintf(q, "N %u", (unsigned)tok) > 0);
                write_scalar(q, so); write_scalar(q, sp); write_scalar(q, ci); write_scalar(q, cs);
                REQUIRE(fprintf(q, " %u\n", trap) > 0);
                write_arith_plan_ans(a, ck_arith_plan_incdec(tok, so, sp, ci, trap != 0U));
                REQUIRE(fprintf(a, " ") > 0);
                write_arith_plan_ans(a, ck_arith_plan_negate(sp, cs, trap != 0U));
                REQUIRE(fprintf(a, "\n") > 0);
                ++queries;
            }
        }
    }

    return queries;
}

void selfhost_checks_cases(FILE *queries, FILE *answers, ChecksCounts *out) {
    static const ChecksApi ORACLE = {
        .subslice_capture_first = stage0_subslice_capture_first,
        .index_plan = stage0_index_plan,
        .has_effects = stage0_has_effects,
        .assign_target_first = stage0_assign_target_first,
        .assign_value_first = stage0_assign_value_first,
        .call_plan = stage0_call_plan,
        .call_param = stage0_call_param,
        .call_holds_arg = stage0_call_holds_arg,
        .extent_check = stage0_extent_check,
        .byte_call_plan = stage0_byte_call_plan,
        .arith_check = stage0_arith_check,
        .arith_base_op = stage0_arith_base_op,
        .arith_plan = stage0_arith_plan,
        .arith_plan_incdec = stage0_arith_plan_incdec,
        .arith_plan_negate = stage0_arith_plan_negate,
        .arith_traps = stage0_arith_traps,
    };
    static const ChecksApi SHIPPED = {
        .subslice_capture_first = sc_subslice_capture_first,
        .index_plan = sc_index_plan,
        .has_effects = sc_has_effects,
        .assign_target_first = sc_assign_target_first,
        .assign_value_first = sc_assign_value_first,
        .call_plan = sc_call_plan,
        .call_param = sc_call_param,
        .call_holds_arg = sc_call_holds_arg,
        .extent_check = sc_extent_check,
        .byte_call_plan = sc_byte_call_plan,
        .arith_check = sc_arith_check,
        .arith_base_op = sc_arith_base_op,
        .arith_plan = sc_arith_plan,
        .arith_plan_incdec = sc_arith_plan_incdec,
        .arith_plan_negate = sc_arith_plan_negate,
        .arith_traps = sc_arith_traps,
    };

    size_t total = 0;
    const size_t mismatches = compare_all(&ORACLE, &SHIPPED, &total);
    REQUIRE(mismatches == 0);

    const size_t faults = run_planted_faults(&ORACLE, &SHIPPED);
    REQUIRE(faults >= 10);

    const size_t emitted = emit_harness_cases(queries, answers);
    REQUIRE(emitted > 0);

    *out = (ChecksCounts){
        .targets = SELFHOST_TARGET_COUNT,
        .families = 6U,
        .comparisons = total,
        .faults = faults,
        .queries = emitted,
    };
}

/* See selfhost_ast_query.h. */

#include "selfhost_ast_query.h"
#include "ast_query_sc.h"
#include "sema/ast_query.h"
#include "sema/type.h"
#include "test_process.h"

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Forward declarations for Stage 0's src/sema/ast_query.c twin. */
ScSymId stage0_call_target(const ScExpr *call);
ScBuiltinId stage0_call_builtin(const ScExpr *call);
size_t stage0_operand_count(const ScExpr *e);
ScExpr *stage0_operand(const ScExpr *e, size_t i);
bool stage0_next_part(ScStmtParts *parts, ScStmtPart *part);

#define sc_call_target stage0_call_target
#define sc_call_builtin stage0_call_builtin
#define sc_operand_count stage0_operand_count
#define sc_operand stage0_operand
#define sc_next_part stage0_next_part
#include "sema/ast_query.c"
#undef sc_call_target
#undef sc_call_builtin
#undef sc_operand_count
#undef sc_operand
#undef sc_next_part

static constexpr uint32_t TEST_AQ_NONE = 4294967295U;

typedef struct AstQueryApi {
    ScSymId (*call_target)(const ScExpr *call);
    ScBuiltinId (*call_builtin)(const ScExpr *call);
    size_t (*operand_count)(const ScExpr *e);
    ScExpr *(*operand)(const ScExpr *e, size_t i);
    bool (*next_part)(ScStmtParts *parts, ScStmtPart *part);
} AstQueryApi;

static void init_expr(ScExpr *o, ScExprKind kind) {
    memset(o, 0, sizeof *o);
    o->kind = kind;
}

static void init_stmt(ScStmt *o, ScStmtKind kind) {
    memset(o, 0, sizeof *o);
    o->kind = kind;
}

static void init_type(ScType *o, ScTypeKind kind) {
    memset(o, 0, sizeof *o);
    o->kind = kind;
}

static size_t compare_expr(const AstQueryApi *a, const AstQueryApi *b, const ScExpr *e, size_t *total) {
    size_t failed = 0;
    const size_t ca = a->operand_count(e);
    const size_t cb = b->operand_count(e);
    ++*total;
    if (ca != cb) {
        ++failed;
        return failed;
    }
    for (size_t i = 0; i < ca; ++i) {
        const ScExpr *oa = a->operand(e, i);
        const ScExpr *ob = b->operand(e, i);
        ++*total;
        if (oa != ob) ++failed;
    }
    return failed;
}

static size_t compare_stmt(const AstQueryApi *a, const AstQueryApi *b, const ScStmt *s, size_t *total) {
    size_t failed = 0;
    ScStmtParts pa = { .stmt = s };
    ScStmtParts pb = { .stmt = s };
    for (size_t step = 0; step < 512; ++step) {
        ScStmtPart ra = {}, rb = {};
        const bool ha = a->next_part(&pa, &ra);
        const bool hb = b->next_part(&pb, &rb);
        ++*total;
        if (ha != hb || pa.next != pb.next || pa.next_case != pb.next_case) {
            ++failed;
            return failed;
        }
        if (!ha) {
            /* One more call past end must remain false with forward progress. */
            const bool ha2 = a->next_part(&pa, &ra);
            const bool hb2 = b->next_part(&pb, &rb);
            ++*total;
            if (ha2 || hb2 || pa.next != pb.next || pa.next_case != pb.next_case) ++failed;
            return failed;
        }
        ++*total;
        if (ra.expr != rb.expr || ra.stmt != rb.stmt) ++failed;
    }
    /* Should never fail to terminate. */
    ++failed;
    return failed;
}

static size_t compare_call(const AstQueryApi *a, const AstQueryApi *b, const ScExpr *call, size_t *total) {
    size_t failed = 0;
    const ScSymId ta = a->call_target(call);
    const ScSymId tb = b->call_target(call);
    ++*total;
    if (ta != tb) ++failed;
    const ScBuiltinId ba = a->call_builtin(call);
    const ScBuiltinId bb = b->call_builtin(call);
    ++*total;
    if (ba != bb) ++failed;
    return failed;
}

static size_t compare_all(const AstQueryApi *a, const AstQueryApi *b, size_t *total) {
    size_t failed = 0;

    /* Shared leaf expressions and statements for pointer-identity checks. */
    ScExpr leaves[20];
    for (size_t i = 0; i < 20; ++i) {
        init_expr(&leaves[i], SC_EXPR_INT);
        leaves[i].int_lit.val = (uint64_t)(i + 1);
    }
    ScStmt leaf_stmts[240];
    for (size_t i = 0; i < 240; ++i) {
        init_stmt(&leaf_stmts[i], SC_STMT_BREAK);
    }

    /* ==== Family 1: All 23 ScExprKind values for operand_count and operand ==== */
    {
        static const ScExprKind ZERO_KINDS[] = {
            SC_EXPR_INT, SC_EXPR_FLOAT, SC_EXPR_BOOL, SC_EXPR_CHAR, SC_EXPR_STR,
            SC_EXPR_NULLPTR, SC_EXPR_IDENT, SC_EXPR_TYPE_QUERY, SC_EXPR_SIZEOF_EXPR,
            SC_EXPR_ARENA_ALLOC, SC_EXPR_GENERIC,
        };
        for (size_t k = 0; k < sizeof ZERO_KINDS / sizeof *ZERO_KINDS; ++k) {
            ScExpr e;
            init_expr(&e, ZERO_KINDS[k]);
            if (ZERO_KINDS[k] == SC_EXPR_SIZEOF_EXPR) {
                e.sizeof_expr.expr = &leaves[0];
                failed += compare_expr(a, b, &e, total);
                e.sizeof_expr.expr = nullptr;
            } else if (ZERO_KINDS[k] == SC_EXPR_GENERIC) {
                ScGenericAssociation assocs[2] = {
                    { .expr = &leaves[1] },
                    { .expr = &leaves[2] },
                };
                e.generic.control = &leaves[0];
                e.generic.associations = assocs;
                e.generic.count = 2;
                failed += compare_expr(a, b, &e, total);
                e.generic.count = 0;
                e.generic.associations = nullptr;
            }
            failed += compare_expr(a, b, &e, total);
        }

        /* 1-operand kinds */
        {
            ScExpr e;
            for (unsigned present = 0; present < 2; ++present) {
                ScExpr *child = present ? &leaves[0] : nullptr;
                init_expr(&e, SC_EXPR_UNARY); e.unary.operand = child; failed += compare_expr(a, b, &e, total);
                init_expr(&e, SC_EXPR_MEMBER); e.member.base = child; failed += compare_expr(a, b, &e, total);
                init_expr(&e, SC_EXPR_TAKE); e.take.place = child; failed += compare_expr(a, b, &e, total);
                init_expr(&e, SC_EXPR_CAST); e.cast.expr = child; failed += compare_expr(a, b, &e, total);
                init_expr(&e, SC_EXPR_BIT_CAST); e.cast.expr = child; failed += compare_expr(a, b, &e, total);
                init_expr(&e, SC_EXPR_DROP_FREE); e.drop_free.place = child; failed += compare_expr(a, b, &e, total);
            }
        }

        /* 2-operand kinds */
        {
            ScExpr e;
            for (unsigned mask = 0; mask < 4; ++mask) {
                ScExpr *p0 = (mask & 1U) ? &leaves[0] : nullptr;
                ScExpr *p1 = (mask & 2U) ? &leaves[1] : nullptr;
                init_expr(&e, SC_EXPR_BINARY); e.binary.lhs = p0; e.binary.rhs = p1; failed += compare_expr(a, b, &e, total);
                init_expr(&e, SC_EXPR_INDEX); e.index.base = p0; e.index.index = p1; failed += compare_expr(a, b, &e, total);
            }
        }

        /* 3-operand kinds: TERNARY and SUBSLICE (all 8 presence masks for base/lo/hi) */
        {
            ScExpr e;
            for (unsigned mask = 0; mask < 8; ++mask) {
                ScExpr *p0 = (mask & 1U) ? &leaves[0] : nullptr;
                ScExpr *p1 = (mask & 2U) ? &leaves[1] : nullptr;
                ScExpr *p2 = (mask & 4U) ? &leaves[2] : nullptr;
                init_expr(&e, SC_EXPR_TERNARY);
                e.ternary.cond = p0; e.ternary.then_expr = p1; e.ternary.else_expr = p2;
                failed += compare_expr(a, b, &e, total);

                init_expr(&e, SC_EXPR_SUBSLICE);
                e.subslice.base = p0; e.subslice.lo = p1; e.subslice.hi = p2;
                failed += compare_expr(a, b, &e, total);
            }
        }

        /* CALL with 0, 1, 2, 5, 16 args, with present and nullptr callee */
        {
            ScExpr *args[16];
            for (size_t i = 0; i < 16; ++i) args[i] = (i % 5 == 3) ? nullptr : &leaves[i + 1];
            static const size_t COUNTS[] = { 0, 1, 2, 5, 16 };
            for (size_t ci = 0; ci < sizeof COUNTS / sizeof *COUNTS; ++ci) {
                for (unsigned hc = 0; hc < 2; ++hc) {
                    ScExpr e;
                    init_expr(&e, SC_EXPR_CALL);
                    e.call.callee = hc ? &leaves[0] : nullptr;
                    e.call.args = COUNTS[ci] > 0 ? args : nullptr;
                    e.call.arg_count = COUNTS[ci];
                    failed += compare_expr(a, b, &e, total);
                }
            }
        }

        /* INIT_LIST with 0, 1, 3, 12 items, including nullptr item value */
        {
            ScInitItem items[12];
            memset(items, 0, sizeof items);
            for (size_t i = 0; i < 12; ++i) {
                items[i].value = (i == 2) ? nullptr : &leaves[i];
            }
            static const size_t COUNTS[] = { 0, 1, 3, 12 };
            for (size_t ci = 0; ci < sizeof COUNTS / sizeof *COUNTS; ++ci) {
                ScExpr e;
                init_expr(&e, SC_EXPR_INIT_LIST);
                e.init_list.items = COUNTS[ci] > 0 ? items : nullptr;
                e.init_list.count = COUNTS[ci];
                failed += compare_expr(a, b, &e, total);
            }
        }
    }

    /* ==== Family 2: All non-FOR/non-SWITCH ScStmtKind values (16 kinds) ==== */
    {
        static const ScStmtKind ZERO_STMTS[] = {
            SC_STMT_BREAK, SC_STMT_CONTINUE, SC_STMT_GOTO,
            SC_STMT_ARENA_RESET, SC_STMT_ARENA_FREE, SC_STMT_STATIC_ASSERT,
        };
        for (size_t k = 0; k < sizeof ZERO_STMTS / sizeof *ZERO_STMTS; ++k) {
            ScStmt s;
            init_stmt(&s, ZERO_STMTS[k]);
            if (ZERO_STMTS[k] == SC_STMT_STATIC_ASSERT) s.static_assert_s.cond = &leaves[0];
            failed += compare_stmt(a, b, &s, total);
        }

        /* BLOCK with 0, 1, 2, 8 statements including a nullptr slot */
        {
            ScStmt *b_stmts[8];
            for (size_t i = 0; i < 8; ++i) b_stmts[i] = (i == 3) ? nullptr : &leaf_stmts[i];
            static const size_t COUNTS[] = { 0, 1, 2, 8 };
            for (size_t ci = 0; ci < sizeof COUNTS / sizeof *COUNTS; ++ci) {
                ScStmt s;
                init_stmt(&s, SC_STMT_BLOCK);
                s.block.stmts = COUNTS[ci] > 0 ? b_stmts : nullptr;
                s.block.count = COUNTS[ci];
                failed += compare_stmt(a, b, &s, total);
            }
        }

        /* 1-part statements with present and nullptr child */
        for (unsigned present = 0; present < 2; ++present) {
            ScExpr *ex = present ? &leaves[0] : nullptr;
            ScStmt *st = present ? &leaf_stmts[0] : nullptr;
            ScStmt s;
            init_stmt(&s, SC_STMT_VAR); s.var.init = ex; failed += compare_stmt(a, b, &s, total);
            init_stmt(&s, SC_STMT_EXPR); s.expr.expr = ex; failed += compare_stmt(a, b, &s, total);
            init_stmt(&s, SC_STMT_RETURN); s.ret.expr = ex; failed += compare_stmt(a, b, &s, total);
            init_stmt(&s, SC_STMT_LABEL); s.label_s.stmt = st; failed += compare_stmt(a, b, &s, total);
            init_stmt(&s, SC_STMT_DEFER); s.defer_s.body = st; failed += compare_stmt(a, b, &s, total);
            init_stmt(&s, SC_STMT_ARENA); s.arena_s.body = st; failed += compare_stmt(a, b, &s, total);
        }

        /* IF: all 8 combinations */
        for (unsigned mask = 0; mask < 8; ++mask) {
            ScStmt s;
            init_stmt(&s, SC_STMT_IF);
            s.if_s.cond = (mask & 1U) ? &leaves[0] : nullptr;
            s.if_s.then_br = (mask & 2U) ? &leaf_stmts[0] : nullptr;
            s.if_s.else_br = (mask & 4U) ? &leaf_stmts[1] : nullptr;
            failed += compare_stmt(a, b, &s, total);
        }

        /* WHILE and DO_WHILE: all 4 combinations, verifying cond before body */
        for (unsigned is_do = 0; is_do < 2; ++is_do) {
            for (unsigned mask = 0; mask < 4; ++mask) {
                ScStmt s;
                init_stmt(&s, is_do ? SC_STMT_DO_WHILE : SC_STMT_WHILE);
                s.while_s.cond = (mask & 1U) ? &leaves[0] : nullptr;
                s.while_s.body = (mask & 2U) ? &leaf_stmts[0] : nullptr;
                failed += compare_stmt(a, b, &s, total);
            }
        }
    }

    /* ==== Family 3: FOR across all 16 present/absent combinations including for(;;) ==== */
    {
        for (unsigned mask = 0; mask < 16; ++mask) {
            ScStmt s;
            init_stmt(&s, SC_STMT_FOR);
            s.for_s.init = (mask & 1U) ? &leaf_stmts[0] : nullptr;
            s.for_s.cond = (mask & 2U) ? &leaves[0] : nullptr;
            s.for_s.step = (mask & 4U) ? &leaves[1] : nullptr;
            s.for_s.body = (mask & 8U) ? &leaf_stmts[1] : nullptr;
            failed += compare_stmt(a, b, &s, total);
        }
    }

    /* ==== Family 4: SWITCH empty-case skipping + >64-case heap fallback ==== */
    {
        ScStmt *stmt_ptrs[240];
        for (size_t i = 0; i < 240; ++i) stmt_ptrs[i] = &leaf_stmts[i];

        /* Subcases with 0 cases, all-empty, leading/middle/trailing empty cases */
        static const struct { size_t n; size_t lens[7]; } PATTERNS[] = {
            { 0, {} },
            { 1, { 0 } },
            { 3, { 0, 0, 0 } },
            { 3, { 0, 0, 2 } },
            { 4, { 1, 0, 0, 2 } },
            { 3, { 2, 0, 0 } },
            { 7, { 0, 1, 0, 2, 0, 3, 0 } },
            { 2, { 3, 2 } },
        };
        for (size_t p = 0; p < sizeof PATTERNS / sizeof *PATTERNS; ++p) {
            ScSwitchCase cases[7];
            memset(cases, 0, sizeof cases);
            size_t cursor = 0;
            for (size_t c = 0; c < PATTERNS[p].n; ++c) {
                cases[c].stmt_count = PATTERNS[p].lens[c];
                cases[c].stmts = PATTERNS[p].lens[c] > 0 ? &stmt_ptrs[cursor] : nullptr;
                cursor += PATTERNS[p].lens[c];
            }
            for (unsigned has_cond = 0; has_cond < 2; ++has_cond) {
                ScStmt s;
                init_stmt(&s, SC_STMT_SWITCH);
                s.switch_s.cond = has_cond ? &leaves[0] : nullptr;
                s.switch_s.cases = PATTERNS[p].n > 0 ? cases : nullptr;
                s.switch_s.case_count = PATTERNS[p].n;
                failed += compare_stmt(a, b, &s, total);
            }
        }

        /* Heap fallback: 80 cases (> AQ_STACK_CASES = 64) with leading, middle, and trailing empty cases */
        {
            ScSwitchCase cases80[80];
            memset(cases80, 0, sizeof cases80);
            size_t cursor = 0;
            for (size_t c = 0; c < 80; ++c) {
                size_t cnt = 0;
                if (c == 0 || c == 1 || c == 39 || c == 40 || c == 78 || c == 79) {
                    cnt = 0;
                } else if (c % 3 == 0) {
                    cnt = 0;
                } else if (c % 5 == 0) {
                    cnt = 3;
                } else if (c % 2 == 0) {
                    cnt = 2;
                } else {
                    cnt = 1;
                }
                cases80[c].stmt_count = cnt;
                cases80[c].stmts = cnt > 0 ? &stmt_ptrs[cursor] : nullptr;
                cursor += cnt;
                REQUIRE(cursor <= 240);
            }
            ScStmt s;
            init_stmt(&s, SC_STMT_SWITCH);
            s.switch_s.cond = &leaves[3];
            s.switch_s.cases = cases80;
            s.switch_s.case_count = 80;
            failed += compare_stmt(a, b, &s, total);
        }
    }

    /* ==== Family 5: sc_call_target and sc_call_builtin ==== */
    {
        /* Every built-in row in SC_BUILTINS[] */
        for (size_t bi = 0; bi < SC_BUILTIN_COUNT; ++bi) {
            ScType fn_ty;
            init_type(&fn_ty, SC_TY_FUNC);
            fn_ty.func.builtin = &SC_BUILTINS[bi];

            ScExpr callee, call;
            init_expr(&callee, SC_EXPR_IDENT);
            callee.ident = (ScSymId)(100U + bi);
            callee.ty = &fn_ty;
            init_expr(&call, SC_EXPR_CALL);
            call.call.callee = &callee;
            failed += compare_call(a, b, &call, total);

            /* Same ident, but SC_SYM_NONE -> must reject as SC_SYM_NONE / SC_BI_NONE */
            callee.ident = SC_SYM_NONE;
            failed += compare_call(a, b, &call, total);

            /* Function pointer to built-in func type -> indirect call -> SC_SYM_NONE / SC_BI_NONE */
            ScType ptr_ty;
            init_type(&ptr_ty, SC_TY_PTR);
            ptr_ty.ptr.inner = &fn_ty;
            callee.ident = (ScSymId)(200U + bi);
            callee.ty = &ptr_ty;
            failed += compare_call(a, b, &call, total);
        }

        /* User-shadowed built-in (direct func type with builtin == nullptr) */
        {
            ScType fn_ty;
            init_type(&fn_ty, SC_TY_FUNC);
            fn_ty.func.builtin = nullptr;

            ScExpr callee, call;
            init_expr(&callee, SC_EXPR_IDENT);
            callee.ident = 42U;
            callee.ty = &fn_ty;
            init_expr(&call, SC_EXPR_CALL);
            call.call.callee = &callee;
            failed += compare_call(a, b, &call, total);
        }

        /* nullptr callee->ty and non-func callee->ty kinds */
        {
            static const ScTypeKind NON_FUNC_TYS[] = {
                SC_TY_ERROR, SC_TY_PRIM, SC_TY_STRUCT, SC_TY_ENUM,
                SC_TY_PTR, SC_TY_ARRAY, SC_TY_SLICE, SC_TY_BITINT, SC_TY_NULLPTR,
            };
            ScExpr callee, call;
            init_expr(&callee, SC_EXPR_IDENT);
            callee.ident = 77U;
            callee.ty = nullptr;
            init_expr(&call, SC_EXPR_CALL);
            call.call.callee = &callee;
            failed += compare_call(a, b, &call, total);

            for (size_t ti = 0; ti < sizeof NON_FUNC_TYS / sizeof *NON_FUNC_TYS; ++ti) {
                ScType ty;
                init_type(&ty, NON_FUNC_TYS[ti]);
                callee.ty = &ty;
                failed += compare_call(a, b, &call, total);
            }
        }

        /* Non-ident callee expressions (member, unary deref, index, nested call) */
        {
            static const ScExprKind NON_IDENT[] = {
                SC_EXPR_MEMBER, SC_EXPR_UNARY, SC_EXPR_INDEX, SC_EXPR_CALL, SC_EXPR_TERNARY, SC_EXPR_INT,
            };
            ScType fn_ty;
            init_type(&fn_ty, SC_TY_FUNC);
            fn_ty.func.builtin = &SC_BUILTINS[0];
            for (size_t ki = 0; ki < sizeof NON_IDENT / sizeof *NON_IDENT; ++ki) {
                ScExpr callee, call;
                init_expr(&callee, NON_IDENT[ki]);
                callee.ty = &fn_ty;
                init_expr(&call, SC_EXPR_CALL);
                call.call.callee = &callee;
                failed += compare_call(a, b, &call, total);
            }
        }
    }

    return failed;
}

/* Direct shipped-host and ast_query_sc.h boundary checks (nullptr, OOB indices, non-call exprs). */
static void check_shipped_boundaries(size_t *total) {
    /* Nullptr expression / statement / parts safety */
    REQUIRE(sc_operand_count(nullptr) == 0U);
    REQUIRE(sc_operand(nullptr, 0U) == nullptr);
    REQUIRE(sc_operand(nullptr, 99U) == nullptr);
    REQUIRE(sc_call_builtin(nullptr) == SC_BI_NONE);
    *total += 4;

    ScExpr non_call;
    init_expr(&non_call, SC_EXPR_INT);
    REQUIRE(sc_call_builtin(&non_call) == SC_BI_NONE);
    ScExpr null_callee;
    init_expr(&null_callee, SC_EXPR_CALL);
    null_callee.call.callee = nullptr;
    REQUIRE(sc_call_builtin(&null_callee) == SC_BI_NONE);
    *total += 2;

    ScStmtPart part = {};
    ScStmtParts null_parts = { .stmt = nullptr };
    REQUIRE(!sc_next_part(nullptr, &part));
    REQUIRE(!sc_next_part(&null_parts, nullptr));
    REQUIRE(!sc_next_part(&null_parts, &part));
    *total += 3;

    /* Out-of-bounds indices across all 23 ScExprKind values return nullptr safely. */
    ScExpr leaf;
    init_expr(&leaf, SC_EXPR_INT);
    ScExpr *args[2] = { &leaf, &leaf };
    ScInitItem items[2] = { { .value = &leaf }, { .value = &leaf } };
    for (unsigned k = 0; k <= (unsigned)SC_EXPR_GENERIC; ++k) {
        ScExpr e;
        init_expr(&e, (ScExprKind)k);
        if (k == SC_EXPR_UNARY) e.unary.operand = &leaf;
        else if (k == SC_EXPR_MEMBER) e.member.base = &leaf;
        else if (k == SC_EXPR_TAKE) e.take.place = &leaf;
        else if (k == SC_EXPR_CAST || k == SC_EXPR_BIT_CAST) e.cast.expr = &leaf;
        else if (k == SC_EXPR_DROP_FREE) e.drop_free.place = &leaf;
        else if (k == SC_EXPR_BINARY) { e.binary.lhs = &leaf; e.binary.rhs = &leaf; }
        else if (k == SC_EXPR_INDEX) { e.index.base = &leaf; e.index.index = &leaf; }
        else if (k == SC_EXPR_TERNARY) { e.ternary.cond = &leaf; e.ternary.then_expr = &leaf; e.ternary.else_expr = &leaf; }
        else if (k == SC_EXPR_SUBSLICE) { e.subslice.base = &leaf; e.subslice.lo = &leaf; e.subslice.hi = &leaf; }
        else if (k == SC_EXPR_CALL) { e.call.callee = &leaf; e.call.args = args; e.call.arg_count = 2; }
        else if (k == SC_EXPR_INIT_LIST) { e.init_list.items = items; e.init_list.count = 2; }

        const size_t n = sc_operand_count(&e);
        REQUIRE(sc_operand(&e, n) == nullptr);
        REQUIRE(sc_operand(&e, n + 1U) == nullptr);
        REQUIRE(sc_operand(&e, (size_t)0U - (size_t)1U) == nullptr);
        *total += 3;
    }

    /* Direct ast_query_sc.h pure API edge checks */
    {
        const struct AqCallDesc bad_bi = {
            .has_call = true, .call_kind = AQ_EXPR_CALL,
            .has_callee = true, .callee_kind = AQ_EXPR_IDENT,
            .has_callee_type = true, .callee_type_kind = AQ_TY_FUNC,
            .callee_ident = 12U, .has_builtin = true, .builtin_id = 99U,
        };
        REQUIRE(aq_call_target_sym(bad_bi) == 12U);
        REQUIRE(aq_call_builtin_id(bad_bi) == (uint8_t)SC_BI_NONE);

        const struct AqStmtDesc absent = { .kind = AQ_STMT_IF, .present = false };
        const uint32_t dummy[1] = { 0U };
        const struct AqPartStep s = aq_next_part(absent, (sc_slice_c_uint32_t){ dummy, 0U }, (struct AqPartCursor){ 0U, 0U });
        REQUIRE(!s.has_part && s.slot == AQ_PART_NONE && s.case_idx == TEST_AQ_NONE && s.next_cursor.next == 0U);
        *total += 3;
    }
}

/* ---- 10 Planted-fault detectors ---- */

static size_t fault_call_operand_count(const ScExpr *e) {
    if (e->kind == SC_EXPR_CALL) return e->call.arg_count; /* drops callee */
    return sc_operand_count(e);
}

static ScExpr *fault_ternary_slot_swap(const ScExpr *e, size_t i) {
    if (e->kind == SC_EXPR_TERNARY && i == 1) return e->ternary.else_expr;
    return sc_operand(e, i);
}

static bool fault_do_while_order(ScStmtParts *parts, ScStmtPart *part) {
    if (parts->stmt->kind == SC_STMT_DO_WHILE) {
        size_t i = parts->next++;
        *part = (ScStmtPart){};
        if (i == 0) { part->stmt = parts->stmt->while_s.body; return true; }
        if (i == 1) { part->expr = parts->stmt->while_s.cond; return true; }
        return false;
    }
    return sc_next_part(parts, part);
}

static bool fault_empty_for_skips(ScStmtParts *parts, ScStmtPart *part) {
    if (parts->stmt->kind == SC_STMT_FOR) {
        while (sc_next_part(parts, part)) {
            if (part->expr != nullptr || part->stmt != nullptr) return true;
        }
        return false;
    }
    return sc_next_part(parts, part);
}

static bool fault_switch_stops_on_empty_case(ScStmtParts *parts, ScStmtPart *part) {
    if (parts->stmt->kind == SC_STMT_SWITCH && parts->next > 0 &&
        parts->next_case < parts->stmt->switch_s.case_count &&
        parts->stmt->switch_s.cases[parts->next_case].stmt_count == 0) {
        parts->next++;
        *part = (ScStmtPart){};
        return false;
    }
    return sc_next_part(parts, part);
}

static size_t fault_sizeof_evaluates_operand(const ScExpr *e) {
    if (e->kind == SC_EXPR_SIZEOF_EXPR) return 1U;
    return sc_operand_count(e);
}

static size_t fault_generic_evaluates_assocs(const ScExpr *e) {
    if (e->kind == SC_EXPR_GENERIC) return e->generic.count;
    return sc_operand_count(e);
}

static ScBuiltinId fault_shadowed_builtin(const ScExpr *call) {
    if (sc_call_target(call) != SC_SYM_NONE && call->call.callee->ty->func.builtin == nullptr) {
        return SC_BI_PRINT;
    }
    return sc_call_builtin(call);
}

static ScSymId fault_fnptr_direct_target(const ScExpr *call) {
    const ScExpr *callee = call->call.callee;
    if (callee->kind == SC_EXPR_IDENT && callee->ty != nullptr && callee->ty->kind == SC_TY_PTR) {
        return callee->ident;
    }
    return sc_call_target(call);
}

static size_t fault_subslice_omits_null_lo(const ScExpr *e) {
    if (e->kind == SC_EXPR_SUBSLICE && e->subslice.lo == nullptr) return 2U;
    return sc_operand_count(e);
}

static size_t run_planted_faults(const AstQueryApi *oracle, const AstQueryApi *shipped) {
    static const unsigned FAULT_COUNT = 10U;
    size_t detected = 0;
    for (unsigned f = 0; f < FAULT_COUNT; ++f) {
        AstQueryApi broken = *shipped;
        switch (f) {
            case 0: broken.operand_count = fault_call_operand_count; break;
            case 1: broken.operand = fault_ternary_slot_swap; break;
            case 2: broken.next_part = fault_do_while_order; break;
            case 3: broken.next_part = fault_empty_for_skips; break;
            case 4: broken.next_part = fault_switch_stops_on_empty_case; break;
            case 5: broken.operand_count = fault_sizeof_evaluates_operand; break;
            case 6: broken.operand_count = fault_generic_evaluates_assocs; break;
            case 7: broken.call_builtin = fault_shadowed_builtin; break;
            case 8: broken.call_target = fault_fnptr_direct_target; break;
            case 9: broken.operand_count = fault_subslice_omits_null_lo; break;
        }
        size_t ignored = 0;
        const size_t mismatches = compare_all(oracle, &broken, &ignored);
        REQUIRE(mismatches > 0);
        ++detected;
    }
    return detected;
}

/* ---- Harness query generator ---- */

static void emit_call_q(FILE *q, FILE *a, struct AqCallDesc d, size_t *queries) {
    REQUIRE(fprintf(q, "C %u %u %u %u %u %u %" PRIu32 " %u %u\n",
                    d.has_call ? 1U : 0U, (unsigned)d.call_kind,
                    d.has_callee ? 1U : 0U, (unsigned)d.callee_kind,
                    d.has_callee_type ? 1U : 0U, (unsigned)d.callee_type_kind,
                    d.callee_ident, d.has_builtin ? 1U : 0U, (unsigned)d.builtin_id) > 0);
    REQUIRE(fprintf(a, "%" PRIu32 " %u\n", aq_call_target_sym(d), (unsigned)aq_call_builtin_id(d)) > 0);
    ++*queries;
}

static void emit_op_q(FILE *q, FILE *a, struct AqExprDesc d, size_t idx, size_t *queries) {
    REQUIRE(fprintf(q, "O %u %u %u %u %u %zu %zu\n",
                    (unsigned)d.kind, d.present ? 1U : 0U,
                    d.has_op0 ? 1U : 0U, d.has_op1 ? 1U : 0U, d.has_op2 ? 1U : 0U,
                    d.count, idx) > 0);
    const size_t n = aq_operand_count(d);
    const enum AqOperandSlot slot = aq_operand_slot(d, idx);
    uint64_t acc = 0ULL;
    if (n <= 64U) {
        enum AqOperandSlot slots[64];
        const size_t filled = aq_fill_operand_slots(d, (sc_slice_enum_AqOperandSlot){ slots, n });
        for (size_t i = 0; i < filled; ++i) {
            acc = acc * 31ULL + (uint64_t)slots[i] + 1ULL;
        }
    }
    REQUIRE(fprintf(a, "%zu %u %" PRIu64 "\n", n, (unsigned)slot, acc) > 0);
    ++*queries;
}

static void emit_stmt_q(FILE *q, FILE *a, struct AqStmtDesc d, const uint32_t *cases, size_t case_len,
                        struct AqPartCursor cur, size_t *queries) {
    REQUIRE(fprintf(q, "S %u %u %u %u %u %u %zu %zu",
                    (unsigned)d.kind, d.present ? 1U : 0U,
                    d.has_expr0 ? 1U : 0U, d.has_expr1 ? 1U : 0U,
                    d.has_stmt0 ? 1U : 0U, d.has_stmt1 ? 1U : 0U,
                    d.count, case_len) > 0);
    for (size_t i = 0; i < case_len; ++i) REQUIRE(fprintf(q, " %" PRIu32, cases[i]) > 0);
    REQUIRE(fprintf(q, " %zu %zu\n", cur.next, cur.next_case) > 0);
    const uint32_t dummy[1] = { 0U };
    const sc_slice_c_uint32_t slice = { cases != nullptr ? cases : dummy, case_len };
    const struct AqPartStep step = aq_next_part(d, slice, cur);
    REQUIRE(fprintf(a, "%u %u %" PRIu32 " %zu %zu %zu\n",
                    step.has_part ? 1U : 0U, (unsigned)step.slot, step.case_idx,
                    step.stmt_idx, step.next_cursor.next, step.next_cursor.next_case) > 0);
    ++*queries;
}

static size_t emit_harness_cases(FILE *q, FILE *a) {
    size_t queries = 0;

    /* C queries: direct built-in, user-shadowed, fn-ptr, non-ident, null callee/ty, invalid bi_id, SYM_NONE */
    {
        const struct AqCallDesc CASES[] = {
            { .has_call = false },
            { .has_call = true, .call_kind = AQ_EXPR_INT },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = false },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = true, .callee_kind = AQ_EXPR_MEMBER,
              .has_callee_type = true, .callee_type_kind = AQ_TY_FUNC, .callee_ident = 5U, .has_builtin = true, .builtin_id = 0U },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = true, .callee_kind = AQ_EXPR_IDENT,
              .has_callee_type = false, .callee_ident = 5U },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = true, .callee_kind = AQ_EXPR_IDENT,
              .has_callee_type = true, .callee_type_kind = AQ_TY_PTR, .callee_ident = 5U, .has_builtin = true, .builtin_id = 1U },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = true, .callee_kind = AQ_EXPR_IDENT,
              .has_callee_type = true, .callee_type_kind = AQ_TY_FUNC, .callee_ident = 0U, .has_builtin = true, .builtin_id = 1U },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = true, .callee_kind = AQ_EXPR_IDENT,
              .has_callee_type = true, .callee_type_kind = AQ_TY_FUNC, .callee_ident = 17U, .has_builtin = false, .builtin_id = 3U },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = true, .callee_kind = AQ_EXPR_IDENT,
              .has_callee_type = true, .callee_type_kind = AQ_TY_FUNC, .callee_ident = 18U, .has_builtin = true, .builtin_id = 0U },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = true, .callee_kind = AQ_EXPR_IDENT,
              .has_callee_type = true, .callee_type_kind = AQ_TY_FUNC, .callee_ident = 19U, .has_builtin = true, .builtin_id = 57U },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = true, .callee_kind = AQ_EXPR_IDENT,
              .has_callee_type = true, .callee_type_kind = AQ_TY_FUNC, .callee_ident = 20U, .has_builtin = true, .builtin_id = 58U },
            { .has_call = true, .call_kind = AQ_EXPR_CALL, .has_callee = true, .callee_kind = AQ_EXPR_IDENT,
              .has_callee_type = true, .callee_type_kind = AQ_TY_FUNC, .callee_ident = 21U, .has_builtin = true, .builtin_id = 99U },
        };
        for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) emit_call_q(q, a, CASES[i], &queries);
    }

    /* O queries: all 23 AqExprKind values + absent + partial subslice + OOB indices */
    {
        emit_op_q(q, a, (struct AqExprDesc){ .kind = AQ_EXPR_UNARY, .present = false, .has_op0 = true }, 0U, &queries);
        for (unsigned k = 0; k <= (unsigned)AQ_EXPR_GENERIC; ++k) {
            const struct AqExprDesc d = {
                .kind = (enum AqExprKind)k,
                .present = true,
                .has_op0 = true,
                .has_op1 = true,
                .has_op2 = true,
                .count = (k == AQ_EXPR_CALL || k == AQ_EXPR_INIT_LIST || k == AQ_EXPR_GENERIC) ? 3U : 0U,
            };
            const size_t n = aq_operand_count(d);
            for (size_t idx = 0; idx <= n + 1U; ++idx) emit_op_q(q, a, d, idx, &queries);
        }
        /* All 8 subslice presence masks */
        for (unsigned mask = 0; mask < 8; ++mask) {
            const struct AqExprDesc d = {
                .kind = AQ_EXPR_SUBSLICE,
                .present = true,
                .has_op0 = (mask & 1U) != 0U,
                .has_op1 = (mask & 2U) != 0U,
                .has_op2 = (mask & 4U) != 0U,
            };
            for (size_t idx = 0; idx < 4U; ++idx) emit_op_q(q, a, d, idx, &queries);
        }
    }

    /* S queries: all 18 AqStmtKind values, all 16 for-masks, do-while order, multi-case switch & >64 cases */
    {
        emit_stmt_q(q, a, (struct AqStmtDesc){ .kind = AQ_STMT_IF, .present = false }, nullptr, 0U,
                    (struct AqPartCursor){ 0U, 0U }, &queries);

        for (unsigned k = 0; k <= (unsigned)AQ_STMT_STATIC_ASSERT; ++k) {
            if (k == AQ_STMT_SWITCH || k == AQ_STMT_FOR) continue;
            struct AqStmtDesc d = {
                .kind = (enum AqStmtKind)k,
                .present = true,
                .has_expr0 = true,
                .has_expr1 = true,
                .has_stmt0 = true,
                .has_stmt1 = true,
                .count = (k == AQ_STMT_BLOCK) ? 3U : 0U,
            };
            struct AqPartCursor cur = { 0U, 0U };
            for (size_t step = 0; step < 5U; ++step) {
                emit_stmt_q(q, a, d, nullptr, 0U, cur, &queries);
                const uint32_t dummy[1] = { 0U };
                const struct AqPartStep s = aq_next_part(d, (sc_slice_c_uint32_t){ dummy, 0U }, cur);
                cur = s.next_cursor;
                if (!s.has_part) break;
            }
        }

        /* All 16 FOR presence masks */
        for (unsigned mask = 0; mask < 16; ++mask) {
            const struct AqStmtDesc d = {
                .kind = AQ_STMT_FOR,
                .present = true,
                .has_stmt0 = (mask & 1U) != 0U,
                .has_expr0 = (mask & 2U) != 0U,
                .has_expr1 = (mask & 4U) != 0U,
                .has_stmt1 = (mask & 8U) != 0U,
            };
            struct AqPartCursor cur = { 0U, 0U };
            for (size_t step = 0; step < 6U; ++step) {
                emit_stmt_q(q, a, d, nullptr, 0U, cur, &queries);
                const uint32_t dummy[1] = { 0U };
                const struct AqPartStep s = aq_next_part(d, (sc_slice_c_uint32_t){ dummy, 0U }, cur);
                cur = s.next_cursor;
                if (!s.has_part) break;
            }
        }

        /* SWITCH with empty-case patterns and 72-case pattern */
        static const uint32_t SW_PAT[7] = { 0U, 1U, 0U, 2U, 0U, 3U, 0U };
        {
            const struct AqStmtDesc d = { .kind = AQ_STMT_SWITCH, .present = true, .has_expr0 = true, .count = 7U };
            struct AqPartCursor cur = { 0U, 0U };
            for (size_t step = 0; step < 12U; ++step) {
                emit_stmt_q(q, a, d, SW_PAT, 7U, cur, &queries);
                const struct AqPartStep s = aq_next_part(d, (sc_slice_c_uint32_t){ SW_PAT, 7U }, cur);
                cur = s.next_cursor;
                if (!s.has_part) break;
            }
        }
        {
            uint32_t sw72[72];
            for (size_t i = 0; i < 72U; ++i) sw72[i] = (i == 0U || i == 35U || i == 71U || i % 4U == 0U) ? 0U : 1U;
            const struct AqStmtDesc d = { .kind = AQ_STMT_SWITCH, .present = true, .has_expr0 = true, .count = 72U };
            struct AqPartCursor cur = { 0U, 0U };
            for (size_t step = 0; step < 80U; ++step) {
                emit_stmt_q(q, a, d, sw72, 72U, cur, &queries);
                const struct AqPartStep s = aq_next_part(d, (sc_slice_c_uint32_t){ sw72, 72U }, cur);
                cur = s.next_cursor;
                if (!s.has_part) break;
            }
        }
    }

    return queries;
}

void selfhost_ast_query_cases(FILE *queries, FILE *answers, AstQueryCounts *out) {
    *out = (AstQueryCounts){ .families = 6U };
    const AstQueryApi oracle = {
        .call_target = stage0_call_target,
        .call_builtin = stage0_call_builtin,
        .operand_count = stage0_operand_count,
        .operand = stage0_operand,
        .next_part = stage0_next_part,
    };
    const AstQueryApi shipped = {
        .call_target = sc_call_target,
        .call_builtin = sc_call_builtin,
        .operand_count = sc_operand_count,
        .operand = sc_operand,
        .next_part = sc_next_part,
    };

    REQUIRE(compare_all(&oracle, &shipped, &out->comparisons) == 0U);
    check_shipped_boundaries(&out->comparisons);
    out->faults = run_planted_faults(&oracle, &shipped);
    out->queries = emit_harness_cases(queries, answers);
}

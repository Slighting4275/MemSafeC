#include "mir/lower.h"
#include "sema/ast_query.h"
#include "sema/checks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lower_sc.h"

static_assert(SC_MAX_PLACE_DEPTH == 8U);
static_assert(SC_LOCAL_NONE == 4294967295U);
static_assert(SC_SYM_NONE == 0U);

static_assert((unsigned)SC_TERM_NONE == (unsigned)MIR_TERM_NONE);
static_assert((unsigned)SC_TERM_GOTO == (unsigned)MIR_TERM_GOTO);
static_assert((unsigned)SC_TERM_BRANCH == (unsigned)MIR_TERM_BRANCH);
static_assert((unsigned)SC_TERM_RETURN == (unsigned)MIR_TERM_RETURN);

static_assert((unsigned)SC_LOCK_NEED == (unsigned)MIR_LOCK_NEED);
static_assert((unsigned)SC_LOCK_LEND == (unsigned)MIR_LOCK_LEND);
static_assert((unsigned)SC_LOCK_GUARD == (unsigned)MIR_LOCK_GUARD);
static_assert((unsigned)SC_LOCK_TAKE == (unsigned)MIR_LOCK_TAKE);
static_assert((unsigned)SC_LOCK_RETURN == (unsigned)MIR_LOCK_RETURN);
static_assert((unsigned)SC_LOCK_GIVE == (unsigned)MIR_LOCK_GIVE);

static_assert((unsigned)SC_EXPR_INT == (unsigned)MIR_EXPR_INT);
static_assert((unsigned)SC_EXPR_FLOAT == (unsigned)MIR_EXPR_FLOAT);
static_assert((unsigned)SC_EXPR_BOOL == (unsigned)MIR_EXPR_BOOL);
static_assert((unsigned)SC_EXPR_CHAR == (unsigned)MIR_EXPR_CHAR);
static_assert((unsigned)SC_EXPR_STR == (unsigned)MIR_EXPR_STR);
static_assert((unsigned)SC_EXPR_NULLPTR == (unsigned)MIR_EXPR_NULLPTR);
static_assert((unsigned)SC_EXPR_IDENT == (unsigned)MIR_EXPR_IDENT);
static_assert((unsigned)SC_EXPR_UNARY == (unsigned)MIR_EXPR_UNARY);
static_assert((unsigned)SC_EXPR_BINARY == (unsigned)MIR_EXPR_BINARY);
static_assert((unsigned)SC_EXPR_TERNARY == (unsigned)MIR_EXPR_TERNARY);
static_assert((unsigned)SC_EXPR_CALL == (unsigned)MIR_EXPR_CALL);
static_assert((unsigned)SC_EXPR_MEMBER == (unsigned)MIR_EXPR_MEMBER);
static_assert((unsigned)SC_EXPR_INDEX == (unsigned)MIR_EXPR_INDEX);
static_assert((unsigned)SC_EXPR_SUBSLICE == (unsigned)MIR_EXPR_SUBSLICE);
static_assert((unsigned)SC_EXPR_TAKE == (unsigned)MIR_EXPR_TAKE);
static_assert((unsigned)SC_EXPR_BIT_CAST == (unsigned)MIR_EXPR_BIT_CAST);
static_assert((unsigned)SC_EXPR_CAST == (unsigned)MIR_EXPR_CAST);
static_assert((unsigned)SC_EXPR_TYPE_QUERY == (unsigned)MIR_EXPR_TYPE_QUERY);
static_assert((unsigned)SC_EXPR_SIZEOF_EXPR == (unsigned)MIR_EXPR_SIZEOF_EXPR);
static_assert((unsigned)SC_EXPR_INIT_LIST == (unsigned)MIR_EXPR_INIT_LIST);
static_assert((unsigned)SC_EXPR_ARENA_ALLOC == (unsigned)MIR_EXPR_ARENA_ALLOC);
static_assert((unsigned)SC_EXPR_DROP_FREE == (unsigned)MIR_EXPR_DROP_FREE);
static_assert((unsigned)SC_EXPR_GENERIC == (unsigned)MIR_EXPR_GENERIC);

static_assert((unsigned)SC_TY_ERROR == (unsigned)MIR_TY_ERROR);
static_assert((unsigned)SC_TY_PRIM == (unsigned)MIR_TY_PRIM);
static_assert((unsigned)SC_TY_STRUCT == (unsigned)MIR_TY_STRUCT);
static_assert((unsigned)SC_TY_ENUM == (unsigned)MIR_TY_ENUM);
static_assert((unsigned)SC_TY_PTR == (unsigned)MIR_TY_PTR);
static_assert((unsigned)SC_TY_ARRAY == (unsigned)MIR_TY_ARRAY);
static_assert((unsigned)SC_TY_SLICE == (unsigned)MIR_TY_SLICE);
static_assert((unsigned)SC_TY_BITINT == (unsigned)MIR_TY_BITINT);
static_assert((unsigned)SC_TY_NULLPTR == (unsigned)MIR_TY_NULLPTR);
static_assert((unsigned)SC_TY_FUNC == (unsigned)MIR_TY_FUNC);

static_assert((unsigned)SC_TOK_EOF == (unsigned)MIR_TOK_EOF);
static_assert((unsigned)SC_TOK_PLUSPLUS == (unsigned)MIR_TOK_PLUSPLUS);
static_assert((unsigned)SC_TOK_PLUS_EQ == (unsigned)MIR_TOK_PLUS_EQ);
static_assert((unsigned)SC_TOK_MINUSMINUS == (unsigned)MIR_TOK_MINUSMINUS);
static_assert((unsigned)SC_TOK_MINUS_EQ == (unsigned)MIR_TOK_MINUS_EQ);
static_assert((unsigned)SC_TOK_STAR == (unsigned)MIR_TOK_STAR);
static_assert((unsigned)SC_TOK_STAR_EQ == (unsigned)MIR_TOK_STAR_EQ);
static_assert((unsigned)SC_TOK_SLASH_EQ == (unsigned)MIR_TOK_SLASH_EQ);
static_assert((unsigned)SC_TOK_PERCENT_EQ == (unsigned)MIR_TOK_PERCENT_EQ);
static_assert((unsigned)SC_TOK_AMP == (unsigned)MIR_TOK_AMP);
static_assert((unsigned)SC_TOK_AMP_EQ == (unsigned)MIR_TOK_AMP_EQ);
static_assert((unsigned)SC_TOK_PIPE_EQ == (unsigned)MIR_TOK_PIPE_EQ);
static_assert((unsigned)SC_TOK_CARET_EQ == (unsigned)MIR_TOK_CARET_EQ);
static_assert((unsigned)SC_TOK_BANG_EQ == (unsigned)MIR_TOK_BANG_EQ);
static_assert((unsigned)SC_TOK_EQ == (unsigned)MIR_TOK_EQ);
static_assert((unsigned)SC_TOK_EQEQ == (unsigned)MIR_TOK_EQEQ);
static_assert((unsigned)SC_TOK_LSHIFT_EQ == (unsigned)MIR_TOK_LSHIFT_EQ);
static_assert((unsigned)SC_TOK_RSHIFT_EQ == (unsigned)MIR_TOK_RSHIFT_EQ);

static_assert((unsigned)SC_BI_LOCK_ACQUIRE == (unsigned)MIR_BI_LOCK_ACQUIRE);
static_assert((unsigned)SC_BI_MUTEX_LOCK == (unsigned)MIR_BI_MUTEX_LOCK);
static_assert((unsigned)SC_BI_MUTEX_UNLOCK == (unsigned)MIR_BI_MUTEX_UNLOCK);
static_assert((unsigned)SC_BI_NONE == (unsigned)MIR_BI_NONE);

typedef struct ScScopeVar {
    ScSymId name;
    uint32_t local_id;
    uint32_t scope_depth;
    const void *decl; /* its ScStmt or ScParam: what an exit plan names */
} ScScopeVar;

typedef struct ScMirJumpTarget {
    uint32_t block;
} ScMirJumpTarget;

typedef struct ScMirLabel {
    ScSymId name;
    uint32_t block;
    struct ScMirLabel *next;
} ScMirLabel;


typedef struct ScUnmarkedCase {
    const struct ScUnmarkedCase *next;
    ScSpan span;
    uint32_t exit_block;
} ScUnmarkedCase;

/* `k ? a : b` on arrays is the address of one of them. Its view is a pointer
 * that borrows whichever arm was selected, so that an access through the
 * selection is checked like one through a pointer. */
typedef struct ScArraySelect {
    const ScExpr *expr;
    uint32_t view; /* SC_LOCAL_NONE until the selection is evaluated */
    bool is_mut;
    struct ScArraySelect *next;
} ScArraySelect;

/* A temporary that the current full expression drops when it ends. */
typedef struct ScOwnerTemp {
    const ScTemporaryDrop *plan;
    uint32_t local;
    struct ScOwnerTemp *next;
} ScOwnerTemp;

/* What an assignment still needs between its value and its store. */
typedef struct ScPendingAssign {
    const ScExpr *expr;
    bool retarget;      /* the target is evaluated after the value (sc_assign_value_first) */
    ScMirPlace storage; /* and is then this place */
    uint32_t *holds;    /* borrows that keep an already evaluated target's owners in place */
    uint32_t hold_count;
    struct ScPendingAssign *outer;
} ScPendingAssign;

/* A call argument that is a variable, read before later arguments ran. The
 * call uses the value read, which is that of the variable unless it changed. */
typedef struct ScArgRead {
    uint32_t *arg, snapshot;
    uint32_t block, block_count, call_block; /* From this statement to the call, */
    size_t stmt, call_stmt;                  /* also in blocks added since. */
    struct ScArgRead *next;
} ScArgRead;

typedef struct ScLowerCtx {
    ScArena *arena;
    ScInterner *intern;
    ScDiagEngine *diag;
    const ScSemaContext *sema;
    ScMirFunc *fn;

    uint32_t cur_block;
    uint32_t scope_depth;
    const ScMirScope *scope;
    bool in_unsafe;

    ScScopeVar *vars;
    size_t var_count;
    size_t var_cap;

    ScMirJumpTarget break_target;
    ScMirJumpTarget continue_target;
    ScMirLabel *labels;
    const ScUnmarkedCase *unmarked_cases;
    const ScStmt *arena_region;

    ScArraySelect *selects;      /* of the full expression being lowered */
    ScOwnerTemp *owners;         /* of the full expression being lowered, last created first */
    const ScExpr *owner_read;    /* last owner read out of a place, and that place */
    ScMirPlace owner_place;
    ScPendingAssign *assign;     /* innermost assignment whose value is not lowered yet */
    ScArgRead *arg_reads;        /* of the function */
    const ScExpr *callee;        /* function pointer the current call is about to load */
    uint32_t expr_depth;
    bool skip_variant_checks;
} ScLowerCtx;

static void sc_lower_stmt(ScLowerCtx *lc, const ScStmt *s);

/* Moves are tracked per variable, and a place behind a pointer belongs to a
 * variable this function cannot see, whose drop would release the moved value
 * a second time. */
static void sc_reject_move_behind_pointer(ScLowerCtx *lc, const ScExpr *e, const ScType *ty, bool allow_move) {
    if (mir_reject_move_behind_ptr_plan(allow_move, lc->in_unsafe, sc_type_is_owned(ty)) == MIR_MOVE_BEHIND_PTR) {
        sc_diag_error(lc->diag, "SC0307", e->span,
                      "cannot move an owned value out from behind a pointer; empty the place with _Take");
    }
}

static void sc_reject_indexed_move(ScLowerCtx *lc, const ScExpr *e, const ScType *ty, bool allow_move) {
    const bool is_owned = sc_type_is_owned(ty);
    const bool has_index = sc_place_has_index(e);
    if (!allow_move || !is_owned || !has_index) return;
    size_t count = 0;
    for (const ScExpr *place = e; place != nullptr; place = sc_place_base(place)) ++count;
    struct MirPlaceStep stack_steps[32];
    struct MirPlaceStep *steps = stack_steps;
    if (count > 32U) {
        steps = malloc(count * sizeof(*steps));
        if (steps == nullptr) abort();
    }
    size_t idx = 0;
    for (const ScExpr *place = e; place != nullptr; place = sc_place_base(place)) {
        steps[idx++] = (struct MirPlaceStep){
            .kind = (enum MirExprKind)place->kind,
            .is_array_param = place->is_array_param,
            .is_arrow = place->kind == SC_EXPR_MEMBER && place->member.is_arrow,
            .unary_op = place->kind == SC_EXPR_UNARY ? (enum MirTokKind)place->unary.op : MIR_TOK_EOF,
            .index_base_ty_kind = place->kind == SC_EXPR_INDEX ? (enum MirTypeKind)place->index.base->ty->kind : MIR_TY_ERROR,
        };
    }
    const enum MirMoveReject rej = mir_reject_move_plan(
        allow_move, lc->in_unsafe, is_owned, has_index,
        (sc_slice_c_struct_MirPlaceStep){ .ptr = steps, .len = count }, count);
    if (steps != stack_steps) free(steps);
    if (rej == MIR_MOVE_BEHIND_PTR) {
        sc_reject_move_behind_pointer(lc, e, ty, true);
    } else if (rej == MIR_MOVE_INDEXED) {
        sc_diag_error(lc->diag, "SC0306", e->span,
                      "cannot move an owned value out of an array element; use _Take on a nullable owned pointer");
    }
}

static void sc_arg_read(ScLowerCtx *lc, uint32_t *arg, uint32_t snapshot) {
    ScArgRead *read = sc_arena_alloc(lc->arena, ScArgRead);
    *read = (ScArgRead){ .arg = arg, .snapshot = snapshot, .block = lc->cur_block, .block_count = lc->fn->block_count,
                         .stmt = lc->fn->blocks[lc->cur_block].stmt_count, .next = lc->arg_reads };
    lc->arg_reads = read;
}

/* Whether a statement can change a variable: by name, or through its address if it has one. */
static bool sc_may_change(const ScMirStmt *stmt, uint32_t local, bool has_address) {
    return stmt->dst.local == local || (has_address && (stmt->kind == SC_MIR_CALL || stmt->kind == SC_MIR_DROP ||
                                                        stmt->dst.has_deref || stmt->src.has_deref));
}

/* Where a variable may have changed before the call, the call has to do with
 * the value read alone. This waits for the whole body, which shows whether the
 * address of the variable is taken. */
static void sc_settle_arg_reads(const ScLowerCtx *lc) {
    const ScMirFunc *fn = lc->fn;
    for (const ScArgRead *read = lc->arg_reads; read != nullptr; read = read->next) {
        bool has_address = false, changed = false;
        for (uint32_t b = 0; b < fn->block_count; ++b)
            for (size_t i = 0; i < fn->blocks[b].stmt_count; ++i) {
                const ScMirStmt *stmt = &fn->blocks[b].stmts[i];
                has_address |= stmt->src.local == *read->arg && !stmt->src.has_deref &&
                               (stmt->kind == SC_MIR_BORROW || (stmt->kind == SC_MIR_REF && stmt->ref_kind == SC_REF_ADDRESS));
            }
        for (uint32_t b = 0; b < fn->block_count && !changed; ++b) {
            if (b != read->block && (b < read->block_count || b > read->call_block)) continue;
            size_t end = b == read->call_block ? read->call_stmt : fn->blocks[b].stmt_count;
            for (size_t i = b == read->block ? read->stmt : 0; i < end && !changed; ++i)
                changed = sc_may_change(&fn->blocks[b].stmts[i], *read->arg, has_address);
        }
        if (changed) *read->arg = read->snapshot;
    }
}

static uint32_t sc_mir_add_block(ScMirFunc *fn) {
    if (fn->block_count >= fn->block_cap) {
        if (fn->block_cap > 2147483647u) abort();
        uint32_t nc = fn->block_cap == 0 ? 16 : fn->block_cap * 2;
        ScMirBlock *nb = realloc(fn->blocks, nc * sizeof(ScMirBlock));
        if (nb == nullptr) abort();
        fn->blocks = nb;
        fn->block_cap = nc;
    }
    uint32_t id = fn->block_count++;
    fn->blocks[id] = (ScMirBlock){ .id = id };
    return id;
}

static uint32_t sc_mir_label_block(ScLowerCtx *lc, ScSymId name) {
    for (ScMirLabel *label = lc->labels; label != nullptr; label = label->next) {
        if (label->name == name) return label->block;
    }
    ScMirLabel *label = sc_arena_alloc(lc->arena, ScMirLabel);
    *label = (ScMirLabel){ .name = name, .block = sc_mir_add_block(lc->fn), .next = lc->labels };
    lc->labels = label;
    return label->block;
}

static uint32_t sc_mir_add_local(ScLowerCtx *lc, ScSymId name, ScType *ty,
                                 ScSpan span, bool is_param, bool is_temp) {
    ScMirFunc *fn = lc->fn;
    if (fn->local_count >= fn->local_cap) {
        uint32_t nc = fn->local_cap == 0 ? 32 : fn->local_cap * 2;
        ScMirLocal *nl = realloc(fn->locals, nc * sizeof(ScMirLocal));
        if (nl == nullptr) abort();
        fn->locals = nl;
        fn->local_cap = nc;
    }
    uint32_t id = fn->local_count++;
    fn->locals[id] = (ScMirLocal){
        .id = id,
        .name = name,
        .type = ty,
        .span = span,
        .is_param = is_param,
        .is_temp = is_temp,
        .scope = lc->scope,
        .arena_region = lc->arena_region,
    };
    return id;
}

static void sc_mir_emit(ScLowerCtx *lc, ScMirStmt st) {
    if (lc->diag->recursion_limit_exceeded) return;
    ScMirBlock *bb = &lc->fn->blocks[lc->cur_block];
    if (bb->term.kind != SC_TERM_NONE) {
        return; /* Dead code after terminator */
    }
    st.in_unsafe = lc->in_unsafe;
    if (bb->stmt_count >= bb->stmt_cap) {
        size_t nc = bb->stmt_cap == 0 ? 16 : bb->stmt_cap * 2;
        ScMirStmt *ns = realloc(bb->stmts, nc * sizeof(ScMirStmt));
        if (ns == nullptr) abort();
        bb->stmts = ns;
        bb->stmt_cap = nc;
    }
    bb->stmts[bb->stmt_count++] = st;
}

/* Lock steps (mir.h). They follow the statements emitted so far, so the lock
 * check sees them where the program evaluates them. */
static void sc_mir_lock(ScLowerCtx *lc, ScMirLockKind kind, ScSpan span, uint32_t local, ScSymId mutex) {
    ScMirBlock *bb = &lc->fn->blocks[lc->cur_block];
    if (lc->diag->recursion_limit_exceeded || bb->term.kind != SC_TERM_NONE) return;
    ScMirLockStep *step = sc_arena_alloc(lc->arena, ScMirLockStep);
    *step = (ScMirLockStep){ .kind = kind, .span = span, .before = bb->stmt_count, .local = local, .mutex = mutex };
    if (bb->last_lock != nullptr) bb->last_lock->next = step;
    else bb->locks = step;
    bb->last_lock = step;
}

/* The value in `value` goes into a slot of type `slot`: a variable, a field,
 * an array element, a place behind a pointer, a parameter or the return
 * value. A non-nullable pointer slot needs the value proven non-null there,
 * which flowck checks; typeck leaves a `_Nullable` value of the same pointer
 * type to it, so that a narrowed one is accepted. */
static void sc_mir_store(ScLowerCtx *lc, uint32_t value, const ScType *slot, ScSpan span) {
    if (value == SC_LOCAL_NONE || slot == nullptr || slot->kind != SC_TY_PTR || slot->ptr.is_nullable) return;
    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NONNULL_STORE, .span = span, .src = sc_place_local(value) });
}

static void sc_mir_term_goto(ScLowerCtx *lc, uint32_t target, ScSpan span) {
    ScMirBlock *bb = &lc->fn->blocks[lc->cur_block];
    if (bb->term.kind == SC_TERM_NONE) {
        bb->term = (ScMirTerm){ .kind = SC_TERM_GOTO, .span = span, .target = target };
    }
}

static void sc_mir_term_branch(ScLowerCtx *lc, uint32_t t_bb, uint32_t f_bb, ScSpan span) {
    ScMirBlock *bb = &lc->fn->blocks[lc->cur_block];
    if (bb->term.kind == SC_TERM_NONE) {
        bb->term = (ScMirTerm){
            .kind = SC_TERM_BRANCH,
            .span = span,
            .target = t_bb,
            .false_target = f_bb,
        };
    }
}

#ifdef SC_VERIFY_CONDITION
extern void sc_verify_expression(const ScMirFunc *, uint32_t, const ScExpr *, uint32_t);
extern void sc_verify_condition(const ScMirFunc *, uint32_t, const ScExpr *, uint32_t, uint32_t);
#endif

static void sc_mir_term_condition(ScLowerCtx *lc, const ScExpr *cond,
                                  uint32_t then_bb, uint32_t else_bb) {
    if (cond->kind == SC_EXPR_BOOL || cond->kind == SC_EXPR_INT) {
        bool taken = cond->kind == SC_EXPR_BOOL ? cond->bool_val : cond->int_lit.val != 0;
        sc_mir_term_goto(lc, taken ? then_bb : else_bb, cond->span);
    } else {
        sc_mir_term_branch(lc, then_bb, else_bb, cond->span);
#ifdef SC_VERIFY_CONDITION
        sc_verify_condition(lc->fn, lc->cur_block, cond, then_bb, else_bb);
#endif
    }
}

static void sc_mir_term_return(ScLowerCtx *lc, ScSpan span) {
    ScMirBlock *bb = &lc->fn->blocks[lc->cur_block];
    if (bb->term.kind == SC_TERM_NONE) {
        bb->term = (ScMirTerm){ .kind = SC_TERM_RETURN, .span = span };
    }
}


static void sc_push_var(ScLowerCtx *lc, ScSymId name, uint32_t local_id, const void *decl) {
    if (lc->var_count >= lc->var_cap) {
        if (lc->var_cap > (size_t)-1 / sizeof(ScScopeVar) / 2) abort();
        size_t nc = lc->var_cap == 0 ? 32 : lc->var_cap * 2;
        ScScopeVar *nv = realloc(lc->vars, nc * sizeof(ScScopeVar));
        if (nv == nullptr) abort();
        lc->vars = nv;
        lc->var_cap = nc;
    }
    lc->vars[lc->var_count++] = (ScScopeVar){
        .name = name,
        .local_id = local_id,
        .scope_depth = lc->scope_depth,
        .decl = decl,
    };
    if (local_id < lc->fn->local_count) lc->fn->locals[local_id].decl = decl;
}

static uint32_t sc_lookup_var(const ScLowerCtx *lc, ScSymId name) {
    for (size_t i = lc->var_count; i > 0; --i) {
        if (lc->vars[i - 1].name == name) {
            return lc->vars[i - 1].local_id;
        }
    }
    return SC_LOCAL_NONE;
}


static void sc_enter_scope(ScLowerCtx *lc) {
    if (lc->scope_depth == 4294967295u) abort();
    ScMirScope *scope = sc_arena_alloc(lc->arena, ScMirScope);
    *scope = (ScMirScope){ .parent = lc->scope, .depth = ++lc->scope_depth };
    lc->scope = scope;
}



static void sc_leave_scope(ScLowerCtx *lc) {
    while (lc->var_count > 0 && lc->vars[lc->var_count - 1].scope_depth == lc->scope_depth) {
        lc->var_count--;
    }
    if (lc->scope_depth > 0) {
        lc->scope_depth--;
        lc->scope = lc->scope->parent;
    }
}

static uint32_t sc_lookup_decl(const ScLowerCtx *lc, const void *decl) {
    for (size_t i = lc->var_count; i > 0; --i) {
        if (lc->vars[i - 1].decl == decl) return lc->vars[i - 1].local_id;
    }
    return SC_LOCAL_NONE;
}

/* Lower an exit plan (sema/exits.h): the cleanup on this edge. Each DROP
 * keeps its action so the move checker can record whether the variable still
 * owns its value here. */
static void sc_lower_exit(ScLowerCtx *lc, const ScExitPlan *plan, ScSpan span) {
    for (uint32_t i = 0; i < plan->count; ++i) {
        ScExitAction *a = &plan->actions[i];
        switch (a->kind) {
            case SC_EXIT_DEFER:
                if (lc->fn->blocks[lc->cur_block].term.kind == SC_TERM_NONE) sc_lower_stmt(lc, a->stmt);
                break;
            case SC_EXIT_DROP: {
                uint32_t local = a->returned ? SC_LOCAL_NONE : sc_lookup_decl(lc, a->decl);
                if (local == SC_LOCAL_NONE) break;
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DROP, .span = span, .dst = sc_place_local(local),
                                             .exit_action = a });
                break;
            }
            case SC_EXIT_ARENA:
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_ARENA_EXIT, .span = span, .arena_region = a->stmt });
                break;
        }
    }
}


/* Extract a MIR place from an lvalue expression (x, s.a.b, *p, p->a, arr[i]) */
static bool sc_extract_place_impl(const ScLowerCtx *lc, const ScExpr *e, ScMirPlace *out);

static ScArraySelect *sc_find_select(const ScLowerCtx *lc, const ScExpr *e) {
    if (e->kind != SC_EXPR_TERNARY) return nullptr;
    for (ScArraySelect *s = lc->selects; s != nullptr; s = s->next) {
        if (s->expr == e) return s;
    }
    return nullptr;
}

/* An evaluated array selection is the pointee of its view. */
static bool sc_select_place(const ScLowerCtx *lc, const ScExpr *e, ScMirPlace *out) {
    const ScArraySelect *select = sc_find_select(lc, e);
    if (select == nullptr || select->view == SC_LOCAL_NONE) return false;
    *out = sc_place_local(select->view);
    out->has_deref = true;
    return true;
}

static bool sc_extract_place(const ScLowerCtx *lc, const ScExpr *e, ScMirPlace *out) {
    if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) return false;
    bool result = sc_select_place(lc, e, out) || sc_extract_place_impl(lc, e, out);
    sc_recursion_leave(lc->diag);
    return result;
}

static bool sc_extract_place_impl(const ScLowerCtx *lc, const ScExpr *e, ScMirPlace *out) {
    if (e->kind == SC_EXPR_IDENT) {
        uint32_t id = sc_lookup_var(lc, e->ident);
        if (id == SC_LOCAL_NONE) return false;
        *out = sc_place_local(id);
        return true;
    }
    if (e->kind == SC_EXPR_MEMBER) {
        ScMirPlace base = {};
        if (!sc_extract_place(lc, e->member.base, &base)) return false;
        if (e->member.is_arrow) {
            base.has_deref = true;
        }
        const ScType *rec_ty = e->member.base->ty;
        if (rec_ty != nullptr && rec_ty->kind == SC_TY_PTR) {
            rec_ty = rec_ty->ptr.inner;
        }
        if (rec_ty != nullptr && rec_ty->kind == SC_TY_STRUCT && base.field_depth < SC_MAX_PLACE_DEPTH) {
            for (size_t i = 0; i < rec_ty->record->field_count; ++i) {
                if (rec_ty->record->fields[i].name == e->member.field) {
                    if (!base.overlap_at && (rec_ty->record->is_union || rec_ty->record->fields[i].is_union_variant))
                        base.overlap_at = base.field_depth + 1;
                    base.fields[base.field_depth++] = (uint32_t)i;
                    break;
                }
            }
        }
        *out = base;
        return true;
    }
    if (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_STAR) {
        ScMirPlace base = {};
        if (!sc_extract_place(lc, e->unary.operand, &base)) return false;
        base.has_deref = true;
        *out = base;
        return true;
    }
    if (e->kind == SC_EXPR_INDEX) {
        ScMirPlace base = {};
        if (!sc_extract_place(lc, e->index.base, &base)) return false;
        base.has_index = true;
        if (e->index.base->ty->kind == SC_TY_SLICE && !sc_type_is_owned(e->index.base->ty))
            base.has_deref = true;
        *out = base;
        return true;
    }
    return false;
}

/* Helper: detect `p != nullptr` or `p == nullptr` for path-sensitive null narrowing */
static bool sc_match_null_cmp(const ScLowerCtx *lc, const ScExpr *cond,
                              uint32_t *out_local, bool *out_is_neq) {
    struct MirNullCmpIn in = {
        .has_cond = cond != nullptr,
        .lhs_local = SC_LOCAL_NONE,
        .rhs_local = SC_LOCAL_NONE,
    };
    if (cond != nullptr) {
        in.cond_kind = (enum MirExprKind)cond->kind;
        if (cond->kind == SC_EXPR_BINARY) {
            in.op = (enum MirTokKind)cond->binary.op;
            in.lhs_kind = (enum MirExprKind)cond->binary.lhs->kind;
            in.rhs_kind = (enum MirExprKind)cond->binary.rhs->kind;
            if (cond->binary.lhs->kind == SC_EXPR_IDENT) in.lhs_local = sc_lookup_var(lc, cond->binary.lhs->ident);
            if (cond->binary.rhs->kind == SC_EXPR_IDENT) in.rhs_local = sc_lookup_var(lc, cond->binary.rhs->ident);
        }
    }
    const struct MirNullCmpOut out = mir_match_null_cmp_plan(in);
    if (!out.matched) return false;
    *out_local = out.local;
    *out_is_neq = out.is_neq;
    return true;
}

/* Helper: detect `u.tag == ENUM_VAL` for tagged-union flow narrowing */
/* The variable a read of a tag narrows: `u` for `u.tag`, `p` for `p->tag`.
 * SC_LOCAL_NONE when `e` reads no tag of a variable. */
static uint32_t sc_tag_test_subject(const ScLowerCtx *lc, const ScExpr *e) {
    struct MirTagSubjectIn in = {
        .expr_kind = (enum MirExprKind)e->kind,
    };
    if (e->kind == SC_EXPR_MEMBER) {
        in.base_kind = (enum MirExprKind)e->member.base->kind;
        in.is_arrow = e->member.is_arrow;
        in.field_sym = e->member.field;
        const ScType *bt = e->member.base->ty;
        if (bt != nullptr) {
            in.has_base_type = true;
            in.base_type_kind = (enum MirTypeKind)bt->kind;
            if (e->member.is_arrow && bt->kind == SC_TY_PTR) {
                bt = bt->ptr.inner;
                if (bt != nullptr) {
                    in.has_deref_type = true;
                    in.deref_type_kind = (enum MirTypeKind)bt->kind;
                }
            }
            if (bt != nullptr && bt->kind == SC_TY_STRUCT) {
                in.is_tagged_union = bt->record->is_tagged_union;
                in.tagged_by_sym = bt->record->tagged_by;
            }
        }
    }
    if (!mir_tag_test_subject_ok(in)) return SC_LOCAL_NONE;
    return sc_lookup_var(lc, e->member.base->ident);
}

static bool sc_match_tag_cmp(const ScLowerCtx *lc, const ScExpr *cond,
                             uint32_t *out_local, int64_t *out_tag_val) {
    struct MirTagCmpIn in = {
        .has_cond = cond != nullptr,
        .subject_local = SC_LOCAL_NONE,
    };
    if (cond != nullptr) {
        in.cond_kind = (enum MirExprKind)cond->kind;
        if (cond->kind == SC_EXPR_BINARY) {
            in.op = (enum MirTokKind)cond->binary.op;
            if (cond->binary.op == SC_TOK_EQEQ) {
                in.subject_local = sc_tag_test_subject(lc, cond->binary.lhs);
                const ScExpr *rhs = cond->binary.rhs;
                in.rhs_kind = (enum MirExprKind)rhs->kind;
                if (rhs->kind == SC_EXPR_INT) in.rhs_int_bits = rhs->int_lit.val;
                if (rhs->kind == SC_EXPR_IDENT) in.rhs_ident_sym = rhs->ident;
            }
        }
    }
    struct MirEnumValDesc stack_vals[64];
    struct MirEnumValDesc *vals = stack_vals;
    size_t total = 0;
    if (in.subject_local != SC_LOCAL_NONE && in.rhs_kind == MIR_EXPR_IDENT) {
        for (size_t i = 0; i < lc->sema->enum_count; ++i) total += lc->sema->enums[i]->variant_count;
        if (total > 64U) {
            vals = malloc(total * sizeof(*vals));
            if (vals == nullptr) abort();
        }
        size_t idx = 0;
        for (size_t i = 0; i < lc->sema->enum_count; ++i) {
            const ScEnumInfo *ei = lc->sema->enums[i];
            for (size_t v = 0; v < ei->variant_count; ++v) {
                vals[idx++] = (struct MirEnumValDesc){
                    .name_sym = ei->variants[v].name,
                    .value = ei->variants[v].value,
                };
            }
        }
    }
    const struct MirTagCmpOut out = mir_match_tag_cmp_plan(
        in, (sc_slice_c_struct_MirEnumValDesc){ .ptr = vals, .len = total }, total);
    if (vals != stack_vals) free(vals);
    if (!out.matched) return false;
    *out_local = out.local;
    *out_tag_val = out.tag_val;
    return true;
}

static uint32_t sc_lower_expr_impl(ScLowerCtx *lc, const ScExpr *e, ScType *expected_ty, bool allow_move);
static ScMirPlace sc_ref_place(ScLowerCtx *lc, const ScExpr *e);

/* The tagged union whose variant `m` names: the struct itself for `u.f`, its
 * pointee for `p->f`. nullptr when `m` names no variant. */
static const ScStructField *sc_variant_of(const ScExpr *m) {
    const ScType *raw_bt = m->member.base->ty;
    const ScType *bt = raw_bt;
    bool has_deref = false;
    enum MirTypeKind deref_kind = MIR_TY_ERROR;
    if (bt != nullptr && m->member.is_arrow && bt->kind == SC_TY_PTR) {
        bt = bt->ptr.inner;
        if (bt != nullptr) {
            has_deref = true;
            deref_kind = (enum MirTypeKind)bt->kind;
        }
    }
    const bool is_tagged = bt != nullptr && bt->kind == SC_TY_STRUCT && bt->record->is_tagged_union;
    if (!mir_variant_owner_ok(m->member.is_arrow, raw_bt != nullptr,
                              raw_bt != nullptr ? (enum MirTypeKind)raw_bt->kind : MIR_TY_ERROR,
                              has_deref, deref_kind, is_tagged)) {
        return nullptr;
    }
    const size_t n = bt->record->field_count;
    struct MirVariantDesc stack_fields[64];
    struct MirVariantDesc *fields = stack_fields;
    if (n > 64U) {
        fields = malloc(n * sizeof(*fields));
        if (fields == nullptr) abort();
    }
    for (size_t fi = 0; fi < n; ++fi) {
        fields[fi] = (struct MirVariantDesc){
            .name_sym = bt->record->fields[fi].name,
            .is_union_variant = bt->record->fields[fi].is_union_variant,
        };
    }
    const uint32_t hit = mir_find_variant_idx(
        (sc_slice_c_struct_MirVariantDesc){ .ptr = fields, .len = n }, n, m->member.field);
    if (fields != stack_fields) free(fields);
    return hit != SC_LOCAL_NONE ? &bt->record->fields[hit] : nullptr;
}

/* Reading, writing or borrowing a variant needs a test of the tag on this
 * path. A test narrows a tagged union held in a variable (`u.tag == K`) or
 * behind a pointer variable (`p->tag == K`); no test reaches any other base,
 * so its variant check names no local and always fails. */
static void sc_check_variant(ScLowerCtx *lc, const ScExpr *m) {
    const ScStructField *fd = sc_variant_of(m);
    const ScExpr *base = m->member.base;
    const uint32_t base_local = (fd != nullptr && !lc->skip_variant_checks && base->kind == SC_EXPR_IDENT)
        ? sc_lookup_var(lc, base->ident) : SC_LOCAL_NONE;
    const struct MirCheckVariantOut plan = mir_check_variant_plan(
        fd != nullptr, lc->skip_variant_checks, (enum MirExprKind)base->kind, base_local);
    if (!plan.emit) return;
    sc_mir_emit(lc, (ScMirStmt){
        .kind = SC_MIR_TAG_CHECK,
        .span = m->span,
        .src = sc_place_local(plan.subject),
        .tag_val = fd->when_val,
    });
}

static void sc_mir_ref(ScLowerCtx *lc, ScMirRefKind kind, ScSpan span,
                       ScMirPlace dst, ScMirPlace src) {
    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_REF, .ref_kind = kind,
                               .span = span, .dst = dst, .src = src });
}

/* The array selection a place expression reads its element of, if any. */
static const ScExpr *sc_place_select(const ScExpr *e) {
    while (true) {
        if (e->kind == SC_EXPR_INDEX && e->index.base->ty->kind == SC_TY_ARRAY) {
            e = e->index.base;
        } else if (e->kind == SC_EXPR_MEMBER && !e->member.is_arrow) {
            e = e->member.base;
        } else {
            return e->kind == SC_EXPR_TERNARY && e->ty->kind == SC_TY_ARRAY ? e : nullptr;
        }
    }
}

/* Say how the selection under a place will be borrowed once it is evaluated. */
static void sc_expect_select(ScLowerCtx *lc, const ScExpr *place, bool is_mut) {
    const ScExpr *e = sc_place_select(place);
    if (e == nullptr) return;
    ScArraySelect *select = sc_find_select(lc, e);
    if (select == nullptr) {
        select = sc_arena_alloc(lc->arena, ScArraySelect);
        *select = (ScArraySelect){ .expr = e, .next = lc->selects };
        lc->selects = select;
    }
    select->view = SC_LOCAL_NONE;
    select->is_mut = is_mut;
    sc_expect_select(lc, e->ternary.then_expr, is_mut);
    sc_expect_select(lc, e->ternary.else_expr, is_mut);
}

static bool sc_same_span(ScSpan a, ScSpan b) {
    return mir_same_span(
        (struct MirSpanCore){ .file_id = a.file_id, .offset = a.offset, .len = a.len },
        (struct MirSpanCore){ .file_id = b.file_id, .offset = b.offset, .len = b.len });
}

/* Borrow the selected arm where the arm was evaluated: the lowered `?:` gave
 * `result` the address of each arm in that arm's own block. */
static void sc_borrow_selected(ScLowerCtx *lc, const ScExpr *e, uint32_t result, uint32_t first_block) {
    ScArraySelect *select = sc_find_select(lc, e);
    if (select == nullptr) {
        sc_expect_select(lc, e, false);
        select = sc_find_select(lc, e);
    }
    ScType *type = sc_arena_alloc(lc->arena, ScType);
    *type = (ScType){ .kind = SC_TY_PTR, .ptr.inner = e->ty->array.elem };
    uint32_t view = sc_mir_add_local(lc, SC_SYM_NONE, type, e->span, false, true);
    ScSpan then_span = e->ternary.then_expr->span, else_span = e->ternary.else_expr->span;
    bool known_arm = !sc_same_span(then_span, else_span);
    uint32_t join = lc->cur_block;
    for (uint32_t b = first_block; b < lc->fn->block_count; ++b) {
        ScMirPlace storage = sc_place_local(SC_LOCAL_NONE);
        ScSpan span = {};
        const ScMirBlock *bb = &lc->fn->blocks[b];
        for (size_t i = 0; i < bb->stmt_count; ++i) {
            const ScMirStmt *s = &bb->stmts[i];
            if (s->kind != SC_MIR_REF || s->ref_kind != SC_REF_ADDRESS || s->dst.local != result) continue;
            storage = s->src;
            span = s->span;
        }
        if (storage.local >= lc->fn->local_count) continue;
        bool is_then = sc_same_span(span, then_span);
        ScMirPlace arm = {};
        if (!known_arm || !sc_extract_place(lc, is_then ? e->ternary.then_expr : e->ternary.else_expr, &arm)) {
            /* No name for the arm: borrow all of the object it is in. */
            arm = sc_place_local(storage.local);
            arm.has_deref = storage.has_deref;
            arm.has_index = storage.has_index;
        }
        lc->cur_block = b;
        ScMirTerm term = lc->fn->blocks[b].term;
        lc->fn->blocks[b].term = (ScMirTerm){};
        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_BORROW, .span = span, .dst = sc_place_local(view),
                                     .src = arm, .is_mut = select->is_mut });
        lc->fn->blocks[b].term = term;
    }
    lc->cur_block = join;
    select->view = view;
}

static ScSymId sc_root_variable(const ScExpr *place) {
    while (place != nullptr && place->kind != SC_EXPR_IDENT) place = sc_place_base(place);
    return place != nullptr ? place->ident : SC_SYM_NONE;
}

typedef struct ScRewrite {
    ScSymId root;
    bool whole; /* only the variable itself, not what it points to */
} ScRewrite;

static bool sc_rewrites_place(const ScExpr *place, ScRewrite what) {
    const ScSymId ident_sym = place->kind == SC_EXPR_IDENT ? place->ident : SC_SYM_NONE;
    const ScSymId root_sym = what.whole ? SC_SYM_NONE : sc_root_variable(place);
    return mir_rewrites_place_plan((enum MirExprKind)place->kind, ident_sym, root_sym, what.root, what.whole);
}

static bool sc_may_rewrite(const ScExpr *e, ScRewrite what);

static bool sc_call_may_rewrite(const ScExpr *e, ScRewrite what) {
    for (size_t i = 0; i < e->call.arg_count; ++i) {
        const ScExpr *arg = e->call.args[i];
        const ScType *param = sc_call_param(e, i);
        if (param == nullptr) param = arg->ty;
        if (!what.whole && sc_type_is_mut_borrow(param) && sc_root_variable(arg) == what.root) return true;
        if (sc_type_is_shared_borrow(param) && arg->kind == SC_EXPR_UNARY && arg->unary.op == SC_TOK_AMP) {
            if (sc_may_rewrite(arg->unary.operand, what)) return true;
        } else if (sc_may_rewrite(arg, what)) {
            return true;
        }
    }
    return sc_may_rewrite(e->call.callee, what);
}

/* Evaluating `e` could store to the variable, or to something reached through
 * it: by assignment, or by a callee it gives a mutable pointer to. */
static bool sc_may_rewrite(const ScExpr *e, ScRewrite what) {
    if (e == nullptr) return false;
    if (e->kind == SC_EXPR_CALL) return sc_call_may_rewrite(e, what);
    if (e->kind == SC_EXPR_BINARY && sc_is_assign_tok(e->binary.op) && sc_rewrites_place(e->binary.lhs, what)) return true;
    if (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_AMP &&
        !(e->ty->kind == SC_TY_PTR && e->ty->ptr.inner->is_const) && sc_rewrites_place(e->unary.operand, what)) return true;
    if (e->kind == SC_EXPR_TAKE && sc_rewrites_place(e->take.place, what)) return true;
    for (size_t i = 0; i < sc_operand_count(e); ++i) {
        if (sc_may_rewrite(sc_operand(e, i), what)) return true;
    }
    return false;
}

/* The target is evaluated before the value: the value must not free or
 * replace an owner the target's address goes through. Borrow each such owner
 * until the value is evaluated. */
static void sc_hold_owners(ScLowerCtx *lc, ScPendingAssign *assign) {
    const ScExpr *value = assign->expr->binary.rhs;
    for (int pass = 0; pass < 2; ++pass) {
        uint32_t count = 0;
        for (const ScExpr *e = assign->expr->binary.lhs; e != nullptr; e = sc_place_base(e)) {
            const ScExpr *owner = sc_place_base(e);
            if (owner == nullptr || !(owner->ty->kind == SC_TY_PTR || owner->ty->kind == SC_TY_SLICE) ||
                !sc_type_is_owned(owner->ty)) continue;
            ScMirPlace place = {};
            if (!sc_may_rewrite(value, (ScRewrite){ sc_root_variable(owner), owner->kind == SC_EXPR_IDENT }) ||
                !sc_extract_place(lc, owner, &place)) continue;
            if (pass != 0) {
                uint32_t hold = sc_mir_add_local(lc, SC_SYM_NONE, owner->ty, owner->span, false, true);
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_BORROW, .span = owner->span,
                                             .dst = sc_place_local(hold), .src = place });
                assign->holds[count] = hold;
            }
            ++count;
        }
        if (count == 0) return;
        if (pass == 0) assign->holds = sc_arena_alloc_array(lc->arena, uint32_t, count);
        assign->hold_count = count;
    }
}

/* The value has been evaluated: evaluate the target now, or confirm that the
 * target evaluated earlier is still there. */
static void sc_finish_value(ScLowerCtx *lc, ScPendingAssign *assign) {
    const ScExpr *lhs = assign->expr->binary.lhs;
    if (assign->retarget) {
        sc_expect_select(lc, lhs, true);
        bool outer = lc->skip_variant_checks;
        lc->skip_variant_checks =
            !sc_may_rewrite(assign->expr->binary.rhs, (ScRewrite){ .root = sc_root_variable(lhs) });
        assign->storage = sc_ref_place(lc, lhs);
        lc->skip_variant_checks = outer;
    } else {
        for (const ScExpr *e = lhs; e != nullptr; e = sc_place_base(e)) {
            if (e->kind == SC_EXPR_MEMBER &&
                sc_may_rewrite(assign->expr->binary.rhs, (ScRewrite){ .root = sc_root_variable(e) })) {
                sc_check_variant(lc, e);
            }
        }
    }
    for (uint32_t i = 0; i < assign->hold_count; ++i) {
        ScMirPlace held = sc_place_local(assign->holds[i]);
        held.has_deref = true;
        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_READ, .span = lhs->span, .src = held });
    }
}

/* Say how the selections directly under this expression will be used. */
static void sc_expect_selects(ScLowerCtx *lc, const ScExpr *e, const ScType *expected_ty) {
    const struct MirExpectSelectsIn in = {
        .expr_kind = (enum MirExprKind)e->kind,
        .unary_op = e->kind == SC_EXPR_UNARY ? (enum MirTokKind)e->unary.op : MIR_TOK_EOF,
        .expr_ty_kind = e->ty != nullptr ? (enum MirTypeKind)e->ty->kind : MIR_TY_ERROR,
        .expr_ptr_inner_const = e->ty != nullptr && e->ty->kind == SC_TY_PTR && e->ty->ptr.inner->is_const,
        .expr_slice_const_elem = e->ty != nullptr && e->ty->kind == SC_TY_SLICE && e->ty->slice.is_const_elem,
        .has_expected_ty = expected_ty != nullptr,
        .expected_ty_kind = expected_ty != nullptr ? (enum MirTypeKind)expected_ty->kind : MIR_TY_ERROR,
        .expected_ptr_inner_const = expected_ty != nullptr && expected_ty->kind == SC_TY_PTR && expected_ty->ptr.inner->is_const,
        .expected_slice_const_elem = expected_ty != nullptr && expected_ty->kind == SC_TY_SLICE && expected_ty->slice.is_const_elem,
    };
    switch (mir_expect_selects_plan(in)) {
        case MIR_EXPECT_UNARY_OPERAND:
            sc_expect_select(lc, e->unary.operand, true);
            break;
        case MIR_EXPECT_TAKE_PLACE:
            sc_expect_select(lc, e->take.place, true);
            break;
        case MIR_EXPECT_SUBSLICE_BASE:
            sc_expect_select(lc, e->subslice.base, true);
            break;
        case MIR_EXPECT_CALL_ARGS:
            for (size_t i = 0; i < e->call.arg_count; ++i) {
                const ScType *param = sc_call_param(e, i);
                if (param != nullptr && e->call.args[i]->ty->kind == SC_TY_ARRAY && sc_type_is_mut_borrow(param)) {
                    sc_expect_select(lc, e->call.args[i], true);
                }
            }
            break;
        case MIR_EXPECT_NONE:
            break;
    }
}

/* Checks that need the expression's operands evaluated. */
static void sc_check_evaluated(ScLowerCtx *lc, const ScExpr *e, uint32_t result) {
    ScMirPlace place = {};
    if (e->kind == SC_EXPR_INDEX && e->index.base->ty->kind == SC_TY_ARRAY && sc_has_effects(e->index.index) &&
        sc_extract_place(lc, e->index.base, &place)) {
        /* The element is read after the index, which may have moved the array. */
        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_READ_PLACE, .span = e->index.base->span, .src = place });
    }
    const ScExpr *select = nullptr;
    if (e->kind == SC_EXPR_INDEX || e->kind == SC_EXPR_MEMBER) select = sc_place_select(e);
    if (e->kind == SC_EXPR_SUBSLICE && e->subslice.base->ty->kind == SC_TY_ARRAY) select = sc_place_select(e->subslice.base);
    if (select == nullptr || !sc_extract_place(lc, select, &place)) return;
    if (e->kind == SC_EXPR_SUBSLICE) {
        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_COPY_BORROW, .span = e->span, .dst = sc_place_local(result),
                                     .src = sc_place_local(place.local) });
    } else {
        place.has_index = true;
        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_READ, .span = e->span, .src = place });
    }
}

static ScMirPlace sc_ref_project(ScLowerCtx *lc, ScMirPlace place, uint32_t field);

/* The temporaries an owned `?:` may select, when only some of its arms create
 * one. Its value then stands for each of them. */
static const ScTemporaryDrop *sc_selected_owner(const ScExpr *e) {
    if (e->capture_temporary != nullptr) return e->capture_temporary;
    if (e->kind == SC_EXPR_CAST || e->kind == SC_EXPR_BIT_CAST) return sc_selected_owner(e->cast.expr);
    if (e->kind != SC_EXPR_TERNARY) return nullptr;
    const ScTemporaryDrop *plan = sc_selected_owner(e->ternary.then_expr);
    return plan != nullptr ? plan : sc_selected_owner(e->ternary.else_expr);
}

static void sc_keep_owner(ScLowerCtx *lc, const ScExpr *e, uint32_t local) {
    if (local == SC_LOCAL_NONE || e->ty == nullptr || !sc_type_is_owned(e->ty)) return;
    const ScTemporaryDrop *plan = sc_selected_owner(e);
    if (plan == nullptr) return;
    ScOwnerTemp *temp = sc_arena_alloc(lc->arena, ScOwnerTemp);
    *temp = (ScOwnerTemp){ .plan = plan, .local = local, .next = lc->owners };
    lc->owners = temp;
}

/* Drop the fields beside the one that moved out of a temporary record. */
static void sc_drop_beside(ScLowerCtx *lc, const ScTemporaryDrop *plan, ScMirPlace place, const ScType *type,
                           size_t depth, ScSpan span) {
    const ScStructInfo *record = type->record;
    for (size_t i = record->field_count; i-- > 0;) {
        const ScStructField *field = &record->fields[i];
        if (!sc_type_is_owned(field->type)) continue;
        ScMirPlace member = sc_ref_project(lc, place, (uint32_t)i);
        if (field->name == plan->moved[depth - 1]) {
            if (depth > 1) sc_drop_beside(lc, plan, member, field->type, depth - 1, span);
            continue;
        }
        ScExitAction *action = sc_arena_alloc(lc->arena, ScExitAction);
        *action = (ScExitAction){ .kind = SC_EXIT_DROP, .name = plan->storage, .type = field->type };
        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DROP, .span = span, .dst = member, .exit_action = action });
    }
}

/* The full expression ends here: drop its temporaries, last created first. A
 * borrow of one that is still used afterwards is then reported there. */
static void sc_end_full_expr(ScLowerCtx *lc, ScSpan span) {
    for (const ScOwnerTemp *temp = lc->owners; temp != nullptr; temp = temp->next) {
        ScMirPlace place = sc_place_local(temp->local);
        if (temp->plan->moved_depth != 0) {
            sc_drop_beside(lc, temp->plan, place, temp->plan->type, temp->plan->moved_depth, span);
        } else {
            sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DROP, .span = span, .dst = place, .exit_action = temp->plan->action });
        }
    }
    lc->owners = nullptr;
}


/* The guarded global that a place is in, or null. What a pointer or a slice in it
 * refers to is another object. */
static const ScExpr *sc_guarded_root(const ScLowerCtx *lc, const ScExpr *place) {
    while (true) {
        const bool is_arrow = place->kind == SC_EXPR_MEMBER && place->member.is_arrow;
        const enum MirTypeKind base_ty_kind = place->kind == SC_EXPR_MEMBER
            ? (enum MirTypeKind)place->member.base->ty->kind
            : place->kind == SC_EXPR_INDEX ? (enum MirTypeKind)place->index.base->ty->kind : MIR_TY_ERROR;
        if (!mir_guarded_root_peel((enum MirExprKind)place->kind, is_arrow, base_ty_kind)) break;
        place = place->kind == SC_EXPR_MEMBER ? place->member.base : place->index.base;
    }
    const uint32_t local_id = place->kind == SC_EXPR_IDENT ? sc_lookup_var(lc, place->ident) : SC_LOCAL_NONE;
    return mir_guarded_root_ok((enum MirExprKind)place->kind, place->required_guard, local_id) ? place : nullptr;
}

/* A place is read or written here. */
static void sc_lock_need(ScLowerCtx *lc, const ScExpr *place) {
    const ScExpr *root = sc_guarded_root(lc, place);
    if (root != nullptr) sc_mir_lock(lc, SC_LOCK_NEED, root->span, SC_LOCAL_NONE, root->required_guard);
}

/* `reference` now refers to a place, or to what the slice in it refers to. */
static void sc_lock_lend(ScLowerCtx *lc, const ScExpr *place, uint32_t reference, ScSpan span) {
    const ScExpr *root = sc_guarded_root(lc, place);
    if (root == nullptr) return;
    if (place->ty->kind != SC_TY_SLICE) sc_mir_lock(lc, SC_LOCK_NEED, span, SC_LOCAL_NONE, root->required_guard);
    sc_mir_lock(lc, SC_LOCK_LEND, span, reference, root->required_guard);
}

/* A guard that goes into a field, an element or a global is not followed there. */
static void sc_lock_give(ScLowerCtx *lc, uint32_t value, const ScType *type, ScSpan span) {
    const bool is_guard = type != nullptr && type->kind == SC_TY_STRUCT && type->record->is_lock_guard;
    if (is_guard) sc_mir_lock(lc, SC_LOCK_GIVE, span, value, SC_SYM_NONE);
}

static bool sc_is_compound_assign(const ScExpr *e) {
    return e->kind == SC_EXPR_BINARY && mir_is_compound_assign((enum MirTokKind)e->binary.op);
}

/* An assignment writes its target, and may put a guard where it is not followed. */
static void sc_lock_assign(ScLowerCtx *lc, const ScExpr *e, uint32_t value) {
    const ScExpr *lhs = e->binary.lhs;
    sc_lock_need(lc, lhs);
    const uint32_t lhs_local = lhs->kind == SC_EXPR_IDENT ? sc_lookup_var(lc, lhs->ident) : SC_LOCAL_NONE;
    const struct MirLockStepsOut plan = mir_lock_steps_plan((struct MirLockStepsIn){
        .expr_kind = MIR_EXPR_BINARY,
        .op = (enum MirTokKind)e->binary.op,
        .lhs_kind = (enum MirExprKind)lhs->kind,
        .lhs_local = lhs_local,
    });
    if (plan.assign_needs_give) sc_lock_give(lc, value, lhs->ty, e->span);
}

/* A call of the language's own lock functions. */
static void sc_lock_call(ScLowerCtx *lc, const ScExpr *e, uint32_t result) {
    struct MirLockCallIn in = {
        .builtin = (enum MirBuiltinKind)sc_call_builtin(e),
        .mutex_local = SC_LOCAL_NONE,
    };
    if (e->call.arg_count > 0 && e->call.args[0] != nullptr) {
        const ScExpr *arg = e->call.args[0];
        in.has_arg0 = true;
        in.arg0_kind = (enum MirExprKind)arg->kind;
        if (arg->kind == SC_EXPR_UNARY) {
            in.arg0_unary_op = (enum MirTokKind)arg->unary.op;
            if (arg->unary.op == SC_TOK_AMP && arg->unary.operand != nullptr) {
                const ScExpr *mutex = arg->unary.operand;
                in.has_mutex_expr = true;
                in.mutex_kind = (enum MirExprKind)mutex->kind;
                if (mutex->kind == SC_EXPR_IDENT) {
                    in.mutex_sym = mutex->ident;
                    in.mutex_local = sc_lookup_var(lc, mutex->ident);
                }
            }
        }
    }
    const struct MirLockCallOut plan = mir_lock_call_plan(in);
    if (!plan.emit) return;
    sc_mir_lock(lc, (ScMirLockKind)plan.kind, e->span, result, plan.mutex_sym);
}

/* `e` was evaluated and gave `result`: what that did to locks. */
static void sc_lock_steps(ScLowerCtx *lc, const ScExpr *e, uint32_t result) {
    struct MirLockStepsIn in = {
        .expr_kind = (enum MirExprKind)e->kind,
        .lhs_local = SC_LOCAL_NONE,
    };
    if (e->kind == SC_EXPR_BINARY) {
        in.op = (enum MirTokKind)e->binary.op;
        in.lhs_kind = (enum MirExprKind)e->binary.lhs->kind;
    } else if (e->kind == SC_EXPR_UNARY) {
        in.op = (enum MirTokKind)e->unary.op;
    }
    switch (mir_lock_steps_plan(in).action) {
        case MIR_LOCK_ACT_NEED_SELF:
            sc_lock_need(lc, e);
            break;
        case MIR_LOCK_ACT_NEED_TAKE:
            sc_lock_need(lc, e->take.place);
            break;
        case MIR_LOCK_ACT_LEND_SUBSLICE:
            sc_lock_lend(lc, e->subslice.base, result, e->span);
            break;
        case MIR_LOCK_ACT_ASSIGN:
            sc_lock_assign(lc, e, result);
            break;
        case MIR_LOCK_ACT_CALL:
            sc_lock_call(lc, e, result);
            break;
        case MIR_LOCK_ACT_LEND_UNARY:
            sc_lock_lend(lc, e->unary.operand, result, e->span);
            break;
        case MIR_LOCK_ACT_NEED_UNARY:
            sc_lock_need(lc, e->unary.operand);
            break;
        case MIR_LOCK_ACT_NONE:
            break;
    }
}

static uint32_t sc_lower_expr(ScLowerCtx *lc, const ScExpr *e, ScType *expected_ty, bool allow_move) {
    if (e == nullptr || !sc_recursion_enter(lc->diag, e->span)) return SC_LOCAL_NONE;
    bool is_callee = e == lc->callee;
    const ScExpr *outer_callee = lc->callee;
    ScPendingAssign *outer_assign = lc->assign;
    ScPendingAssign assign = { .expr = e, .outer = outer_assign };
    bool is_value = outer_assign != nullptr && outer_assign->expr->binary.rhs == e;
    lc->callee = nullptr;
    lc->assign = nullptr;
    if (is_value && !outer_assign->retarget) {
        sc_hold_owners(lc, outer_assign);
        /* `place += value` reads the place before the value and writes it after. */
        if (sc_is_compound_assign(outer_assign->expr)) sc_lock_need(lc, outer_assign->expr->binary.lhs);
    }
    if (sc_is_compound_assign(e) && e->binary.lhs->kind == SC_EXPR_IDENT) sc_lock_need(lc, e->binary.lhs);
    if (e->kind == SC_EXPR_CALL && sc_call_plan(e).through_pointer) {
        lc->callee = e->call.callee;
    } else if (e->kind == SC_EXPR_BINARY && sc_is_assign_tok(e->binary.op)) {
        const ScExpr *lhs = e->binary.lhs;
        bool has_select = sc_place_select(lhs) != nullptr;
        if (e->binary.overwrite == nullptr && lhs->kind != SC_EXPR_IDENT) {
            assign.retarget = sc_assign_value_first(e) || (has_select && !sc_has_effects(lhs));
            lc->assign = &assign;
        }
        sc_expect_select(lc, lhs, !assign.retarget);
    } else {
        sc_expect_selects(lc, e, expected_ty);
    }
    uint32_t first_block = lc->fn->block_count;
    ++lc->expr_depth;
    uint32_t result = sc_lower_expr_impl(lc, e, expected_ty, allow_move);
    --lc->expr_depth;
    lc->callee = outer_callee;
    lc->assign = outer_assign;
    if (e->kind == SC_EXPR_TERNARY && e->ty != nullptr && e->ty->kind == SC_TY_ARRAY) {
        sc_borrow_selected(lc, e, result, first_block);
    }
    sc_check_evaluated(lc, e, result);
    sc_lock_steps(lc, e, result);
    if (is_callee && result != SC_LOCAL_NONE) {
        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NULL_CHECK, .span = e->span, .src = sc_place_local(result) });
    }
    sc_keep_owner(lc, e, result);
    if (is_value) sc_finish_value(lc, outer_assign);
    if (assign.retarget && e->binary.op == SC_TOK_EQ && sc_type_contains_reference(e->binary.lhs->ty)) {
        sc_mir_ref(lc, SC_REF_STORE, e->span, assign.storage, sc_place_local(result));
    }
    if (lc->expr_depth == 0) lc->selects = nullptr;
    /* `argv[i]` read as bytes views storage that lives as long as the program. */
    if (e->kind == SC_EXPR_INDEX && e->index.crt_argc != nullptr && e->ty != nullptr && e->ty->kind == SC_TY_SLICE) {
        sc_mir_ref(lc, SC_REF_ADDRESS, e->span, sc_place_local(result), sc_place_local(SC_LOCAL_NONE));
    }
    if (lc->expr_depth == 0) sc_end_full_expr(lc, e->span);
#ifdef SC_VERIFY_CONDITION
    sc_verify_expression(lc->fn, lc->cur_block, e, result);
#endif
    sc_recursion_leave(lc->diag);
    return result;
}

static ScMirPlace sc_ref_project(ScLowerCtx *lc, ScMirPlace place, uint32_t field) {
    ScMirFieldPath *path = sc_arena_alloc(lc->arena, ScMirFieldPath);
    *path = (ScMirFieldPath){ .field = field, .parent = place.ref_path };
    place.ref_path = path;
    place.has_index |= field == SC_FIELD_ELEMENT;
    return place;
}

static ScMirPlace sc_ref_member(ScLowerCtx *lc, ScMirPlace place, const ScExpr *e) {
    const ScType *type = e->member.base->ty;
    if (e->member.is_arrow) type = type->ptr.inner;
    if (type->kind != SC_TY_STRUCT) return place;
    for (uint32_t i = 0; i < type->record->field_count; ++i) {
        if (type->record->fields[i].name == e->member.field) return sc_ref_project(lc, place, i);
    }
    return place;
}

static void sc_ref_use(ScLowerCtx *lc, uint32_t local, ScSpan span) {
    sc_mir_ref(lc, SC_REF_USE, span, sc_place_local(SC_LOCAL_NONE), sc_place_local(local));
}

static uint32_t sc_ref_snapshot(ScLowerCtx *lc, uint32_t local, ScSpan span) {
    if (local >= lc->fn->local_count) return local;
    const ScMirLocal *src = &lc->fn->locals[local];
    if (src->is_temp || !sc_type_contains_reference(src->type)) return local;
    uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, src->type, span, false, true);
    sc_mir_ref(lc, SC_REF_COPY, span, sc_place_local(tmp), sc_place_local(local));
    return tmp;
}

/* Lower the address of an lvalue. A dereferenced place names the value that
 * supplies its backing storage, even when that value is itself an expression. */
static ScMirPlace sc_ref_place(ScLowerCtx *lc, const ScExpr *e);
static ScMirPlace sc_ref_projected_place(ScLowerCtx *lc, const ScExpr *e, const ScMirPlace *array);

static ScMirPlace sc_ref_pointee(const ScLowerCtx *lc, uint32_t local) {
    if (local >= lc->fn->local_count) return sc_place_local(SC_STORAGE_UNKNOWN);
    ScMirPlace place = sc_place_local(local);
    place.has_deref = !sc_type_is_owned(lc->fn->locals[local].type);
    return place;
}

/* `n->v` reads an owner without moving it, so its evaluated value is only a
 * view. What the owner points to lives as long as the place it was read from. */
static void sc_read_owner(ScLowerCtx *lc, const ScExpr *e, ScMirPlace place) {
    if (e->ty == nullptr || !sc_type_is_owned(e->ty)) return;
    lc->owner_read = e;
    lc->owner_place = place;
}

static ScMirPlace sc_ref_indirect(ScLowerCtx *lc, const ScExpr *e) {
    uint32_t local = sc_lower_expr(lc, e, nullptr, false);
    if (e->ty != nullptr && e->ty->kind == SC_TY_PTR && e->ty->ptr.is_nullable &&
        sc_type_contains_owning_array(e->ty->ptr.inner)) {
        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NULL_CHECK, .span = e->span, .src = sc_place_local(local) });
    }
    if (lc->owner_read == e) return lc->owner_place;
    return sc_ref_pointee(lc, sc_ref_snapshot(lc, local, e->span));
}

static ScMirPlace sc_ref_array(ScLowerCtx *lc, const ScExpr *e) {
    if (e->is_array_param || e->kind == SC_EXPR_TERNARY) return sc_ref_indirect(lc, e);
    return sc_ref_place(lc, e);
}

static ScMirPlace sc_ref_place_impl(ScLowerCtx *lc, const ScExpr *e, const ScMirPlace *array) {
    switch (e->kind) {
        case SC_EXPR_IDENT:
            return sc_place_local(sc_lookup_var(lc, e->ident));
        case SC_EXPR_STR:
            return sc_place_local(SC_LOCAL_NONE);
        case SC_EXPR_UNARY:
            if (e->unary.op == SC_TOK_STAR) {
                if (array != nullptr && e->unary.operand->kind == SC_EXPR_IDENT) {
                    sc_ref_use(lc, array->local, e->unary.operand->span);
                    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NULL_CHECK,
                        .span = e->span, .src = sc_place_local(array->local) });
                    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_READ_PLACE,
                        .span = e->span, .src = *array });
                    return sc_ref_pointee(lc, sc_ref_snapshot(lc, array->local, e->span));
                }
                return sc_ref_indirect(lc, e->unary.operand);
            }
            break;
        case SC_EXPR_INDEX: {
            const ScExpr *base = e->index.base;
            ScMirPlace place = base->ty->kind == SC_TY_ARRAY
                ? sc_ref_array(lc, base) : sc_ref_indirect(lc, base);
            (void)sc_lower_expr(lc, e->index.index, nullptr, false);
            return sc_ref_project(lc, place, SC_FIELD_ELEMENT);
        }
        case SC_EXPR_MEMBER: {
            sc_check_variant(lc, e);
            if (array != nullptr) {
                const ScType *record = e->member.base->ty;
                if (e->member.is_arrow) record = record->ptr.inner;
                if (record->kind != SC_TY_STRUCT || record->record->is_union || record->record->is_tagged_union) {
                    array = nullptr;
                }
            }
            ScMirPlace place;
            if (!e->member.is_arrow) {
                place = sc_ref_projected_place(lc, e->member.base, array);
            } else if (array != nullptr && e->member.base->kind == SC_EXPR_IDENT) {
                /* Computing a projected address reads this field, not the whole
                 * pointee. Keep the pointer use for lifetime checks and the
                 * projected read for overlap and move checks. */
                sc_ref_use(lc, array->local, e->member.base->span);
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NULL_CHECK,
                    .span = e->span, .src = sc_place_local(array->local) });
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_READ_PLACE,
                    .span = e->span, .src = *array });
                place = sc_ref_pointee(lc, sc_ref_snapshot(lc, array->local, e->span));
            } else {
                place = sc_ref_indirect(lc, e->member.base);
            }
            return sc_ref_member(lc, place, e);
        }
        default:
            break;
    }
    uint32_t value = sc_lower_expr(lc, e, nullptr, false);
    if (e->kind == SC_EXPR_INIT_LIST || (e->ty != nullptr && e->ty->kind == SC_TY_STRUCT)) return sc_place_local(value);
    return sc_place_local(SC_STORAGE_UNKNOWN);
}

static ScMirPlace sc_ref_projected_place(ScLowerCtx *lc, const ScExpr *e, const ScMirPlace *array) {
    if (!sc_recursion_enter(lc->diag, e->span)) return sc_place_local(SC_STORAGE_UNKNOWN);
    ScMirPlace place = sc_ref_place_impl(lc, e, array);
    sc_recursion_leave(lc->diag);
    return place;
}

static ScMirPlace sc_ref_place(ScLowerCtx *lc, const ScExpr *e) {
    return sc_ref_projected_place(lc, e, nullptr);
}

/* Only a chain of ordinary fields through one named pointer can reuse
 * its holder as the base. Other expressions need normal evaluation. */
static bool sc_named_field_read(const ScLowerCtx *lc, const ScExpr *e, ScMirPlace *out) {
    const ScExpr *part = e;
    while (part->kind == SC_EXPR_MEMBER) {
        const ScType *type = part->member.base->ty;
        if (part->member.is_arrow) type = type->ptr.inner;
        if (type->kind != SC_TY_STRUCT || type->record->is_union || type->record->is_tagged_union) return false;
        if (part->member.is_arrow) {
            return part->member.base->kind == SC_EXPR_IDENT && sc_extract_place(lc, e, out) &&
                   out->local < lc->fn->local_count && out->field_depth != 0;
        }
        part = part->member.base;
    }
    return part->kind == SC_EXPR_UNARY && part->unary.op == SC_TOK_STAR &&
           part->unary.operand->kind == SC_EXPR_IDENT && sc_extract_place(lc, e, out) &&
           out->local < lc->fn->local_count && out->field_depth != 0;
}

/* An access through a reference uses the evaluated value that supplied the
 * address, wherever it was read from, such as `h.k` in `h.k[0].a`. */
static void sc_use_holder(ScLowerCtx *lc, ScMirPlace storage, ScSpan span) {
    if (!storage.has_deref || storage.local >= lc->fn->local_count) return;
    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_READ, .span = span, .src = sc_place_local(storage.local) });
}

/* The last reference the place `e` is reached through: `h.k` in `h.k[0].a`.
 * What an owner points to belongs to the place that holds the owner. */
static const ScExpr *sc_place_holder(const ScExpr *e) {
    while (true) {
        const ScExpr *base = e->kind == SC_EXPR_MEMBER ? e->member.base
            : e->kind == SC_EXPR_INDEX ? e->index.base
            : e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_STAR ? e->unary.operand : nullptr;
        if (base == nullptr || sc_type_is_reference(base->ty)) return base;
        e = base;
    }
}

/* Whether a write to `e` already names the reference it goes through. */
static bool sc_holder_named(const ScExpr *e) {
    const ScExpr *holder = sc_place_holder(e);
    return holder != nullptr && holder->kind == SC_EXPR_IDENT;
}

/* `place` names `e` by its path from a variable. When that path loads a
 * reference on the way, a borrow of `e` also depends on the loaded value:
 * return `e` as seen from it. */
static const ScMirPlace *sc_borrow_through(ScLowerCtx *lc, const ScExpr *e, ScMirPlace place, ScMirPlace storage) {
    ScMirPlace holder = {};
    if (!storage.has_deref || storage.local >= lc->fn->local_count || storage.local == place.local) return nullptr;
    const ScExpr *loaded = sc_place_holder(e);
    if (loaded == nullptr || loaded->kind == SC_EXPR_IDENT || !sc_extract_place(lc, loaded, &holder)) return nullptr;
    ScMirPlace *through = sc_arena_alloc(lc->arena, ScMirPlace);
    *through = sc_place_local(storage.local);
    const struct MirBorrowThroughIn in = {
        .local_count = lc->fn->local_count,
        .storage_local = storage.local,
        .storage_has_deref = storage.has_deref,
        .place_local = place.local,
        .place_field_depth = place.field_depth,
        .place_overlap_at = place.overlap_at,
        .place_has_index = place.has_index,
        .has_holder = true,
        .holder_kind = (enum MirExprKind)loaded->kind,
        .holder_extracted = true,
        .holder_field_depth = holder.field_depth,
    };
    const struct MirBorrowThroughOut out = mir_borrow_through_project(
        in,
        (sc_slice_c_uint32_t){ .ptr = place.fields, .len = SC_MAX_PLACE_DEPTH },
        (sc_slice_uint32_t){ .ptr = through->fields, .len = SC_MAX_PLACE_DEPTH });
    through->field_depth = out.field_depth;
    through->overlap_at = out.overlap_at;
    through->has_deref = out.has_deref;
    through->has_index = out.has_index;
    return through;
}

/* A write to `e` through a reference loaded on its path also writes what that
 * reference refers to, whichever way another borrow reached it. */
static void sc_write_through(ScLowerCtx *lc, const ScExpr *e, ScMirPlace place, ScMirPlace storage, ScSpan span) {
    const ScMirPlace *through = sc_borrow_through(lc, e, place, storage);
    if (through == nullptr) return;
    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_WRITE, .span = span, .dst = *through, .src = storage });
}

/* Structural extraction cannot name a pointer or slice returned by a call. Its
 * evaluated holder is still available. Keep the full reference path for
 * region analysis and use a conservative root for borrow conflicts. */
static bool sc_computed_pointer(const ScLowerCtx *lc, ScMirPlace storage, ScMirPlace *out) {
    if (!storage.has_deref || storage.local >= lc->fn->local_count) return false;
    const ScType *holder = lc->fn->locals[storage.local].type;
    if (holder->kind != SC_TY_PTR && !(holder->kind == SC_TY_SLICE && !sc_type_is_owned(holder))) return false;
    *out = sc_place_local(storage.local);
    out->has_deref = true;
    out->has_index = storage.has_index;
    return true;
}

/* A place without a name, as seen from the value evaluated for its base. */
static ScMirPlace sc_computed_place(ScMirPlace storage) {
    const struct MirPlaceCore c = mir_computed_place((struct MirPlaceCore){
        .local = storage.local,
        .field_depth = storage.field_depth,
        .overlap_at = storage.overlap_at,
        .has_deref = storage.has_deref,
        .has_index = storage.has_index,
    });
    ScMirPlace place = sc_place_local(c.local);
    place.has_deref = c.has_deref;
    place.has_index = c.has_index;
    return place;
}

/* `&place` or `base[lo..hi]` whose place has no name, such as `f(&x)->a`. It
 * borrows through the value that was evaluated for its base, so the result
 * keeps that value's loans, and dropping a temporary owner invalidates it. */
static void sc_borrow_computed(ScLowerCtx *lc, ScMirPlace storage, uint32_t result, bool is_mut, ScSpan span) {
    if (storage.local >= lc->fn->local_count) {
        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = span, .dst = sc_place_local(result),
                                    .src = sc_place_local(SC_LOCAL_NONE) });
        return;
    }
    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_BORROW, .span = span, .dst = sc_place_local(result),
                                .src = sc_computed_place(storage), .is_mut = is_mut });
}

static uint32_t sc_lower_expr_impl(ScLowerCtx *lc, const ScExpr *e, ScType *expected_ty, bool allow_move) {
    ScType *ty = e->ty != nullptr ? e->ty : lc->sema->ty_i32;

    switch (e->kind) {
        case SC_EXPR_INT:
        case SC_EXPR_FLOAT:
        case SC_EXPR_BOOL:
        case SC_EXPR_CHAR:
        case SC_EXPR_STR:
        case SC_EXPR_NULLPTR:
        case SC_EXPR_TYPE_QUERY:
        case SC_EXPR_SIZEOF_EXPR: {
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            sc_mir_emit(lc, (ScMirStmt){
                .kind = SC_MIR_INIT,
                .span = e->span,
                .dst = sc_place_local(tmp),
                .src = sc_place_local(SC_LOCAL_NONE),
            });
            if (e->kind == SC_EXPR_STR) {
                sc_mir_ref(lc, SC_REF_ADDRESS, e->span, sc_place_local(tmp), sc_place_local(SC_LOCAL_NONE));
            }
            return tmp;
        }
        case SC_EXPR_IDENT: {
            uint32_t id = sc_lookup_var(lc, e->ident);
            if (id == SC_LOCAL_NONE) {
                if (!sc_type_is_reference(ty)) return SC_LOCAL_NONE;
                uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = e->span, .dst = sc_place_local(tmp), .src = sc_place_local(SC_LOCAL_NONE) });
                sc_mir_ref(lc, SC_REF_ADDRESS, e->span, sc_place_local(tmp), sc_place_local(SC_LOCAL_NONE));
                return tmp;
            }
            if (ty->kind != SC_TY_ARRAY && sc_type_contains_reference(ty)) sc_ref_use(lc, id, e->span);
            if (allow_move && ty->kind != SC_TY_ARRAY && sc_type_is_owned(lc->fn->locals[id].type)) {
                /* Reading an _Owned variable in a move position transfers ownership */
                uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = SC_MIR_MOVE,
                    .span = e->span,
                    .dst = sc_place_local(tmp),
                    .src = sc_place_local(id),
                    .origin = (ScExpr *)e, /* the move checker marks its drop flag */
                });
                return tmp;
            }
            /* Reading a non-owned variable */
            sc_mir_emit(lc, (ScMirStmt){
                .kind = SC_MIR_READ_PLACE,
                .span = e->span,
                .src = sc_place_local(id),
            });
            return id;
        }
        case SC_EXPR_TAKE: {
            ScMirPlace pl = {};
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            ScMirPlace storage;
            if (sc_place_has_index(e->take.place)) {
                (void)sc_lower_expr(lc, e->take.place, nullptr, false);
                storage = lc->owner_read == e->take.place ? lc->owner_place : sc_place_local(SC_STORAGE_UNKNOWN);
            } else {
                storage = sc_ref_place(lc, e->take.place);
            }
            if (sc_extract_place(lc, e->take.place, &pl)) {
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = SC_MIR_TAKE,
                    .span = e->span,
                    .dst = sc_place_local(tmp),
                    .src = pl,
                });
                if (pl.has_deref) {
                    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_WRITE, .span = e->span, .dst = pl, .src = storage });
                }
                sc_write_through(lc, e->take.place, pl, storage, e->span);
            } else if (sc_computed_pointer(lc, storage, &pl)) {
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_WRITE, .span = e->span, .dst = pl, .src = storage });
            }
            return tmp;
        }
        case SC_EXPR_UNARY: {
            if (e->unary.op == SC_TOK_AMP) {
                const ScExpr *operand = e->unary.operand;
                ScMirPlace field = {};
                bool projected = operand->kind == SC_EXPR_MEMBER && operand->member.is_arrow &&
                    operand->member.base->kind == SC_EXPR_IDENT && sc_extract_place(lc, operand, &field) &&
                    field.local < lc->fn->local_count && field.field_depth > 0;
                ScMirPlace storage = sc_ref_projected_place(lc, operand, projected ? &field : nullptr);
                ScMirPlace pl = {};
                uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
                bool want_mut = !sc_type_is_mutex(operand->ty);
                if (expected_ty != nullptr && expected_ty->kind == SC_TY_PTR &&
                    expected_ty->ptr.inner->is_const) {
                    want_mut = false;
                }
                if (ty->kind == SC_TY_PTR && ty->ptr.inner->is_const) {
                    want_mut = false;
                }
                if (sc_extract_place(lc, e->unary.operand, &pl)) {
                    /* Borrowing a place requires the place to be initialized */
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_READ_PLACE,
                        .span = e->span,
                        .src = pl,
                    });
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_BORROW,
                        .span = e->span,
                        .dst = sc_place_local(tmp),
                        .src = pl,
                        .is_mut = want_mut,
                        .through = sc_borrow_through(lc, operand, pl, storage),
                    });
                } else {
                    sc_borrow_computed(lc, storage, tmp, want_mut, e->span);
                }
                sc_mir_ref(lc, SC_REF_ADDRESS, e->span, sc_place_local(tmp), storage);
                return tmp;
            }
            if (e->unary.op == SC_TOK_STAR) {
                sc_reject_move_behind_pointer(lc, e, ty, allow_move);
                uint32_t ptr_loc = sc_lower_expr(lc, e->unary.operand, nullptr, false);
                if (ptr_loc != SC_LOCAL_NONE) {
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_NULL_CHECK,
                        .span = e->span,
                        .src = sc_place_local(ptr_loc),
                    });
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_DEREF_READ,
                        .span = e->span,
                        .src = { .local = ptr_loc, .has_deref = true },
                    });
                }
                uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = SC_MIR_INIT,
                    .span = e->span,
                    .dst = sc_place_local(tmp),
                    .src = sc_place_local(SC_LOCAL_NONE),
                });
                if (sc_type_is_owned(ty)) sc_read_owner(lc, e, sc_ref_pointee(lc, sc_ref_snapshot(lc, ptr_loc, e->span)));
                if (sc_type_contains_reference(ty)) {
                    sc_mir_ref(lc, SC_REF_LOAD, e->span, sc_place_local(tmp), sc_ref_pointee(lc, ptr_loc));
                    sc_ref_use(lc, tmp, e->span);
                }
                return tmp;
            }
            if (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) {
                /* Place extraction is structural. Evaluate index expressions and
                 * pointer-producing operands once before the outer update. */
                ScMirPlace storage = sc_ref_place(lc, e->unary.operand);
                ScMirPlace pl = {};
                if (sc_extract_place(lc, e->unary.operand, &pl)) {
                    sc_use_holder(lc, storage, e->span);
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_READ_PLACE,
                        .span = e->span,
                        .src = pl,
                    });
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_WRITE_PLACE,
                        .span = e->span,
                        .dst = pl,
                        .src = sc_place_local(SC_LOCAL_NONE),
                    });
                    if (pl.has_deref) {
                        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_WRITE, .span = e->span, .dst = pl, .src = storage });
                        sc_write_through(lc, e->unary.operand, pl, storage, e->span);
                    }
                }
                else if (sc_computed_pointer(lc, storage, &pl)) {
                    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NULL_CHECK, .span = e->span,
                        .src = sc_place_local(pl.local) });
                    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_WRITE, .span = e->span,
                        .dst = pl, .src = storage });
                }
                uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = e->span, .dst = sc_place_local(tmp), .src = sc_place_local(SC_LOCAL_NONE) });
                return tmp;
            }
            (void)sc_lower_expr(lc, e->unary.operand, nullptr, false);
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = e->span, .dst = sc_place_local(tmp), .src = sc_place_local(SC_LOCAL_NONE) });
            return tmp;
        }
        case SC_EXPR_BINARY: {
            if (e->binary.op == SC_TOK_EQ) {
                bool is_ref = sc_type_contains_reference(e->binary.lhs->ty);
                bool indexed_drop = e->binary.overwrite != nullptr && sc_place_has_index(e->binary.lhs);
                /* ADR 0002: a replacement evaluates its RHS before the slot. */
                ScMirPlace storage = {};
                if (e->binary.overwrite == nullptr) storage = sc_ref_place(lc, e->binary.lhs);
                uint32_t rhs_loc = sc_lower_expr(lc, e->binary.rhs, e->binary.lhs->ty, true);
                sc_mir_store(lc, rhs_loc, e->binary.lhs->ty, e->binary.rhs->span);
                if (e->binary.overwrite != nullptr) storage = sc_ref_place(lc, e->binary.lhs);
                ScMirPlace lhs_pl = {};
                bool has_place = sc_extract_place(lc, e->binary.lhs, &lhs_pl) ||
                    sc_computed_pointer(lc, storage, &lhs_pl);
                /* The old element may only be read from a live owner, even
                 * if the new value just consumed that owner. */
                if (indexed_drop && has_place) {
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_READ_PLACE, .span = e->binary.lhs->span, .src = lhs_pl,
                    });
                }
                uint32_t captured = SC_LOCAL_NONE;
                if (e->binary.overwrite != nullptr) {
                    /* ADR 0002: whether the place still owns a value is decided
                     * here, after the right-hand side and before the write. A
                     * place behind a pointer or an index names no variable. */
                    bool tracked = has_place && !lhs_pl.has_deref && !lhs_pl.has_index;
                    if (is_ref) {
                        captured = sc_mir_add_local(lc, SC_SYM_NONE, e->binary.lhs->ty, e->span, false, true);
                        sc_mir_ref(lc, SC_REF_LOAD, e->span, sc_place_local(captured), storage);
                    }
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_DROP,
                        .span = e->span,
                        .dst = tracked ? lhs_pl : sc_place_local(SC_LOCAL_NONE),
                        .src = storage,
                        .exit_action = e->binary.overwrite,
                        .drop_phase = is_ref ? SC_MIR_DROP_CHECK_OLD : SC_MIR_DROP_COMPLETE,
                    });
                }
                if (has_place) {
                    if (!lhs_pl.has_deref || !sc_holder_named(e->binary.lhs)) sc_use_holder(lc, storage, e->span);
                    if (lhs_pl.has_deref) {
                        /* Writing through a pointer: `*p = v` or `p->f = v` */
                        sc_mir_emit(lc, (ScMirStmt){
                            .kind = SC_MIR_NULL_CHECK,
                            .span = e->binary.lhs->span,
                            .src = sc_place_local(lhs_pl.local),
                        });
                        sc_mir_emit(lc, (ScMirStmt){
                            .kind = SC_MIR_DEREF_WRITE,
                            .span = e->span,
                            .dst = lhs_pl, .src = storage,
                        });
                        sc_write_through(lc, e->binary.lhs, lhs_pl, storage, e->span);
                        /* A whole value stored through a pointer may replace a
                         * tagged union some pointer variable's test narrowed. */
                        const ScType *lt = e->binary.lhs->ty;
                        if (lt != nullptr && (lt->kind == SC_TY_STRUCT || lt->kind == SC_TY_ARRAY)) {
                            sc_mir_emit(lc, (ScMirStmt){
                                .kind = SC_MIR_RESET_TAG,
                                .span = e->span,
                                .dst = sc_place_local(SC_LOCAL_NONE),
                            });
                        }
                    } else {
                        sc_mir_emit(lc, (ScMirStmt){
                            .kind = SC_MIR_WRITE_PLACE,
                            .span = e->span,
                            .dst = lhs_pl,
                            .src = sc_place_local(rhs_loc),
                            .value_type = e->binary.lhs->ty,
                            .origin = (ScExpr *)e, /* the move checker marks its drop flag */
                        });
                        if (lhs_pl.field_depth == 0) {
                            sc_mir_emit(lc, (ScMirStmt){
                                .kind = SC_MIR_RESET_TAG,
                                .span = e->span,
                                .dst = lhs_pl,
                            });
                        }
                        if (rhs_loc != SC_LOCAL_NONE && lhs_pl.field_depth == 0 && !lhs_pl.has_index &&
                            (sc_type_is_mut_borrow(lc->fn->locals[rhs_loc].type) ||
                             sc_type_is_shared_borrow(lc->fn->locals[rhs_loc].type))) {
                            sc_mir_emit(lc, (ScMirStmt){
                                .kind = SC_MIR_COPY_BORROW,
                                .span = e->span,
                                .dst = lhs_pl,
                                .src = sc_place_local(rhs_loc),
                            });
                        }
                    }
                }
                if (is_ref) {
                    sc_mir_ref(lc, SC_REF_STORE, e->span, storage, sc_place_local(rhs_loc));
                }
                if (captured != SC_LOCAL_NONE) {
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_DROP,
                        .span = e->span,
                        .dst = sc_place_local(SC_LOCAL_NONE),
                        .src = sc_place_local(captured),
                        .exit_action = e->binary.overwrite,
                        .drop_phase = SC_MIR_DROP_CAPTURED,
                    });
                }
                return rhs_loc;
            }
            if (e->binary.op == SC_TOK_AMPAMP || e->binary.op == SC_TOK_PIPEPIPE) {
                (void)sc_lower_expr(lc, e->binary.lhs, nullptr, false);
                uint32_t rhs = sc_mir_add_block(lc->fn);
                uint32_t done = sc_mir_add_block(lc->fn);
                bool conjunction = e->binary.op == SC_TOK_AMPAMP;
                sc_mir_term_condition(lc, e->binary.lhs, conjunction ? rhs : done, conjunction ? done : rhs);
                lc->cur_block = rhs;
                (void)sc_lower_expr(lc, e->binary.rhs, nullptr, false);
                sc_mir_term_goto(lc, done, e->span);
                lc->cur_block = done;
                uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = e->span, .dst = sc_place_local(tmp), .src = sc_place_local(SC_LOCAL_NONE) });
                return tmp;
            }
            /* Compound assignment (+=, -=, etc.) */
            if (sc_is_assign_tok(e->binary.op)) {
                ScMirPlace storage = sc_ref_place(lc, e->binary.lhs);
                (void)sc_lower_expr(lc, e->binary.rhs, nullptr, false);
                ScMirPlace lhs_pl = {};
                if (sc_extract_place(lc, e->binary.lhs, &lhs_pl) ||
                    sc_computed_pointer(lc, storage, &lhs_pl)) {
                    if (!lhs_pl.has_deref || !sc_holder_named(e->binary.lhs)) sc_use_holder(lc, storage, e->span);
                    if (lhs_pl.has_deref) {
                        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NULL_CHECK, .span = e->span, .src = sc_place_local(lhs_pl.local) });
                        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_WRITE, .span = e->span, .dst = lhs_pl, .src = storage });
                        sc_write_through(lc, e->binary.lhs, lhs_pl, storage, e->span);
                    } else {
                        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_READ_PLACE, .span = e->span, .src = lhs_pl });
                        sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_WRITE_PLACE, .span = e->span, .dst = lhs_pl,
                                                    .src = sc_place_local(SC_LOCAL_NONE) });
                    }
                }
                uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = e->span, .dst = sc_place_local(tmp), .src = sc_place_local(SC_LOCAL_NONE) });
                return tmp;
            }
            /* Strict left-to-right binary evaluation */
            (void)sc_lower_expr(lc, e->binary.lhs, nullptr, false);
            (void)sc_lower_expr(lc, e->binary.rhs, nullptr, false);
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = e->span, .dst = sc_place_local(tmp), .src = sc_place_local(SC_LOCAL_NONE) });
            return tmp;
        }
        case SC_EXPR_MEMBER: {
            bool indexed = sc_place_has_index(e);
            if (indexed) sc_reject_indexed_move(lc, e, ty, allow_move);
            uint32_t base_loc = SC_LOCAL_NONE;
            ScMirPlace storage = {};
            bool slice_member = e->member.base->ty->kind == SC_TY_SLICE;
            ScMirPlace field = {};
            bool projected = sc_named_field_read(lc, e, &field);
            if (projected) {
                sc_reject_move_behind_pointer(lc, e, ty, allow_move);
                storage = sc_ref_projected_place(lc, e, &field);
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_READ, .span = e->span, .src = field });
            } else if (e->member.is_arrow) {
                if (!indexed) sc_reject_move_behind_pointer(lc, e, ty, allow_move);
                sc_check_variant(lc, e);
                base_loc = sc_lower_expr(lc, e->member.base, nullptr, false);
                storage = sc_ref_pointee(lc, base_loc);
                if (base_loc != SC_LOCAL_NONE) {
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_NULL_CHECK,
                        .span = e->span,
                        .src = sc_place_local(base_loc),
                    });
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_DEREF_READ,
                        .span = e->span,
                        .src = { .local = base_loc, .has_deref = true },
                    });
                }
            } else if (slice_member) {
                base_loc = sc_lower_expr(lc, e->member.base, nullptr, false);
            } else {
                storage = sc_ref_place(lc, e->member.base);
                ScMirPlace pl = {};
                sc_check_variant(lc, e);
                if (sc_extract_place(lc, e, &pl)) {
                    /* An owned field read in a move position gives the field
                     * away: the move checker decides whether it may. */
                    if (pl.has_deref && !indexed) sc_reject_move_behind_pointer(lc, e, ty, allow_move);
                    bool moves = allow_move && sc_type_is_owned(ty) && !pl.has_deref && !indexed;
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = moves ? SC_MIR_MOVE : SC_MIR_READ_PLACE,
                        .span = e->span,
                        .src = pl,
                        .dst = sc_place_local(SC_LOCAL_NONE),
                    });
                }
                sc_use_holder(lc, storage, e->span);
            }
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = e->span, .dst = sc_place_local(tmp), .src = sc_place_local(SC_LOCAL_NONE) });
            if (!slice_member) sc_read_owner(lc, e, projected ? storage : sc_ref_member(lc, storage, e));
            if (sc_type_contains_reference(ty)) {
                if (slice_member) {
                    sc_mir_ref(lc, SC_REF_ADDRESS, e->span, sc_place_local(tmp), sc_ref_pointee(lc, base_loc));
                } else {
                    sc_mir_ref(lc, SC_REF_LOAD, e->span, sc_place_local(tmp),
                               projected ? storage : sc_ref_member(lc, storage, e));
                    sc_ref_use(lc, tmp, e->span);
                }
            }
            return tmp;
        }
        case SC_EXPR_INDEX: {
            sc_reject_indexed_move(lc, e, ty, allow_move);
            ScMirPlace base_pl = {};
            bool has_base = sc_extract_place(lc, e->index.base, &base_pl);
            if (has_base) {
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_READ_PLACE, .span = e->index.base->span, .src = base_pl });
                if (sc_index_plan(e, false).kind == SC_INDEX_CSTR && e->index.base->ty->ptr.is_nullable) {
                    sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_NULL_CHECK, .span = e->span, .src = base_pl });
                }
            }
            ScMirPlace storage = e->index.base->ty->kind == SC_TY_ARRAY
                ? sc_ref_array(lc, e->index.base) : sc_ref_indirect(lc, e->index.base);
            (void)sc_lower_expr(lc, e->index.index, nullptr, false);
            sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_BOUNDS_CHECK, .span = e->span });
            if (e->index.base->ty->kind == SC_TY_SLICE) {
                ScMirPlace access = has_base && e->index.base->kind == SC_EXPR_IDENT ? base_pl : storage;
                access.has_deref = true;
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_DEREF_READ, .span = e->span, .src = access });
            } else {
                sc_use_holder(lc, storage, e->span);
            }
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = e->span, .dst = sc_place_local(tmp), .src = sc_place_local(SC_LOCAL_NONE) });
            sc_read_owner(lc, e, sc_ref_project(lc, storage, SC_FIELD_ELEMENT));
            if (sc_type_contains_reference(ty)) {
                sc_mir_ref(lc, SC_REF_LOAD, e->span, sc_place_local(tmp), sc_ref_project(lc, storage, SC_FIELD_ELEMENT));
                sc_ref_use(lc, tmp, e->span);
            }
            return tmp;
        }
        case SC_EXPR_SUBSLICE: {
            const ScExpr *base = e->subslice.base;
            ScMirPlace base_pl = {};
            bool has_pl = sc_extract_place(lc, base, &base_pl);
            ScMirPlace storage;
            if (base->ty->kind != SC_TY_ARRAY) {
                storage = sc_ref_indirect(lc, base);
            } else if (has_pl && base_pl.has_deref && !base_pl.has_index && base->kind == SC_EXPR_MEMBER) {
                storage = sc_ref_projected_place(lc, base, &base_pl);
            } else {
                storage = sc_ref_array(lc, base);
            }
            (void)sc_lower_expr(lc, e->subslice.lo, nullptr, false);
            (void)sc_lower_expr(lc, e->subslice.hi, nullptr, false);
            sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_BOUNDS_CHECK, .span = e->span });
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            bool want_mut = (ty->kind == SC_TY_SLICE && !ty->slice.is_const_elem);
            if (expected_ty != nullptr && expected_ty->kind == SC_TY_SLICE && expected_ty->slice.is_const_elem) {
                want_mut = false;
            }
            if (has_pl) {
                if (base->ty->kind == SC_TY_SLICE && !sc_type_is_owned(base->ty)) base_pl = storage;
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = SC_MIR_BORROW,
                    .span = e->span,
                    .dst = sc_place_local(tmp),
                    .src = base_pl,
                    .is_mut = want_mut,
                    .through = sc_borrow_through(lc, base, base_pl, storage),
                });
            } else {
                sc_borrow_computed(lc, storage, tmp, want_mut, e->span);
            }
            sc_mir_ref(lc, SC_REF_ADDRESS, e->span, sc_place_local(tmp), storage);
            return tmp;
        }
        case SC_EXPR_TERNARY: {
            (void)sc_lower_expr(lc, e->ternary.cond, nullptr, false);
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            lc->fn->locals[tmp].is_array_view = ty->kind == SC_TY_ARRAY;
            uint32_t then_bb = sc_mir_add_block(lc->fn);
            uint32_t else_bb = sc_mir_add_block(lc->fn);
            uint32_t join_bb = sc_mir_add_block(lc->fn);
            sc_mir_term_condition(lc, e->ternary.cond, then_bb, else_bb);
            const ScExpr *branches[] = { e->ternary.then_expr, e->ternary.else_expr };
            const uint32_t blocks[] = { then_bb, else_bb };
            for (size_t i = 0; i < 2; ++i) {
                lc->cur_block = blocks[i];
                ScMirPlace storage = {};
                uint32_t value = SC_LOCAL_NONE;
                if (ty->kind == SC_TY_ARRAY) {
                    storage = sc_ref_array(lc, branches[i]);
                } else {
                    value = sc_lower_expr(lc, branches[i], expected_ty, allow_move);
                }
                sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = branches[i]->span,
                                            .dst = sc_place_local(tmp), .src = sc_place_local(value) });
                if (ty->kind != SC_TY_ARRAY && sc_type_contains_reference(ty)) {
                    sc_mir_ref(lc, SC_REF_COPY, branches[i]->span, sc_place_local(tmp), sc_place_local(value));
                } else if (ty->kind == SC_TY_ARRAY) {
                    sc_mir_ref(lc, SC_REF_ADDRESS, branches[i]->span, sc_place_local(tmp), storage);
                    sc_lock_lend(lc, branches[i], tmp, branches[i]->span);
                }
                sc_mir_term_goto(lc, join_bb, e->span);
            }
            lc->cur_block = join_bb;
            return tmp;
        }
        case SC_EXPR_CALL: {
            /* Strict left-to-right argument evaluation */
            uint32_t *arg_locs = nullptr;
            uint32_t *ref_args = nullptr;
            ScArgRead *outer_reads = lc->arg_reads;
            if (e->call.arg_count > 0) {
                arg_locs = sc_arena_alloc_array(lc->arena, uint32_t, e->call.arg_count);
                ref_args = sc_arena_alloc_array(lc->arena, uint32_t, e->call.arg_count);
            }
            ScType *callee_ty = e->call.callee->ty;
            bool direct = sc_call_target(e) != SC_SYM_NONE;
            if (callee_ty != nullptr && callee_ty->kind == SC_TY_PTR) {
                (void)sc_lower_expr(lc, e->call.callee, nullptr, false);
                callee_ty = callee_ty->ptr.inner;
            }
            for (size_t i = 0; i < e->call.arg_count; ++i) {
                ScType *param_ty = nullptr;
                if (callee_ty != nullptr && callee_ty->kind == SC_TY_FUNC &&
                    i < callee_ty->func.param_count) {
                    param_ty = callee_ty->func.params[i];
                }
                /* Two-phase borrow support: if arg 0 is `&x` for a mut param and later args exist */
                if (i == 0 && e->call.arg_count > 1 &&
                    e->call.args[i]->kind == SC_EXPR_UNARY &&
                    e->call.args[i]->unary.op == SC_TOK_AMP &&
                    param_ty != nullptr && sc_type_is_mut_borrow(param_ty)) {
                    ScMirPlace pl = {};
                    uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, param_ty,
                                                    e->call.args[i]->span, false, true);
                    if (sc_extract_place(lc, e->call.args[i]->unary.operand, &pl)) {
                        sc_mir_emit(lc, (ScMirStmt){
                            .kind = SC_MIR_BORROW,
                            .span = e->call.args[i]->span,
                            .dst = sc_place_local(tmp),
                            .src = pl,
                            .is_mut = true,
                            .is_two_phase = true,
                        });
                        sc_mir_ref(lc, SC_REF_ADDRESS, e->call.args[i]->span, sc_place_local(tmp),
                                   sc_ref_place(lc, e->call.args[i]->unary.operand));
                        sc_lock_lend(lc, e->call.args[i]->unary.operand, tmp, e->call.args[i]->span);
                    } else {
                        tmp = sc_lower_expr(lc, e->call.args[i], param_ty, false);
                    }
                    arg_locs[i] = tmp;
                    ref_args[i] = tmp;
                } else {
                    const ScExpr *arg = e->call.args[i];
                    if (arg->ty->kind == SC_TY_ARRAY && param_ty != nullptr &&
                        (param_ty->kind == SC_TY_PTR || param_ty->kind == SC_TY_ARRAY)) {
                        ScType *ptr = sc_arena_alloc(lc->arena, ScType);
                        *ptr = (ScType){ .kind = SC_TY_PTR, .ptr.inner = arg->ty->array.elem };
                        ScMirPlace storage = sc_ref_array(lc, arg);
                        uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ptr, arg->span, false, true);
                        ref_args[i] = tmp;
                        ScMirPlace array;
                        arg_locs[i] = SC_LOCAL_NONE;
                        bool named = sc_extract_place(lc, arg, &array);
                        if (!named) array = sc_computed_place(storage);
                        if (named || array.local < lc->fn->local_count) {
                            bool is_mut = sc_type_is_mut_borrow(param_ty);
                            sc_mir_emit(lc, (ScMirStmt){
                                .kind = SC_MIR_BORROW,
                                .span = arg->span,
                                .dst = sc_place_local(tmp),
                                .src = array,
                                .is_mut = is_mut,
                                .is_two_phase = is_mut && i == 0 && e->call.arg_count > 1,
                                .through = named ? sc_borrow_through(lc, arg, array, storage) : nullptr,
                            });
                            arg_locs[i] = tmp;
                        }
                        /* After the borrow, which resets the origin of tmp. */
                        sc_mir_ref(lc, SC_REF_ADDRESS, arg->span, sc_place_local(tmp), storage);
                        sc_lock_lend(lc, arg, tmp, arg->span);
                    } else {
                        bool arg_moves = (param_ty == nullptr) || sc_type_is_owned(param_ty);
                        uint32_t value = sc_lower_expr(lc, arg, param_ty, arg_moves);
                        sc_mir_store(lc, value, param_ty, arg->span);
                        arg_locs[i] = value;
                        ref_args[i] = sc_ref_snapshot(lc, value, arg->span);
                        if (ref_args[i] != value && sc_type_is_reference(lc->fn->locals[value].type)) sc_arg_read(lc, &arg_locs[i], ref_args[i]);
                    }
                }
            }
            for (ScArgRead *read = lc->arg_reads; read != outer_reads; read = read->next) {
                if (read->call_block != 0 || read->call_stmt != 0) continue; /* Of a call among the arguments. */
                read->call_block = lc->cur_block;
                read->call_stmt = lc->fn->blocks[lc->cur_block].stmt_count;
            }
            uint32_t ret_tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            ScSymId cname = direct ? e->call.callee->ident : SC_SYM_NONE;
            sc_mir_emit(lc, (ScMirStmt){
                .kind = SC_MIR_CALL,
                .span = e->span,
                .dst = sc_place_local(ret_tmp),
                .callee_name = cname,
                .callee_type = callee_ty,
                .call_args = arg_locs,
                .ref_args = ref_args,
                .call_arg_count = e->call.arg_count,
            });
            return ret_tmp;
        }
        case SC_EXPR_CAST:
        case SC_EXPR_BIT_CAST: {
            uint32_t src_loc = sc_lower_expr(lc, e->cast.expr, nullptr, allow_move);
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            if (src_loc != SC_LOCAL_NONE && sc_type_is_owned(ty)) {
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = SC_MIR_MOVE,
                    .span = e->span,
                    .dst = sc_place_local(tmp),
                    .src = sc_place_local(src_loc),
                });
            } else {
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = SC_MIR_INIT,
                    .span = e->span,
                    .dst = sc_place_local(tmp),
                    .src = sc_place_local(SC_LOCAL_NONE),
                });
            }
            if (sc_type_is_reference(ty)) {
                sc_mir_ref(lc, SC_REF_COPY, e->span, sc_place_local(tmp), sc_place_local(src_loc));
            }
            return tmp;
        }
        case SC_EXPR_INIT_LIST: {
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            ScMirPlace place = sc_place_local(tmp);
            sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_INIT, .span = e->span, .dst = place, .src = sc_place_local(SC_LOCAL_NONE) });
            if (sc_type_contains_reference(ty)) {
                sc_mir_ref(lc, SC_REF_ZERO, e->span, place, sc_place_local(SC_LOCAL_NONE));
            }
            for (size_t i = 0; i < e->init_list.count; ++i) {
                const ScInitItem *item = &e->init_list.items[i];
                ScMirPlace member = place;
                ScType *item_type = item->destination_type;
                if (ty->kind == SC_TY_STRUCT) {
                    size_t field = item->destination;
                    if (field >= ty->record->field_count) continue;
                    member = sc_ref_project(lc, place, (uint32_t)field);
                } else if (ty->kind == SC_TY_ARRAY) {
                    member = sc_ref_project(lc, place, SC_FIELD_ELEMENT);
                }
                uint32_t value = sc_lower_expr(lc, item->value, item_type, true);
                sc_mir_store(lc, value, item_type, item->span);
                sc_lock_give(lc, value, item_type, item->span);
                if (sc_type_contains_reference(item_type)) {
                    sc_mir_ref(lc, SC_REF_STORE, item->span, member, sc_place_local(value));
                }
            }
            return tmp;
        }
        case SC_EXPR_GENERIC: /* type checking must select and erase it */
            abort();
        case SC_EXPR_DROP_FREE: /* only in drop glue, which MIR never lowers */
            return SC_LOCAL_NONE;
        case SC_EXPR_ARENA_ALLOC: {
            uint32_t tmp = sc_mir_add_local(lc, SC_SYM_NONE, ty, e->span, false, true);
            sc_mir_emit(lc, (ScMirStmt){
                .kind = SC_MIR_BORROW,
                .span = e->span,
                .dst = sc_place_local(tmp),
                .src = sc_place_local(SC_LOCAL_NONE),
                .is_mut = true,
                .arena_region = e->arena_alloc.region,
            });
            return tmp;
        }
    }
    return SC_LOCAL_NONE;
}

static void sc_lower_stmt_impl(ScLowerCtx *lc, const ScStmt *s);

static void sc_lower_stmt(ScLowerCtx *lc, const ScStmt *s) {
    if (s == nullptr || !sc_recursion_enter(lc->diag, s->span)) return;
    sc_lower_stmt_impl(lc, s);
    sc_recursion_leave(lc->diag);
}

static void sc_lower_stmt_impl(ScLowerCtx *lc, const ScStmt *s) {
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            bool prev_unsafe = lc->in_unsafe;
            if (s->block.is_unsafe) lc->in_unsafe = lc->fn->has_unsafe = true;
            sc_enter_scope(lc);
            for (size_t i = 0; i < s->block.count; ++i) {
                sc_lower_stmt(lc, s->block.stmts[i]);
            }
            sc_lower_exit(lc, &s->exit, s->span);
            sc_leave_scope(lc);
            lc->in_unsafe = prev_unsafe;
            break;
        }
        case SC_STMT_VAR: {
            ScType *ty = s->var.resolved_type != nullptr ? s->var.resolved_type : lc->sema->ty_i32;
            uint32_t id = sc_mir_add_local(lc, s->var.name, ty, s->span, false, false);
            lc->fn->locals[id].is_static = s->var.is_static;
            if (s->var.init != nullptr) {
                uint32_t rhs = sc_lower_expr(lc, s->var.init, ty, true);
                sc_mir_store(lc, rhs, ty, s->var.init->span);
                if (rhs != SC_LOCAL_NONE && sc_type_is_owned(ty)) {
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_MOVE,
                        .span = s->span,
                        .dst = sc_place_local(id),
                        .src = sc_place_local(rhs),
                    });
                } else {
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_INIT,
                        .span = s->span,
                        .dst = sc_place_local(id),
                        .src = sc_place_local(rhs),
                    });
                    if (rhs != SC_LOCAL_NONE &&
                        (sc_type_is_mut_borrow(ty) || sc_type_is_shared_borrow(ty))) {
                        sc_mir_emit(lc, (ScMirStmt){
                            .kind = SC_MIR_COPY_BORROW,
                            .span = s->span,
                            .dst = sc_place_local(id),
                            .src = sc_place_local(rhs),
                        });
                    }
                }
                if (sc_type_contains_reference(ty)) {
                    sc_mir_ref(lc, SC_REF_STORE, s->span, sc_place_local(id), sc_place_local(rhs));
                }
            }
            sc_push_var(lc, s->var.name, id, s);
            break;
        }
        case SC_STMT_EXPR:
            (void)sc_lower_expr(lc, s->expr.expr, nullptr, false);
            break;
        case SC_STMT_IF: {
            (void)sc_lower_expr(lc, s->if_s.cond, nullptr, false);
            uint32_t null_loc = SC_LOCAL_NONE;
            bool is_neq = false;
            bool has_null_cmp = sc_match_null_cmp(lc, s->if_s.cond, &null_loc, &is_neq);
            uint32_t tag_loc = SC_LOCAL_NONE;
            int64_t tag_val = 0;
            bool has_tag_cmp = sc_match_tag_cmp(lc, s->if_s.cond, &tag_loc, &tag_val);

            uint32_t then_bb = sc_mir_add_block(lc->fn);
            uint32_t else_bb = sc_mir_add_block(lc->fn);
            uint32_t join_bb = sc_mir_add_block(lc->fn);

            sc_mir_term_condition(lc, s->if_s.cond, then_bb, else_bb);

            lc->cur_block = then_bb;
            if (has_null_cmp) {
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = is_neq ? SC_MIR_ASSUME_NONNULL : SC_MIR_ASSUME_NULL,
                    .span = s->if_s.cond->span,
                    .src = sc_place_local(null_loc),
                });
            }
            if (has_tag_cmp) {
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = SC_MIR_ASSUME_TAG,
                    .span = s->if_s.cond->span,
                    .src = sc_place_local(tag_loc),
                    .tag_val = tag_val,
                });
            }
            sc_lower_stmt(lc, s->if_s.then_br);
            sc_mir_term_goto(lc, join_bb, s->span);

            lc->cur_block = else_bb;
            if (has_null_cmp) {
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = is_neq ? SC_MIR_ASSUME_NULL : SC_MIR_ASSUME_NONNULL,
                    .span = s->if_s.cond->span,
                    .src = sc_place_local(null_loc),
                });
            }
            if (s->if_s.else_br != nullptr) {
                sc_lower_stmt(lc, s->if_s.else_br);
            }
            sc_mir_term_goto(lc, join_bb, s->span);

            lc->cur_block = join_bb;
            break;
        }
        case SC_STMT_DO_WHILE: {
            uint32_t body_bb = sc_mir_add_block(lc->fn);
            uint32_t cond_bb = sc_mir_add_block(lc->fn);
            uint32_t exit_bb = sc_mir_add_block(lc->fn);
            sc_mir_term_goto(lc, body_bb, s->span);

            ScMirJumpTarget old_brk = lc->break_target;
            ScMirJumpTarget old_cnt = lc->continue_target;
            lc->break_target = (ScMirJumpTarget){ exit_bb };
            lc->continue_target = (ScMirJumpTarget){ cond_bb };

            lc->cur_block = body_bb;
            sc_lower_stmt(lc, s->while_s.body);
            sc_mir_term_goto(lc, cond_bb, s->span);

            lc->cur_block = cond_bb;
            (void)sc_lower_expr(lc, s->while_s.cond, nullptr, false);
            sc_mir_term_condition(lc, s->while_s.cond, body_bb, exit_bb);

            lc->break_target = old_brk;
            lc->continue_target = old_cnt;
            lc->cur_block = exit_bb;
            break;
        }
        case SC_STMT_WHILE: {
            uint32_t cond_bb = sc_mir_add_block(lc->fn);
            uint32_t body_bb = sc_mir_add_block(lc->fn);
            uint32_t exit_bb = sc_mir_add_block(lc->fn);
            sc_mir_term_goto(lc, cond_bb, s->span);

            lc->cur_block = cond_bb;
            (void)sc_lower_expr(lc, s->while_s.cond, nullptr, false);
            sc_mir_term_condition(lc, s->while_s.cond, body_bb, exit_bb);

            ScMirJumpTarget old_brk = lc->break_target;
            ScMirJumpTarget old_cnt = lc->continue_target;
            lc->break_target = (ScMirJumpTarget){ exit_bb };
            lc->continue_target = (ScMirJumpTarget){ cond_bb };

            lc->cur_block = body_bb;
            sc_lower_stmt(lc, s->while_s.body);
            sc_mir_term_goto(lc, cond_bb, s->span);

            lc->break_target = old_brk;
            lc->continue_target = old_cnt;
            lc->cur_block = exit_bb;
            break;
        }
        case SC_STMT_FOR: {
            sc_enter_scope(lc);
            if (s->for_s.init != nullptr) {
                sc_lower_stmt(lc, s->for_s.init);
            }
            uint32_t cond_bb = sc_mir_add_block(lc->fn);
            uint32_t body_bb = sc_mir_add_block(lc->fn);
            uint32_t step_bb = sc_mir_add_block(lc->fn);
            uint32_t exit_bb = sc_mir_add_block(lc->fn);
            sc_mir_term_goto(lc, cond_bb, s->span);

            lc->cur_block = cond_bb;
            if (s->for_s.cond != nullptr) {
                (void)sc_lower_expr(lc, s->for_s.cond, nullptr, false);
                sc_mir_term_condition(lc, s->for_s.cond, body_bb, exit_bb);
            } else {
                sc_mir_term_goto(lc, body_bb, s->span);
            }

            ScMirJumpTarget old_brk = lc->break_target;
            ScMirJumpTarget old_cnt = lc->continue_target;
            lc->break_target = (ScMirJumpTarget){ exit_bb };
            lc->continue_target = (ScMirJumpTarget){ step_bb };

            lc->cur_block = body_bb;
            sc_lower_stmt(lc, s->for_s.body);
            sc_mir_term_goto(lc, step_bb, s->span);

            lc->cur_block = step_bb;
            if (s->for_s.step != nullptr) {
                (void)sc_lower_expr(lc, s->for_s.step, nullptr, false);
            }
            sc_mir_term_goto(lc, cond_bb, s->span);

            lc->break_target = old_brk;
            lc->continue_target = old_cnt;
            lc->cur_block = exit_bb;
            sc_lower_exit(lc, &s->exit, s->span);
            sc_leave_scope(lc);
            break;
        }
        case SC_STMT_RETURN: {
            uint32_t ret_loc = SC_LOCAL_NONE;
            if (s->ret.expr != nullptr) {
                ret_loc = sc_lower_expr(lc, s->ret.expr, lc->fn->ret_type, true);
                sc_mir_store(lc, ret_loc, lc->fn->ret_type, s->ret.expr->span);
                sc_mir_emit(lc, (ScMirStmt){
                    .kind = SC_MIR_RETURN_VAL,
                    .span = s->span,
                    .src = sc_place_local(ret_loc),
                });
            }
            sc_lower_exit(lc, &s->exit, s->span);
            sc_mir_term_return(lc, s->span);
            break;
        }
        case SC_STMT_BREAK:
        case SC_STMT_CONTINUE: {
            ScMirJumpTarget target = s->kind == SC_STMT_BREAK ? lc->break_target : lc->continue_target;
            if (target.block != SC_BLOCK_NONE) {
                sc_lower_exit(lc, &s->exit, s->span);
                sc_mir_term_goto(lc, target.block, s->span);
            }
            break;
        }
        case SC_STMT_LABEL: {
            uint32_t block = sc_mir_label_block(lc, s->label_s.label);
            sc_mir_term_goto(lc, block, s->span);
            lc->cur_block = block;
            sc_lower_stmt(lc, s->label_s.stmt);
            break;
        }
        case SC_STMT_GOTO:
            sc_lower_exit(lc, &s->exit, s->span);
            sc_mir_term_goto(lc, sc_mir_label_block(lc, s->goto_s.label), s->span);
            break;
        case SC_STMT_ARENA:
            sc_mir_emit(lc, (ScMirStmt){
                .kind = SC_MIR_ARENA_ENTER,
                .span = s->span,
                .arena_region = s,
                .arena_scope = lc->scope,
            });
            lc->arena_region = s;
            sc_lower_stmt(lc, s->arena_s.body);
            sc_mir_emit(lc, (ScMirStmt){ .kind = SC_MIR_ARENA_EXIT, .span = s->span, .arena_region = s });
            lc->arena_region = s->arena_s.parent_arena;
            break;
        case SC_STMT_ARENA_RESET:
        case SC_STMT_ARENA_FREE:
            sc_mir_emit(lc, (ScMirStmt){
                .kind = s->kind == SC_STMT_ARENA_RESET ? SC_MIR_ARENA_RESET : SC_MIR_ARENA_FREE,
                .span = s->span,
                .arena_region = s->arena_op.region,
            });
            break;
        case SC_STMT_SWITCH: {
            (void)sc_lower_expr(lc, s->switch_s.cond, nullptr, false);
            /* Detect switch (u.tag) for tagged-union narrowing */
            uint32_t tag_u = sc_tag_test_subject(lc, s->switch_s.cond);
            uint32_t join_bb = sc_mir_add_block(lc->fn);
            ScMirJumpTarget old_brk = lc->break_target;
            lc->break_target = (ScMirJumpTarget){ join_bb };
            sc_enter_scope(lc);

            size_t count = s->switch_s.case_count;
            uint32_t *entries = count ? sc_arena_alloc_array(lc->arena, uint32_t, count) : nullptr;
            uint32_t fallback = join_bb;
            for (size_t ci = 0; ci < count; ++ci) {
                entries[ci] = sc_mir_add_block(lc->fn);
                if (s->switch_s.cases[ci].is_default) fallback = entries[ci];
            }
            for (size_t ci = 0; ci < count; ++ci) {
                const ScSwitchCase *c = &s->switch_s.cases[ci];
                if (c->is_default) continue;
                uint32_t next = sc_mir_add_block(lc->fn);
                uint32_t match = tag_u == SC_LOCAL_NONE ? entries[ci] : sc_mir_add_block(lc->fn);
                sc_mir_term_branch(lc, match, next, c->span);
                if (tag_u != SC_LOCAL_NONE) {
                    /* A preceding case can fall through without matching this label. */
                    lc->cur_block = match;
                    sc_mir_emit(lc, (ScMirStmt){
                        .kind = SC_MIR_ASSUME_TAG,
                        .span = c->span,
                        .src = sc_place_local(tag_u),
                        .tag_val = c->value,
                    });
                    sc_mir_term_goto(lc, entries[ci], c->span);
                }
                lc->cur_block = next;
            }
            sc_mir_term_goto(lc, fallback, s->span);
            for (size_t ci = 0; ci < count; ++ci) {
                const ScSwitchCase *c = &s->switch_s.cases[ci];
                lc->cur_block = entries[ci];
                for (size_t si = 0; si < c->stmt_count; ++si) {
                    sc_lower_stmt(lc, c->stmts[si]);
                }
                if (ci + 1 < count && c->stmt_count != 0 && !c->fallthrough &&
                    lc->fn->blocks[lc->cur_block].term.kind == SC_TERM_NONE) {
                    ScUnmarkedCase *site = sc_arena_alloc(lc->arena, ScUnmarkedCase);
                    *site = (ScUnmarkedCase){ .next = lc->unmarked_cases, .span = c->span,
                                              .exit_block = lc->cur_block };
                    lc->unmarked_cases = site;
                }
                sc_mir_term_goto(lc, ci + 1 < count ? entries[ci + 1] : join_bb, c->span);
            }
            sc_leave_scope(lc);
            lc->break_target = old_brk;
            lc->cur_block = join_bb;
            break;
        }
        case SC_STMT_DEFER:
            break; /* runs where an exit plan names it */
        case SC_STMT_STATIC_ASSERT:
            break;
    }
}

static void sc_add_pred(ScMirBlock *bb, uint32_t pred) {
    /* sc_build_preds visits sources in increasing order. Only a branch
     * whose arms coincide can repeat the last source. */
    if (bb->pred_count && bb->preds[bb->pred_count - 1] == pred) return;
    if (bb->pred_count >= bb->pred_cap) {
        size_t nc = bb->pred_cap == 0 ? 4 : bb->pred_cap * 2;
        uint32_t *np = realloc(bb->preds, nc * sizeof(uint32_t));
        if (np == nullptr) abort();
        bb->preds = np;
        bb->pred_cap = nc;
    }
    bb->preds[bb->pred_count++] = pred;
}

static void sc_build_preds(ScMirFunc *fn) {
    for (uint32_t i = 0; i < fn->block_count; ++i) {
        ScMirTerm t = fn->blocks[i].term;
        if (t.kind == SC_TERM_GOTO && t.target < fn->block_count) {
            sc_add_pred(&fn->blocks[t.target], i);
        } else if (t.kind == SC_TERM_BRANCH) {
            if (t.target < fn->block_count) sc_add_pred(&fn->blocks[t.target], i);
            if (t.false_target < fn->block_count) sc_add_pred(&fn->blocks[t.false_target], i);
        }
    }
}

static void sc_check_fallthrough(ScLowerCtx *lc) {
    if (lc->unmarked_cases == nullptr) return;
    const ScMirFunc *fn = lc->fn;
    uint8_t *seen = sc_arena_alloc_array(lc->arena, uint8_t, fn->block_count);
    uint32_t *queue = sc_arena_alloc_array(lc->arena, uint32_t, fn->block_count);
    struct MirTermDesc stack_terms[64];
    struct MirTermDesc *terms = stack_terms;
    if (fn->block_count > 64U) {
        terms = malloc((size_t)fn->block_count * sizeof(*terms));
        if (terms == nullptr) abort();
    }
    for (uint32_t i = 0; i < fn->block_count; ++i) {
        terms[i] = (struct MirTermDesc){
            .kind = (enum MirTermKind)fn->blocks[i].term.kind,
            .target = fn->blocks[i].term.target,
            .false_target = fn->blocks[i].term.false_target,
        };
    }
    (void)mir_check_fallthrough_bfs(
        (sc_slice_c_struct_MirTermDesc){ .ptr = terms, .len = fn->block_count },
        0U,
        (sc_slice_uint8_t){ .ptr = seen, .len = fn->block_count },
        (sc_slice_uint32_t){ .ptr = queue, .len = fn->block_count });
    if (terms != stack_terms) free(terms);
    for (const ScUnmarkedCase *site = lc->unmarked_cases; site != nullptr; site = site->next) {
        if (site->exit_block < fn->block_count && seen[site->exit_block] != 0U) {
            sc_diag_error(lc->diag, "SC0124", site->span, "nonempty switch case requires [[fallthrough]] before the next label");
        }
    }
}

bool sc_lower_to_mir(ScArena *arena,
                     ScInterner *intern,
                     ScDiagEngine *diag,
                     const ScSemaContext *sema,
                     const ScTranslationUnit *tu,
                     ScMirProgram *out_prog) {
    size_t fn_count = 0;
    for (size_t i = 0; i < tu->decl_count; ++i) {
        if (tu->decls[i]->kind == SC_DECL_FUNC && tu->decls[i]->func.body != nullptr) {
            fn_count++;
        }
    }
    ScMirFunc *funcs = fn_count > 0 ? calloc(fn_count, sizeof(ScMirFunc)) : nullptr;
    if (fn_count > 0 && funcs == nullptr) abort();
    out_prog->func_count = fn_count;
    out_prog->is_complete = false;
    out_prog->funcs = funcs;

    size_t fi = 0;
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_FUNC || d->func.body == nullptr) {
            continue;
        }
        ScMirFunc *fn = &out_prog->funcs[fi++];
        fn->name = sc_decl_emitted_name(d);
        if (!d->func.is_static && strcmp(sc_intern_str(intern, d->name), "main") == 0) out_prog->is_complete = true;
        fn->span = d->span;
        fn->ret_type = d->func.resolved_ret_type;
        fn->is_unsafe = d->func.is_unsafe;
        fn->is_static = d->func.is_static;
        fn->requires_locks = d->func.requires_locks;
        fn->requires_lock_count = d->func.requires_lock_count;
        for (size_t i = 0; i < tu->decl_count; ++i) {
            const ScDecl *decl = tu->decls[i];
            if (decl->kind == SC_DECL_FUNC && sc_decl_emitted_name(decl) == fn->name && decl->func.resolved_signature != nullptr &&
                decl->func.resolved_signature->func.address_taken) fn->address_taken = true;
        }

        ScLowerCtx lc = {
            .arena = arena,
            .intern = intern,
            .diag = diag,
            .sema = sema,
            .fn = fn,
            .cur_block = sc_mir_add_block(fn),
            .in_unsafe = d->func.is_unsafe,
            .break_target = { .block = SC_BLOCK_NONE },
            .continue_target = { .block = SC_BLOCK_NONE },
        };

        sc_enter_scope(&lc);

        /* Register parameters as initialized locals at scope_depth 1 */
        for (size_t p = 0; p < d->func.param_count; ++p) {
            uint32_t pid = sc_mir_add_local(&lc, d->func.params[p].name,
                                            d->func.params[p].resolved_type,
                                            d->func.params[p].span,
                                            true, false);
            sc_mir_emit(&lc, (ScMirStmt){
                .kind = SC_MIR_INIT,
                .span = d->func.params[p].span,
                .dst = sc_place_local(pid),
                .src = sc_place_local(SC_LOCAL_NONE),
            });
            if (d->func.params[p].name != SC_SYM_NONE) {
                sc_push_var(&lc, d->func.params[p].name, pid, &d->func.params[p]);
            }
        }

        sc_lower_stmt(&lc, d->func.body);
        if (!diag->recursion_limit_exceeded) {
            sc_settle_arg_reads(&lc);
            sc_mir_term_return(&lc, d->span);
            sc_check_fallthrough(&lc);
            sc_build_preds(fn);
        }
        free(lc.vars);
        if (diag->recursion_limit_exceeded) break;
    }

    return !sc_diag_has_errors(diag);
}

void sc_mir_program_destroy(ScMirProgram *prog) {
    for (size_t i = 0; i < prog->func_count; ++i) {
        ScMirFunc *fn = &prog->funcs[i];
        for (uint32_t b = 0; b < fn->block_count; ++b) {
            free(fn->blocks[b].stmts);
            free(fn->blocks[b].preds);
        }
        free(fn->blocks);
        free(fn->locals);
    }
    free(prog->funcs);
    prog->funcs = nullptr;
    prog->func_count = 0;
}

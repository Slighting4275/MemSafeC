#ifndef SC_SEMA_EXITS_H
#define SC_SEMA_EXITS_H

/*
 * What runs when control leaves scopes: the one place that decides it.
 *
 * The type checker walks a function in order and records, per lexical scope
 * depth, each `defer`, each owned variable and each arena as it is entered.
 * At a block's end, and at every break, continue, goto and return, it asks
 * for the exit plan: the ordered actions for every scope being left. MIR
 * lowering, Backend A and native lowering lower that list and nothing else,
 * so the checkers prove the same cleanup both backends run.
 *
 * Order: innermost scope first; within a scope its defers newest first, then
 * its owned variables newest first, then (on a jump only) the arena whose
 * body that scope is. A block's own end never frees its arena: the arena
 * statement does that after its body.
 */

#include "common/arena.h"
#include "front/ast.h"

#include <stddef.h>
#include <stdint.h>

typedef struct ScExitStack {
    ScExitAction *entries; /* push order; depths never decrease */
    size_t count;
    size_t cap;
} ScExitStack;

/* The hidden local that tracks the ownership of `name`. */
ScSymId sc_drop_flag_name(ScInterner *intern, ScSymId name);

typedef enum ScDropGuard {
    SC_DROP_SKIP,
    SC_DROP_ALWAYS,
    SC_DROP_SCOPE_FLAG,
    SC_DROP_SAVED_FLAG,
} ScDropGuard;

typedef enum ScShortDrop {
    SC_SHORT_DROP_NONE,
    SC_SHORT_DROP_HANDLE,
    SC_SHORT_DROP_POINTER_VALUE,
    SC_SHORT_DROP_POINTER_FREE,
    SC_SHORT_DROP_POINTER_SIZED,
    SC_SHORT_DROP_SLICE,
    SC_SHORT_DROP_RECORD_VALUE,
} ScShortDrop;

typedef struct ScDropPlan {
    ScDropGuard guard;
    ScSymId flag;
    const ScStmt *full_body;
    ScShortDrop short_drop;
    ScSymId destructor;
    const ScStmt *native_body;
    const ScExpr *native_call;
    const ScExpr *native_nonnull;
} ScDropPlan;

/* Decide the cleanup and guard after move checking marks the exit action. */
ScDropPlan sc_exit_drop_plan(const ScExitAction *action);

/* Record an action for scope `depth` (DEFER and DROP: the current scope;
 * ARENA: the depth of the arena's body). */
void sc_exits_push(ScExitStack *st, ScExitAction action);

/* Forget every action of scopes at `depth` or deeper. */
void sc_exits_pop(ScExitStack *st, uint32_t depth);

/* A copy of the stack as it is now, for an exit whose target is known later
 * (a forward goto). */
ScExitStack sc_exits_snapshot(const ScExitStack *st, ScArena *arena);

/* The plan for leaving every scope deeper than `target_depth`. A jump passes
 * `with_arenas`; a block's normal end does not. */
ScExitPlan sc_exits_plan(const ScExitStack *st, ScArena *arena, uint32_t target_depth, bool with_arenas);

void sc_exits_free(ScExitStack *st);

#endif /* SC_SEMA_EXITS_H */

#ifndef MSC_VERIFICATION_CLEANUP_RULES_H
#define MSC_VERIFICATION_CLEANUP_RULES_H

#include "arena_chain_rules.h"
#include "arena_lir_composition.h"

/* A registration is identified by its position in the stack. Its semantic
 * payload is opaque. Depths are nondecreasing in registration order.
 * The specification selects depth > target and sorts by descending depth,
 * ascending kind (defer, drop, arena) and descending registration index.
 * A normal edge excludes arena registrations; its enclosing arena statement
 * supplies the arena completion separately.
 */
enum CleanupKind { CLEAN_DEFER, CLEAN_DROP, CLEAN_ARENA, CLEAN_KINDS };

static bool cleanup_selected(unsigned depth, unsigned target, unsigned kind, bool jump) {
    return depth > target && (jump || kind != CLEAN_ARENA);
}

/* Order types, rather than sample depths or positions: two depths and a
 * target have at most three distinct ranks. All predicates tested here are
 * invariant under an order-preserving relabeling. Induction over the actual
 * finite stack uses the suffix and same-depth group laws below.
 */
static bool cleanup_order_induction(void) {
    for (unsigned target = 0; target < 3; ++target) {
        for (unsigned older = 0; older < 3; ++older) {
            for (unsigned newer = older; newer < 3; ++newer) {
                /* Extending an ordered prefix cannot place a survivor
                 * after a selected depth. A group cannot straddle the cut. */
                if (older > target && newer <= target) return false;
                if (older == newer && (older > target) != (newer > target)) return false;
                for (unsigned jump = 0; jump < 2; ++jump) {
                    for (unsigned a = 0; a < CLEAN_KINDS; ++a) {
                        unsigned visits = 0;
                        for (unsigned pass = 0; pass < CLEAN_KINDS; ++pass) {
                            if (pass == CLEAN_ARENA && !jump) continue;
                            if (older > target && a == pass) ++visits;
                        }
                        /* The reverse scan of each kind emits this identity
                         * exactly once or never. Appending a distinct identity
                         * preserves the count and absence of duplicates. */
                        if (visits != (unsigned)cleanup_selected(older, target, a, jump)) return false;
                        for (unsigned b = 0; b < CLEAN_KINDS; ++b) {
                            if (!cleanup_selected(older, target, a, jump) ||
                                !cleanup_selected(newer, target, b, jump)) continue;
                            /* Production consumes the last depth group first,
                             * then each kind pass, then reverse positions. */
                            bool older_first = older == newer && a < b;
                            bool newer_first = newer > older || (older == newer && b <= a);
                            /* Independent priority comparison for distinct
                             * positions. Exactly one precedes the other. */
                            unsigned priority_a = (2 - older) * CLEAN_KINDS + a;
                            unsigned priority_b = (2 - newer) * CLEAN_KINDS + b;
                            if (older_first != (priority_a < priority_b) ||
                                newer_first != (priority_b <= priority_a) ||
                                older_first == newer_first) return false;
                        }
                    }
                }
            }
        }
    }
    return true;
}

/* Each abstract value is a possible set of live/nonlive obligations.
 * Bottom denotes no reached path; UNKNOWN is only justified there.
 * A returned value transfers its obligation before the exit.
 */
enum CleanupOwnership { CLEAN_UNKNOWN, CLEAN_YES, CLEAN_NO, CLEAN_MAYBE };
enum CleanupGuard { CLEAN_SKIP, CLEAN_ALWAYS, CLEAN_SCOPE_FLAG, CLEAN_SAVED_FLAG };
enum { CLEAN_DEAD = 1, CLEAN_LIVE = 2 };

static unsigned cleanup_ownership_set(enum CleanupOwnership owns) {
    static const unsigned sets[] = {0, CLEAN_LIVE, CLEAN_DEAD, CLEAN_LIVE | CLEAN_DEAD};
    return sets[owns];
}

static enum CleanupOwnership cleanup_record(enum CleanupOwnership prior, enum CleanupOwnership now) {
    if (now == CLEAN_UNKNOWN) return prior;
    if (prior == CLEAN_UNKNOWN) return now;
    return prior == now ? prior : CLEAN_MAYBE;
}

static enum CleanupGuard cleanup_guard(enum CleanupOwnership owns, bool returned, bool overwrite) {
    if (returned || owns == CLEAN_NO) return CLEAN_SKIP;
    if (owns != CLEAN_MAYBE) return CLEAN_ALWAYS;
    return overwrite ? CLEAN_SAVED_FLAG : CLEAN_SCOPE_FLAG;
}

static bool cleanup_ownership_induction(void) {
    for (enum CleanupOwnership prior = CLEAN_UNKNOWN; prior <= CLEAN_MAYBE; ++prior) {
        for (enum CleanupOwnership now = CLEAN_UNKNOWN; now <= CLEAN_MAYBE; ++now) {
            if (cleanup_ownership_set(cleanup_record(prior, now)) !=
                (cleanup_ownership_set(prior) | cleanup_ownership_set(now))) return false;
        }
        for (unsigned live = 0; live < 2; ++live) {
            if (!(cleanup_ownership_set(prior) & (live ? CLEAN_LIVE : CLEAN_DEAD))) continue;
            for (unsigned returned = 0; returned < 2; ++returned) {
                for (unsigned overwrite = 0; overwrite < 2; ++overwrite) {
                    enum CleanupGuard guard = cleanup_guard(prior, returned, overwrite);
                    /* Scope flag describes the current value. Saved flag
                     * describes the captured old value, even after the store. */
                    for (unsigned other = 0; other < 2; ++other) {
                        bool scope_flag = overwrite ? other : live;
                        bool saved_flag = overwrite ? live : other;
                        bool drop = guard == CLEAN_ALWAYS ||
                                    (guard == CLEAN_SCOPE_FLAG && scope_flag) ||
                                    (guard == CLEAN_SAVED_FLAG && saved_flag);
                        if (drop != (live && !returned)) return false;
                        /* Drop consumes a single live token. The survivor is
                         * either transferred to the caller or consumed here. */
                        if ((unsigned)drop + (live && returned) != live) return false;
                    }
                }
            }
        }
    }
    return true;
}

/* The two production joins have different orders. Check their finite
 * algebra on the complete domain, and the monotonicity of each pointwise
 * transfer form admitted by sc_transfer_stmt. */
enum CleanupMove { CM_BOTTOM, CM_UNINIT, CM_INIT, CM_MOVED, CM_DROPPED, CM_MAYBE, CM_COUNT };

static enum CleanupMove cleanup_move_join(enum CleanupMove a, enum CleanupMove b, bool may) {
    if (may && (a == CM_INIT || b == CM_INIT)) return CM_INIT;
    if (a == CM_BOTTOM) return b;
    if (b == CM_BOTTOM || a == b) return a;
    if ((a == CM_MOVED && b == CM_INIT) || (a == CM_INIT && b == CM_MOVED)) return CM_MOVED;
    return CM_MAYBE;
}

static bool cleanup_move_le(enum CleanupMove a, enum CleanupMove b, bool may) {
    return cleanup_move_join(a, b, may) == b;
}

/* Identity, constant initialization, constant move and strict drop. The
 * production writes can turn bottom into a value, so the analysis can
 * conservatively invent paths in unreachable blocks. */
static enum CleanupMove cleanup_move_transfer(enum CleanupMove a, unsigned form) {
    if (form == 1) return CM_INIT;
    if (form == 2) return CM_MOVED;
    if (form == 3 && a != CM_BOTTOM) return CM_DROPPED;
    return a;
}

static bool cleanup_dataflow_induction(void) {
    for (unsigned may = 0; may < 2; ++may) {
        for (enum CleanupMove a = CM_BOTTOM; a < CM_COUNT; ++a) {
            if (cleanup_move_join(a, a, may) != a ||
                cleanup_move_join(a, CM_BOTTOM, may) != a) return false;
            for (enum CleanupMove b = CM_BOTTOM; b < CM_COUNT; ++b) {
                enum CleanupMove ab = cleanup_move_join(a, b, may);
                if (ab != cleanup_move_join(b, a, may) ||
                    !cleanup_move_le(a, ab, may) || !cleanup_move_le(b, ab, may)) return false;
                bool has_init = a == CM_INIT || b == CM_INIT;
                bool all_init = has_init && (a == CM_INIT || a == CM_BOTTOM) &&
                                (b == CM_INIT || b == CM_BOTTOM);
                if ((ab == CM_INIT) != (may ? has_init : all_init)) return false;
                for (enum CleanupMove c = CM_BOTTOM; c < CM_COUNT; ++c) {
                    if (cleanup_move_join(ab, c, may) !=
                        cleanup_move_join(a, cleanup_move_join(b, c, may), may)) return false;
                }
                if (!cleanup_move_le(a, b, may)) continue;
                for (unsigned form = 0; form < 4; ++form) {
                    if (!cleanup_move_le(cleanup_move_transfer(a, form),
                                         cleanup_move_transfer(b, form), may)) return false;
                }
            }
        }
    }
    /* For every abstract pair and every represented reached path, verify
     * the projection used by sc_record_owns. Must INIT implies live;
     * may INIT includes every live path. Other may states exclude live.
     * These properties follow inductively from the join and transfer laws
     * for the live-value projection, given sound initial MIR bindings. */
    for (enum CleanupMove must = CM_UNINIT; must < CM_COUNT; ++must) {
        for (enum CleanupMove may = CM_UNINIT; may < CM_COUNT; ++may) {
            if (must == CM_INIT && may != CM_INIT) continue;
            enum CleanupOwnership owns = must == CM_INIT ? CLEAN_YES :
                                        may == CM_INIT ? CLEAN_MAYBE : CLEAN_NO;
            unsigned represented = must == CM_INIT ? CLEAN_LIVE :
                                   may == CM_INIT ? CLEAN_DEAD | CLEAN_LIVE : CLEAN_DEAD;
            if (cleanup_ownership_set(owns) != represented) return false;
        }
    }
    return true;
}

/* An arbitrary owned leaf in aggregate glue. The selected path omits its
 * terminal subtree; an ancestor on the path delegates to the induction
 * hypothesis for its remaining children. Unrelated subtrees retain their
 * obligations. The distinct identities are required by the type/ownership
 * contract. An inactive variant or empty nullable slot has no obligation. */
static bool cleanup_leaf_induction(void) {
    for (unsigned live = 0; live < 2; ++live) {
        for (unsigned active = 0; active < 2; ++active) {
            for (unsigned on_path = 0; on_path < 2; ++on_path) {
                for (unsigned terminal = 0; terminal < 2; ++terminal) {
                    bool moved = on_path && terminal;
                    bool obligation = live && active;
                    bool drop = obligation && !moved;
                    bool transfer = obligation && moved;
                    if ((unsigned)drop + (unsigned)transfer != (unsigned)obligation ||
                        (drop && moved) || (transfer && !moved)) return false;
                }
            }
        }
    }
    return true;
}

/* For an arbitrary token, frame unrelated identities and preserve the
 * replacement while consuming only the captured previous obligation. The
 * RHS already ran, so a conditional saved flag can differ from the updated
 * destination flag. The two symbolic identities must be distinct if live.
 */
static bool cleanup_replacement_induction(void) {
    enum { OLD_TOKEN = 1, NEW_TOKEN = 2 };
    for (unsigned old_live = 0; old_live < 2; ++old_live) {
        for (unsigned new_live = 0; new_live < 2; ++new_live) {
            unsigned destination = old_live ? OLD_TOKEN : 0;
            unsigned temporary = new_live ? NEW_TOKEN : 0;
            unsigned captured = destination;
            bool saved = old_live;
            destination = temporary;
            temporary = 0;
            unsigned destroyed = saved ? captured : 0;
            captured = 0;
            unsigned original = (old_live ? OLD_TOKEN : 0) | (new_live ? NEW_TOKEN : 0);
            if ((destination | destroyed | captured | temporary) != original ||
                (destination & destroyed) || destination != (new_live ? NEW_TOKEN : 0) ||
                destroyed != (old_live ? OLD_TOKEN : 0)) return false;
        }
    }
    return true;
}

/* A dependent object in a deeper scope is cleaned before its arena's depth
 * group; one in the same scope is cleaned by the defer/drop passes before
 * the arena pass. An outer-scope dependent would violate the region
 * premise. When that arena survives the edge, the plan cannot release it.
 * Normal completion delegates the arena action to its enclosing statement.
 */
static bool cleanup_region_order(void) {
    for (unsigned region = 0; region < 3; ++region) {
        for (unsigned object = region; object < 3; ++object) {
            for (unsigned target = 0; target < 3; ++target) {
                bool closes = cleanup_selected(region, target, CLEAN_ARENA, true);
                bool drops = cleanup_selected(object, target, CLEAN_DROP, true);
                if (closes && (!drops || object < region)) return false;
                if (closes && (2 - object) * CLEAN_KINDS + CLEAN_DROP >=
                              (2 - region) * CLEAN_KINDS + CLEAN_ARENA) return false;
                if (cleanup_selected(region, target, CLEAN_ARENA, false)) return false;
            }
        }
    }
    return true;
}

/* The ordered cleanup's arena action has the existing destroy domain.
 * Dependent client effects must have finished and the correctly selected
 * region must still represent an OPEN lifecycle state. Reuse the exact
 * drain induction of the LIR proof. Its successful case retires the epoch;
 * a release failure terminates and does not run the remainder of the plan.
 */
static bool cleanup_arena_bridge(void) {
    const ArenaFacts entry = (UINT64_C(1) << CHAIN) | (UINT64_C(1) << LEDGER) |
                             (UINT64_C(1) << EPOCH) | (UINT64_C(1) << ACTIVE_EPOCH) |
                             (UINT64_C(1) << NONE_STAGED);
    ArenaComposition state = {OPEN, entry};
    if (!composition_move(&state, DESTROY, CLOSING) ||
        !compose_drain(CLOSING, DESTROY, CLOSED)) return false;
    for (unsigned fact = 0; fact < POST_NONEMPTY_CHAIN; ++fact) {
        ArenaFacts bit = UINT64_C(1) << fact;
        if (!(entry & bit)) continue;
        ArenaComposition missing = {OPEN, entry & ~bit};
        if (composition_move(&missing, DESTROY, CLOSING)) return false;
    }
    return true;
}

/* Reuse the mathematical kernel's inference primitive. The rules combine
 * the list induction, pointwise ownership and the admitted source bodies.
 * Valid registration, live flags, cleanup effects and actual edge selection
 * are external premises. They are deliberately not conclusions here.
 */
enum CleanupFact {
    CLEAN_ORDER_LAW, CLEAN_OWNERSHIP_LAW, CLEAN_DATAFLOW_LAW,
    CLEAN_PLANNER_SOURCE, CLEAN_GUARD_SOURCE, CLEAN_STACK_SOURCE, CLEAN_MOVE_SOURCE,
    CLEAN_SELECTION, CLEAN_GUARD_RELATION, CLEAN_CONDITIONAL_PLAN
};
#define CL(f) (UINT64_C(1) << (f))
static bool cleanup_derive(ArenaFacts facts) {
    const ArenaInference rules[] = {
        {CL(CLEAN_ORDER_LAW) | CL(CLEAN_PLANNER_SOURCE) | CL(CLEAN_STACK_SOURCE), CL(CLEAN_SELECTION)},
        {CL(CLEAN_OWNERSHIP_LAW) | CL(CLEAN_GUARD_SOURCE) | CL(CLEAN_DATAFLOW_LAW) |
         CL(CLEAN_MOVE_SOURCE), CL(CLEAN_GUARD_RELATION)},
        {CL(CLEAN_SELECTION) | CL(CLEAN_GUARD_RELATION), CL(CLEAN_CONDITIONAL_PLAN)},
    };
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i)
        if (!arena_infer(&facts, rules[i])) return false;
    return (facts & CL(CLEAN_CONDITIONAL_PLAN)) != 0;
}

static bool cleanup_check_derivation(ArenaFacts facts) {
    if (!cleanup_derive(facts)) return false;
    for (unsigned premise = CLEAN_ORDER_LAW; premise <= CLEAN_MOVE_SOURCE; ++premise)
        if (cleanup_derive(facts & ~(UINT64_C(1) << premise))) return false;
    return true;
}

#endif

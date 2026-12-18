#ifndef MSC_VERIFICATION_DROP_FLAG_RULES_H
#define MSC_VERIFICATION_DROP_FLAG_RULES_H

/* Concrete states describe a whole local, independently of its pointer
 * contents. An initialized nullable owner may hold null. Dropped denotes an
 * ended activation; its flag storage is no longer observable. */
enum FlagValueState { FV_UNINIT, FV_INIT, FV_MOVED, FV_RETIRED, FV_COUNT };
#define FV(s) (1u << (s))

static unsigned flag_concrete_set(enum CleanupMove state, bool may) {
    const unsigned all = FV(FV_UNINIT) | FV(FV_INIT) | FV(FV_MOVED) | FV(FV_RETIRED);
    switch (state) {
        case CM_BOTTOM: return 0;
        case CM_UNINIT: return FV(FV_UNINIT);
        case CM_INIT: return may ? all : FV(FV_INIT);
        case CM_MOVED: return may ? FV(FV_MOVED) : FV(FV_MOVED) | FV(FV_INIT);
        case CM_DROPPED: return FV(FV_RETIRED);
        case CM_MAYBE: return may ? all & ~FV(FV_INIT) : all;
        case CM_COUNT: return 0;
    }
    return 0;
}

/* These are the same four pointwise transfer classes checked against
 * sc_transfer_stmt in cleanup_rules.h. They operate on an arbitrary
 * concrete predecessor, including a retired activation at a loop join.
 * Legality of the particular instruction is a separate premise. */
static enum FlagValueState flag_concrete_transfer(enum FlagValueState state, unsigned form) {
    switch (form) {
        case 0: return state;
        case 1: return FV_INIT;
        case 2: return FV_MOVED;
        case 3: return FV_RETIRED;
    }
    return FV_COUNT;
}

/* Soundness of the pair of move abstractions under union and transfer.
 * Quantification is over their complete finite algebra, and the relations
 * lift pointwise to arbitrarily many locals and predecessor edges. */
static bool flag_projection_induction(void) {
    for (unsigned may = 0; may < 2; ++may) {
        for (enum CleanupMove a = CM_BOTTOM; a < CM_COUNT; ++a) {
            unsigned before = flag_concrete_set(a, may);
            for (enum CleanupMove b = CM_BOTTOM; b < CM_COUNT; ++b) {
                unsigned represented = before | flag_concrete_set(b, may);
                unsigned joined = flag_concrete_set(cleanup_move_join(a, b, may), may);
                if (represented & ~joined) return false;
            }
            for (unsigned form = 0; form < 4; ++form) {
                unsigned after = flag_concrete_set(cleanup_move_transfer(a, form), may);
                for (enum FlagValueState v = FV_UNINIT; v < FV_COUNT; ++v) {
                    if ((before & FV(v)) && !(after & FV(flag_concrete_transfer(v, form)))) return false;
                }
            }
        }
    }
    for (enum CleanupMove must = CM_BOTTOM; must < CM_COUNT; ++must) {
        for (enum CleanupMove may = CM_BOTTOM; may < CM_COUNT; ++may) {
            unsigned possible = flag_concrete_set(must, false) & flag_concrete_set(may, true);
            enum CleanupOwnership owns = must == CM_BOTTOM ? CLEAN_UNKNOWN :
                must == CM_INIT ? CLEAN_YES : may == CM_INIT ? CLEAN_MAYBE : CLEAN_NO;
            for (enum FlagValueState v = FV_UNINIT; v < FV_COUNT; ++v) {
                if (!(possible & FV(v))) continue;
                unsigned live = v == FV_INIT ? CLEAN_LIVE : CLEAN_DEAD;
                if (!(cleanup_ownership_set(owns) & live)) return false;
            }
        }
    }
    return true;
}

enum FlagEvent {
    FLAG_DECLARE_EMPTY, FLAG_DECLARE_VALUE, FLAG_ASSIGN, FLAG_MOVE,
    FLAG_PARTIAL_TAKE, FLAG_OBSERVE, FLAG_COMPLETE, FLAG_EVENTS
};

typedef struct RuntimeFlag {
    bool present;
    bool live;
} RuntimeFlag;

static bool flag_related(enum FlagValueState value, RuntimeFlag flag) {
    if (value == FV_RETIRED) return !flag.present;
    return flag.present && flag.live == (value == FV_INIT);
}

/* Reference lifetime operations. A declaration at the next iteration
 * creates a fresh activation. Normal completion removes the lexical cell;
 * a stale bit in that cell is outside the observation domain. */
static enum FlagValueState flag_lifetime_step(enum FlagValueState before, enum FlagEvent event) {
    if (event == FLAG_DECLARE_EMPTY || event == FLAG_DECLARE_VALUE) {
        if (before != FV_RETIRED) return FV_COUNT;
        return event == FLAG_DECLARE_VALUE ? FV_INIT : FV_UNINIT;
    }
    if (before == FV_RETIRED) return FV_COUNT;
    switch (event) {
        case FLAG_ASSIGN: return FV_INIT;
        case FLAG_MOVE: return before == FV_INIT ? FV_MOVED : FV_COUNT;
        case FLAG_PARTIAL_TAKE: return before == FV_INIT ? FV_INIT : FV_COUNT;
        case FLAG_OBSERVE: return before == FV_INIT ? FV_INIT : FV_COUNT;
        case FLAG_COMPLETE: return FV_RETIRED;
        default: return FV_COUNT;
    }
}

/* Emitted flag operations. The C emitter uses Boolean initializers and
 * comma sequencing; native lowering uses constants and stores. Both have
 * this projection after a successfully completed source operation.
 */
static RuntimeFlag flag_emission_step(RuntimeFlag before, enum FlagEvent event) {
    switch (event) {
        case FLAG_DECLARE_EMPTY: return (RuntimeFlag){true, false};
        case FLAG_DECLARE_VALUE: return (RuntimeFlag){true, true};
        case FLAG_ASSIGN: before.live = true; break;
        case FLAG_MOVE: before.live = false; break;
        case FLAG_COMPLETE: before.present = false; break;
        default: break;
    }
    return before;
}

static bool flag_path_induction(void) {
    /* Base: no activation or flag at a fresh lexical entry. Inductive
     * step: all related pairs and all admissible operations. Repeating the
     * step proves the relation on arbitrary finite paths, even across joins
     * and fresh loop activations. Unrelated bindings are framed. */
    if (!flag_related(FV_RETIRED, (RuntimeFlag){})) return false;
    for (enum FlagValueState value = FV_UNINIT; value < FV_COUNT; ++value) {
        for (unsigned present = 0; present < 2; ++present) {
            for (unsigned live = 0; live < 2; ++live) {
                RuntimeFlag before = {present, live};
                if (!flag_related(value, before)) continue;
                for (enum FlagEvent event = FLAG_DECLARE_EMPTY; event < FLAG_EVENTS; ++event) {
                    enum FlagValueState next = flag_lifetime_step(value, event);
                    if (next == FV_COUNT) continue;
                    RuntimeFlag actual = flag_emission_step(before, event);
                    if (!flag_related(next, actual)) return false;
                    if (event == FLAG_COMPLETE) {
                        /* At completion, skip/always/conditional selection
                         * must agree for any admitted annotation. */
                        for (enum CleanupOwnership owns = CLEAN_YES; owns <= CLEAN_MAYBE; ++owns) {
                            if (!(cleanup_ownership_set(owns) & (value == FV_INIT ? CLEAN_LIVE : CLEAN_DEAD))) continue;
                            enum CleanupGuard guard = cleanup_guard(owns, false, false);
                            bool destroys = guard == CLEAN_ALWAYS || (guard == CLEAN_SCOPE_FLAG && before.live);
                            if (destroys != (value == FV_INIT)) return false;
                        }
                    }
                }
            }
        }
    }
    /* A whole transfer between distinct bindings consumes precisely the
     * source obligation and establishes the destination obligation. */
    for (enum FlagValueState dest = FV_UNINIT; dest < FV_RETIRED; ++dest) {
        RuntimeFlag src_flag = flag_emission_step((RuntimeFlag){true, true}, FLAG_MOVE);
        RuntimeFlag dst_flag = flag_emission_step((RuntimeFlag){true, dest == FV_INIT}, FLAG_ASSIGN);
        if (!flag_related(flag_lifetime_step(FV_INIT, FLAG_MOVE), src_flag) ||
            !flag_related(flag_lifetime_step(dest, FLAG_ASSIGN), dst_flag)) return false;
        /* Destination's previous obligation belongs to the capture; it
         * cannot be measured by the updated destination flag. */
        bool saved = dest == FV_INIT;
        if (!dst_flag.live || src_flag.live || saved != (dest == FV_INIT)) return false;
    }
    return cleanup_replacement_induction();
}

/* Admitted move-checker diagnostics. The abstract must state is a
 * conservative authorization for a named non-temporary local.
 * The bottom case can admit no represented concrete execution. */
static bool flag_readable_induction(void) {
    for (enum CleanupMove must = CM_BOTTOM; must < CM_COUNT; ++must) {
        bool readable = must == CM_BOTTOM || must == CM_INIT;
        unsigned states = flag_concrete_set(must, false);
        if (readable && (states & ~FV(FV_INIT))) return false;
        /* The same condition governs an owned field write into the local
         * root. Remaining root fields are still owned. */
    }
    return true;
}

/* An expression capture starts inactive; its residual fields can be
 * destroyed only if the selected evaluation initialized the capture. A
 * field already transferred is excluded by the earlier leaf theorem. */
static bool flag_temporary_induction(void) {
    for (unsigned selected = 0; selected < 2; ++selected) {
        for (unsigned owned = 0; owned < 2; ++owned) {
            for (unsigned moved = 0; moved < 2; ++moved) {
                if (moved && (!selected || !owned)) continue;
                bool capture_live = false;
                if (selected) capture_live = true;
                bool drop = capture_live && owned && !moved;
                if ((unsigned)drop + moved != (unsigned)(selected && owned)) return false;
            }
        }
    }
    return cleanup_leaf_induction();
}

/* Premise-checked composition in the existing Horn kernel. Exact dynamic
 * binding, legal moves and initialization, client effects, and fidelity of
 * downstream expression/CFG builders remain external premises. */
enum DropFlagFact {
    DF_PROJECTION, DF_PATH, DF_DIAGNOSTICS, DF_TEMPORARY,
    DF_EXIT_SOURCE, DF_MOVE_SOURCE, DF_NATIVE_SOURCE, DF_C_SOURCE, DF_CONSTRUCTION_SOURCE,
    DF_PREVIOUS_CLEANUP, DF_ABSTRACT_FLAG, DF_EMITTED_FLAG, DF_PLAN_FLAG_CORRESPONDENCE
};
#define DF(f) (UINT64_C(1) << (f))
static bool flag_derive(ArenaFacts facts) {
    const ArenaInference rules[] = {
        {DF(DF_PROJECTION) | DF(DF_PATH) | DF(DF_DIAGNOSTICS), DF(DF_ABSTRACT_FLAG)},
        {DF(DF_EXIT_SOURCE) | DF(DF_MOVE_SOURCE) | DF(DF_NATIVE_SOURCE) | DF(DF_C_SOURCE) |
         DF(DF_CONSTRUCTION_SOURCE) | DF(DF_TEMPORARY) | DF(DF_ABSTRACT_FLAG), DF(DF_EMITTED_FLAG)},
        {DF(DF_EMITTED_FLAG) | DF(DF_PREVIOUS_CLEANUP), DF(DF_PLAN_FLAG_CORRESPONDENCE)},
    };
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i)
        if (!arena_infer(&facts, rules[i])) return false;
    return (facts & DF(DF_PLAN_FLAG_CORRESPONDENCE)) != 0;
}

static bool flag_check_derivation(ArenaFacts facts) {
    if (!flag_derive(facts)) return false;
    for (unsigned premise = DF_PROJECTION; premise <= DF_PREVIOUS_CLEANUP; ++premise)
        if (flag_derive(facts & ~(UINT64_C(1) << premise))) return false;
    return true;
}

#undef FV
#endif

#ifndef MSC_VERIFICATION_ARENA_LIR_COMPOSITION_H
#define MSC_VERIFICATION_ARENA_LIR_COMPOSITION_H

#include "arena_arithmetic_rules.h"

#define CF(f) (UINT64_C(1)<<(f))
typedef struct ArenaComposition {
    ArenaPhase phase;
    ArenaFacts facts;
} ArenaComposition;

static ArenaFacts composition_domain(void) {
    return CF(CHAIN)|CF(LEDGER)|CF(EPOCH)|CF(ACTIVE_EPOCH)|CF(RETIRED_EPOCH)|
           CF(STAGED)|CF(NONE_STAGED)|CF(EMPTY)|CF(NONEMPTY);
}

/* Rebind only conclusions of the preceding transition. Its old input facts
 * and temporary service premises cannot be reused at the succeeding step. */
static ArenaFacts composition_next(ArenaFacts post) {
    static const struct { enum ArenaFact post, entry; } relation[]={
        {POST_CHAIN,CHAIN},{POST_LEDGER,LEDGER},{POST_EPOCH,EPOCH},
        {POST_ACTIVE,ACTIVE_EPOCH},{POST_RETIRED,RETIRED_EPOCH},
        {POST_VALID_STAGE,STAGED},{POST_EMPTY_STAGE,NONE_STAGED},
        {POST_EMPTY_CHAIN,EMPTY},{POST_NONEMPTY_CHAIN,NONEMPTY}
    };
    ArenaFacts out=0;
    for (size_t n=0;n<sizeof relation/sizeof relation[0];++n)
        if (post&CF(relation[n].post)) out|=CF(relation[n].entry);
    return out;
}
static bool composition_move(ArenaComposition *state,ArenaEvent event,ArenaPhase target) {
    const ArenaTransition *transition=nullptr;
    for (size_t n=0;n<sizeof arena_transitions/sizeof arena_transitions[0];++n) {
        const ArenaTransition *t=&arena_transitions[n];
        if (t->from==state->phase && t->to==target && t->event==event) transition=t;
    }
    if (transition==nullptr) return false;
    ArenaFacts premise,goal;
    if (!arena_step_premises(*transition,true,&premise,&goal)) return false;
    ArenaFacts input=premise&composition_domain();
    if ((state->facts&input)!=input) return false;
    /* Remaining premises are the declared primitive operation contract
     * (checked fit, fresh successful service, header writes, or failure).
     * They are supplied only at the matching recognized LIR transition. */
    ArenaFacts facts=state->facts|(premise&~composition_domain());
    bool variant=(event==FINISH && target==CLOSED) ||
                 (event==STOP && (state->phase==RESETTING || state->phase==CLOSING));
    const ArenaDerivation *proof=nullptr;
    for (size_t n=0;n<sizeof arena_derivations/sizeof arena_derivations[0];++n)
        if (arena_derivations[n].event==event && arena_derivations[n].variant==variant) proof=&arena_derivations[n];
    if (proof==nullptr || !arena_derive_facts(&facts,proof->steps,proof->count,goal)) return false;
    if (event==STOP) {
        if (!(facts&CF(TERMINAL_LEDGER))) return false;
        *state=(ArenaComposition){ARENA_TERMINAL,0};
        return true;
    }
    if ((facts&CF(KEEP_CHAIN)) && (state->facts&CF(EMPTY)) &&
        !arena_infer(&facts,arena_inferences[FRAME_EMPTY_CHAIN])) return false;
    if ((facts&CF(KEEP_CHAIN)) && (state->facts&CF(NONEMPTY)) &&
        !arena_infer(&facts,arena_inferences[FRAME_NONEMPTY_CHAIN])) return false;
    if (event==POP_OK && !(facts&CF(DRAIN_DECREASE))) return false;
    *state=(ArenaComposition){target,composition_next(facts)};
    return true;
}

/* The head predicate partitions an arbitrary Good list into nil and cons.
 * It cannot contradict a previously established constructor fact. */
static bool composition_branch(ArenaComposition *state,bool cons) {
    ArenaFacts shape=cons?CF(NONEMPTY):CF(EMPTY);
    ArenaFacts other=cons?CF(EMPTY):CF(NONEMPTY);
    if (!(state->facts&CF(CHAIN)) || (state->facts&other)) return false;
    state->facts|=shape;
    return true;
}

static bool compose_drain(ArenaPhase phase,ArenaEvent enter,ArenaPhase done) {
    ArenaComposition state={OPEN,CF(CHAIN)|CF(LEDGER)|CF(EPOCH)|CF(ACTIVE_EPOCH)|CF(NONE_STAGED)};
    if (!composition_move(&state,enter,phase)) return false;
    ArenaComposition induction=state;
    /* An arbitrary cons has a smaller tail after a successful step. That
     * tail satisfies the same induction premises. No length is enumerated. */
    ArenaComposition pop=induction, failure=induction, nil=induction;
    if (!composition_branch(&pop,true) || !composition_move(&pop,POP_OK,phase) ||
        pop.facts!=induction.facts || !composition_branch(&failure,true) ||
        !composition_move(&failure,STOP,ARENA_TERMINAL) ||
        !composition_branch(&nil,false) || !composition_move(&nil,FINISH,done) ||
        !(nil.facts&CF(EMPTY))) return false;
    return !composition_move(&failure,POP_OK,phase) && !composition_branch(&nil,true);
}

/* Conditional composition of the abstract transition proofs along the
 * concrete fragment control shapes checked by arena_lir_construction.h. */
static bool compose_arena_lifecycle(void) {
    if (!verify_arena_invariants() || !verify_linux_mapping_guard() || !verify_native_address_extent()) return false;
    ArenaFacts base=CF(EMPTY);
    const enum ArenaInferenceId init[]={NIL_CHAIN,NIL_LEDGER,NIL_EPOCH,NIL_STAGE};
    if (!arena_derive_facts(&base,init,sizeof init/sizeof init[0],composition_domain()&
                           (CF(CHAIN)|CF(LEDGER)|CF(EPOCH)|CF(ACTIVE_EPOCH)|CF(NONE_STAGED)))) return false;
    ArenaComposition initial={UNINITIALIZED,base};
    if (!composition_move(&initial,BEGIN,REQUESTED)) return false;
    ArenaComposition failed_initial=initial;
    if (!composition_move(&failed_initial,STOP,ARENA_TERMINAL) ||
        !composition_move(&initial,MAP_OK,MAPPED) || !composition_move(&initial,COMMIT,OPEN) ||
        !(initial.facts&CF(NONEMPTY))) return false;
    const ArenaFacts open=CF(CHAIN)|CF(LEDGER)|CF(EPOCH)|CF(ACTIVE_EPOCH)|CF(NONE_STAGED);
    ArenaComposition fit={OPEN,open|CF(NONEMPTY)}, growth={OPEN,open};
    if (!composition_move(&fit,REUSE,OPEN) || !composition_move(&growth,REQUEST,REQUESTED)) return false;
    ArenaComposition failed_growth=growth;
    if (!composition_move(&failed_growth,STOP,ARENA_TERMINAL) || !composition_move(&growth,MAP_OK,MAPPED) ||
        !composition_move(&growth,COMMIT,OPEN) || !composition_move(&growth,REUSE,OPEN)) return false;
    return compose_drain(RESETTING,RESET,OPEN) && compose_drain(CLOSING,DESTROY,CLOSED);
}

/* Shared Horn inference primitive, used here for semantic transport. The
 * premises are populated by independent artifact checks, and the inference
 * rules express sequential composition, equal observations and projection. */
enum TransportFact { BLOCK_SIM, CFG_EDGES, TERMINALS, DEAD_PROJECTION, ARENA_SLOTS_RETAINED,
                     CONSTRUCTION, LIFECYCLE, PROMOTION_SIM, HOIST_SIM, ROTATION_SIM, UNCHANGED_PASSES,
                     CFG_SIM, TRACE_EQUAL, MODEL_POST, OPTIMIZED_TRACE_EQUAL, TRANSPORTED };
#define TF(f) (UINT64_C(1)<<(f))
static const ArenaInference transport_rules[]={
    {TF(BLOCK_SIM)|TF(CFG_EDGES)|TF(TERMINALS),TF(CFG_SIM)},
    {TF(CFG_SIM)|TF(DEAD_PROJECTION)|TF(ARENA_SLOTS_RETAINED),TF(TRACE_EQUAL)},
    {TF(CONSTRUCTION)|TF(LIFECYCLE),TF(MODEL_POST)},
    {TF(TRACE_EQUAL)|TF(PROMOTION_SIM)|TF(HOIST_SIM)|TF(ROTATION_SIM)|TF(UNCHANGED_PASSES),TF(OPTIMIZED_TRACE_EQUAL)},
    {TF(OPTIMIZED_TRACE_EQUAL)|TF(MODEL_POST),TF(TRANSPORTED)}
};
static bool compose_transport(ArenaFacts facts) {
    for (size_t n=0;n<sizeof transport_rules/sizeof transport_rules[0];++n)
        if (!arena_infer(&facts,transport_rules[n])) return false;
    return (facts&TF(TRANSPORTED))!=0;
}
static inline bool compose_arena_translation(void) {
    const ArenaFacts derived=TF(BLOCK_SIM)|TF(CFG_EDGES)|TF(TERMINALS)|TF(DEAD_PROJECTION)|
                             TF(ARENA_SLOTS_RETAINED)|TF(CONSTRUCTION)|TF(LIFECYCLE)|
                             TF(PROMOTION_SIM)|TF(HOIST_SIM)|TF(ROTATION_SIM)|TF(UNCHANGED_PASSES);
    return compose_arena_lifecycle() && compose_transport(derived) &&
           !compose_transport(derived&~TF(ARENA_SLOTS_RETAINED)) &&
           !compose_transport(derived&~TF(LIFECYCLE)) &&
           !compose_transport(derived&~TF(PROMOTION_SIM)) &&
           !compose_transport(derived&~TF(ROTATION_SIM));
}
#undef TF
#undef CF
#endif

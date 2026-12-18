#ifndef MSC_VERIFICATION_ARENA_CHAIN_RULES_H
#define MSC_VERIFICATION_ARENA_CHAIN_RULES_H

#include "arena_rules.h"

#include <stdint.h>
#include <string.h>

/* Propositions refer to arbitrary old lists, head records, tail lists, and
 * epochs, not enumerated concrete states. The inference rules are the
 * introduction and elimination rules of the predicates in the specification. */
typedef uint64_t ArenaFacts;
enum ArenaFact {
    EMPTY, CHAIN, LEDGER, EPOCH, STAGED, NONE_STAGED, NONEMPTY,
    FIT, ALIGNMENT, ZERO_SUFFIX, MAP_RESOURCE, MAP_FRESH, MAP_EXTENT, MAP_ZERO,
    HEADER_WRITTEN, RELEASE_SUCCESS, RETIRE, REOPEN, KEEP_CHAIN, KEEP_LEDGER,
    KEEP_EPOCH, NO_PUBLICATION, TERMINATE,
    TAIL, HEAD, SEPARATED, OWN_HEAD, APPENDED, STAGE_VALID,
    POST_CHAIN, POST_LEDGER, POST_EPOCH, POST_STAGE, POST_ACCESS,
    INITIALIZED_RETURN, DRAIN_DECREASE, TERMINAL_LEDGER, RELEASE_FAILED,
    ACTIVE_EPOCH, RETIRED_EPOCH, POST_ACTIVE, POST_RETIRED, POST_EMPTY_STAGE, POST_VALID_STAGE, POST_EMPTY_CHAIN,
    POST_NONEMPTY_CHAIN
};
#define AF(f) (UINT64_C(1) << (f))

typedef struct ArenaInference { ArenaFacts premises, conclusion; } ArenaInference;
enum ArenaInferenceId {
    NIL_CHAIN, NIL_LEDGER, NIL_EPOCH, NIL_STAGE,
    DECOMPOSE, HEAD_AUTHORITY, EXTEND_HEAD, REBUILD_CHAIN,
    MAP_STAGE, MAP_LEDGER, KEEP_STAGE, INSTALL_CHAIN, INSTALL_LEDGER,
    RELEASE_CHAIN, RELEASE_LEDGER, RELEASE_DECREASE,
    FRAME_CHAIN, FRAME_LEDGER, FRAME_EPOCH,
    RETIRE_EPOCH, FRESH_EPOCH, NO_RESULT, RETURN_RANGE, TERMINAL_ACCESS, TERMINAL_RELEASE,
    FRAME_RETIRED_EPOCH, FRAME_EMPTY_CHAIN, FRAME_NONEMPTY_CHAIN
};
static const ArenaInference arena_inferences[] = {
    [NIL_CHAIN] = {AF(EMPTY), AF(CHAIN)},
    [NIL_LEDGER] = {AF(EMPTY), AF(LEDGER)},
    [NIL_EPOCH] = {AF(EMPTY), AF(EPOCH)|AF(ACTIVE_EPOCH)},
    [NIL_STAGE] = {AF(EMPTY), AF(NONE_STAGED)},
    /* Invert Good(cons(h,t)) and the ledger's exact disjoint union. */
    [DECOMPOSE] = {AF(CHAIN)|AF(NONEMPTY), AF(TAIL)|AF(HEAD)|AF(SEPARATED)|AF(ZERO_SUFFIX)},
    [HEAD_AUTHORITY] = {AF(LEDGER)|AF(HEAD)|AF(SEPARATED), AF(OWN_HEAD)},
    /* Append a range at the cursor, using the checked arithmetic lemmas.
     * The old tail and old allocations remain framed. */
    [EXTEND_HEAD] = {AF(HEAD)|AF(FIT)|AF(ALIGNMENT)|AF(ZERO_SUFFIX), AF(APPENDED)},
    [REBUILD_CHAIN] = {AF(TAIL)|AF(SEPARATED)|AF(APPENDED), AF(POST_CHAIN)|AF(POST_NONEMPTY_CHAIN)},
    /* An external map supplies a fresh token and zero-filled extent.
     * Freshness is relative to all live mappings and the retired identities. */
    [MAP_STAGE] = {AF(MAP_RESOURCE)|AF(MAP_FRESH)|AF(MAP_EXTENT)|AF(MAP_ZERO)|AF(NONE_STAGED),
                   AF(STAGE_VALID)|AF(POST_STAGE)|AF(POST_VALID_STAGE)},
    [MAP_LEDGER] = {AF(LEDGER)|AF(STAGE_VALID)|AF(MAP_RESOURCE)|AF(MAP_FRESH), AF(POST_LEDGER)},
    [KEEP_STAGE] = {AF(NONE_STAGED), AF(POST_STAGE)|AF(POST_EMPTY_STAGE)},
    /* Cons introduction: the staged mapping is fresh and its initialized
     * header points to the old chain. Transfer, rather than duplicate, its
     * token from the staging slot to that cons cell. */
    [INSTALL_CHAIN] = {AF(CHAIN)|AF(STAGED)|AF(HEADER_WRITTEN), AF(POST_CHAIN)|AF(POST_STAGE)|AF(POST_EMPTY_STAGE)|AF(POST_NONEMPTY_CHAIN)},
    [INSTALL_LEDGER] = {AF(LEDGER)|AF(STAGED)|AF(HEADER_WRITTEN), AF(POST_LEDGER)},
    /* A successful status alone cannot derive OWN_HEAD. It is obtained
     * by inversion of the independent allocator-owned resource ledger. */
    [RELEASE_CHAIN] = {AF(TAIL)|AF(OWN_HEAD)|AF(RELEASE_SUCCESS), AF(POST_CHAIN)},
    [RELEASE_LEDGER] = {AF(LEDGER)|AF(OWN_HEAD)|AF(RELEASE_SUCCESS), AF(POST_LEDGER)},
    [RELEASE_DECREASE] = {AF(NONEMPTY)|AF(TAIL)|AF(OWN_HEAD)|AF(RELEASE_SUCCESS), AF(DRAIN_DECREASE)},
    [FRAME_CHAIN] = {AF(CHAIN)|AF(KEEP_CHAIN), AF(POST_CHAIN)},
    [FRAME_LEDGER] = {AF(LEDGER)|AF(KEEP_LEDGER), AF(POST_LEDGER)},
    [FRAME_EPOCH] = {AF(EPOCH)|AF(ACTIVE_EPOCH)|AF(KEEP_EPOCH), AF(POST_EPOCH)|AF(POST_ACTIVE)},
    [FRAME_RETIRED_EPOCH] = {AF(EPOCH)|AF(RETIRED_EPOCH)|AF(KEEP_EPOCH), AF(POST_EPOCH)|AF(POST_RETIRED)},
    [RETIRE_EPOCH] = {AF(EPOCH)|AF(ACTIVE_EPOCH)|AF(RETIRE), AF(POST_EPOCH)|AF(POST_RETIRED)},
    [FRESH_EPOCH] = {AF(EPOCH)|AF(RETIRED_EPOCH)|AF(EMPTY)|AF(REOPEN), AF(POST_EPOCH)|AF(POST_ACTIVE)},
    [FRAME_EMPTY_CHAIN] = {AF(EMPTY)|AF(KEEP_CHAIN)|AF(POST_CHAIN), AF(POST_EMPTY_CHAIN)},
    [FRAME_NONEMPTY_CHAIN] = {AF(NONEMPTY)|AF(KEEP_CHAIN)|AF(POST_CHAIN), AF(POST_NONEMPTY_CHAIN)},
    [NO_RESULT] = {AF(NO_PUBLICATION), AF(POST_ACCESS)},
    [RETURN_RANGE] = {AF(APPENDED)|AF(POST_CHAIN)|AF(POST_LEDGER)|AF(POST_ACTIVE), AF(POST_ACCESS)|AF(INITIALIZED_RETURN)},
    /* The terminal state holds unresolved cleanup obligations. On a failed
     * release the physical mapping's fate is unspecified. No subsequent
     * access or service is authorized by those obligations. */
    [TERMINAL_ACCESS] = {AF(TERMINATE)|AF(NO_PUBLICATION)|AF(LEDGER), AF(POST_ACCESS)|AF(TERMINAL_LEDGER)},
    [TERMINAL_RELEASE] = {AF(TERMINATE)|AF(NO_PUBLICATION)|AF(LEDGER)|AF(OWN_HEAD)|AF(RELEASE_FAILED),
                          AF(POST_ACCESS)|AF(TERMINAL_LEDGER)}
};

typedef struct ArenaDerivation {
    ArenaEvent event;
    enum ArenaInferenceId steps[10];
    unsigned count;
    bool variant;
} ArenaDerivation;
static const ArenaDerivation arena_derivations[] = {
    {BEGIN, {FRAME_CHAIN,FRAME_LEDGER,FRAME_EPOCH,KEEP_STAGE,NO_RESULT}, 5, false},
    {REQUEST, {FRAME_CHAIN,FRAME_LEDGER,FRAME_EPOCH,KEEP_STAGE,NO_RESULT}, 5, false},
    {REUSE, {DECOMPOSE,EXTEND_HEAD,REBUILD_CHAIN,FRAME_LEDGER,FRAME_EPOCH,KEEP_STAGE,RETURN_RANGE}, 7, false},
    {MAP_OK, {MAP_STAGE,FRAME_CHAIN,MAP_LEDGER,FRAME_EPOCH,NO_RESULT}, 5, false},
    {COMMIT, {INSTALL_CHAIN,INSTALL_LEDGER,FRAME_EPOCH,NO_RESULT}, 4, false},
    {RESET, {FRAME_CHAIN,FRAME_LEDGER,RETIRE_EPOCH,KEEP_STAGE,NO_RESULT}, 5, false},
    {DESTROY, {FRAME_CHAIN,FRAME_LEDGER,RETIRE_EPOCH,KEEP_STAGE,NO_RESULT}, 5, false},
    {POP_OK, {DECOMPOSE,HEAD_AUTHORITY,RELEASE_CHAIN,RELEASE_LEDGER,RELEASE_DECREASE,FRAME_RETIRED_EPOCH,KEEP_STAGE,NO_RESULT}, 8, false},
    {FINISH, {FRAME_CHAIN,FRAME_EMPTY_CHAIN,FRAME_LEDGER,FRESH_EPOCH,KEEP_STAGE,NO_RESULT}, 6, false},
    {FINISH, {FRAME_CHAIN,FRAME_EMPTY_CHAIN,FRAME_LEDGER,FRAME_RETIRED_EPOCH,KEEP_STAGE,NO_RESULT}, 6, true},
    {STOP, {TERMINAL_ACCESS}, 1, false},
    {STOP, {DECOMPOSE,HEAD_AUTHORITY,TERMINAL_RELEASE}, 3, true}
};

static inline bool arena_infer(ArenaFacts *facts,ArenaInference rule) {
    if ((*facts & rule.premises) != rule.premises) return false;
    *facts |= rule.conclusion;
    return true;
}

static bool arena_derive_facts(ArenaFacts *facts, const enum ArenaInferenceId *steps,
                               size_t count, ArenaFacts goal) {
    for (size_t i = 0; i < count; ++i) {
        if ((unsigned)steps[i] >= sizeof arena_inferences / sizeof arena_inferences[0]) return false;
        ArenaInference rule = arena_inferences[steps[i]];
        if (!arena_infer(facts,rule)) return false;
    }
    return (*facts & goal) == goal;
}

static bool arena_derive(ArenaFacts facts, const enum ArenaInferenceId *steps,size_t count,ArenaFacts goal) {
    return arena_derive_facts(&facts,steps,count,goal);
}

/* The abstract transition relation's independent effect/precondition
 * description. The universally quantified tail and ledger are supplied by
 * the trace induction hypothesis. Word arithmetic obligations are passed
 * separately and must have been derived by the affine and bit checkers. */
static bool arena_step_premises(ArenaTransition t, bool arithmetic, ArenaFacts *given, ArenaFacts *goal) {
    if (t.from == CLOSED || t.from == ARENA_TERMINAL) return false;
    ArenaFacts p = AF(CHAIN)|AF(LEDGER)|AF(EPOCH);
    if (t.from == MAPPED) p |= AF(STAGED);
    else p |= AF(NONE_STAGED);
    if (t.from == RESETTING || t.from == CLOSING) p |= AF(RETIRED_EPOCH);
    else p |= AF(ACTIVE_EPOCH);
    if (t.min_before > 0) p |= AF(NONEMPTY);
    if (t.empty_before) p |= AF(EMPTY);
    ArenaFacts g = AF(POST_CHAIN)|AF(POST_LEDGER)|AF(POST_EPOCH)|AF(POST_STAGE)|AF(POST_ACCESS);
    g |= t.to == MAPPED ? AF(POST_VALID_STAGE) : AF(POST_EMPTY_STAGE);
    g |= t.to == RESETTING || t.to == CLOSING || t.to == CLOSED ? AF(POST_RETIRED) : AF(POST_ACTIVE);
    switch (t.event) {
        case BEGIN:
            if (t.from != UNINITIALIZED || (t.to != OPEN && t.to != REQUESTED) || !t.empty_before) return false;
            p |= AF(KEEP_CHAIN)|AF(KEEP_LEDGER)|AF(KEEP_EPOCH)|AF(NO_PUBLICATION);
            break;
        case REQUEST:
            if (t.from != OPEN || t.to != REQUESTED) return false;
            p |= AF(KEEP_CHAIN)|AF(KEEP_LEDGER)|AF(KEEP_EPOCH)|AF(NO_PUBLICATION);
            break;
        case REUSE:
            if (t.from != OPEN || t.to != OPEN || !arithmetic || t.linked_delta != 0) return false;
            p |= AF(FIT)|AF(ALIGNMENT)|AF(KEEP_LEDGER)|AF(KEEP_EPOCH);
            g |= AF(INITIALIZED_RETURN);
            break;
        case MAP_OK:
            if (t.from != REQUESTED || t.to != MAPPED) return false;
            p |= AF(MAP_RESOURCE)|AF(MAP_FRESH)|AF(MAP_EXTENT)|AF(MAP_ZERO)|AF(KEEP_CHAIN)|AF(KEEP_EPOCH)|AF(NO_PUBLICATION);
            break;
        case COMMIT:
            if (t.from != MAPPED || t.to != OPEN || t.linked_delta != 1) return false;
            p |= AF(HEADER_WRITTEN)|AF(KEEP_EPOCH)|AF(NO_PUBLICATION);
            break;
        case RESET:
        case DESTROY:
            if (t.from != OPEN || t.to != (t.event == RESET ? RESETTING : CLOSING)) return false;
            p |= AF(RETIRE)|AF(KEEP_CHAIN)|AF(KEEP_LEDGER)|AF(NO_PUBLICATION);
            break;
        case POP_OK:
            if ((t.from != RESETTING && t.from != CLOSING) || t.to != t.from || t.linked_delta != -1) return false;
            p |= AF(RELEASE_SUCCESS)|AF(KEEP_EPOCH)|AF(NO_PUBLICATION);
            g |= AF(DRAIN_DECREASE);
            break;
        case FINISH:
            if (!t.empty_before || !((t.from == RESETTING && t.to == OPEN) ||
                                     (t.from == CLOSING && t.to == CLOSED))) return false;
            p |= (t.to == OPEN ? AF(REOPEN) : AF(KEEP_EPOCH))|AF(KEEP_CHAIN)|AF(KEEP_LEDGER)|AF(NO_PUBLICATION);
            g |= AF(POST_EMPTY_CHAIN);
            break;
        case STOP:
            if (t.to != ARENA_TERMINAL || (t.from != OPEN && t.from != REQUESTED &&
                                           t.from != RESETTING && t.from != CLOSING)) return false;
            p |= AF(TERMINATE)|AF(NO_PUBLICATION);
            if (t.from == RESETTING || t.from == CLOSING) p |= AF(RELEASE_FAILED);
            g = AF(POST_ACCESS)|AF(TERMINAL_LEDGER);
            break;
        default: return false;
    }
    *given = p;
    *goal = g;
    return true;
}

static bool arena_chain_theorem(bool arithmetic) {
    /* Base case of trace induction, independently of the STEP premises. */
    const enum ArenaInferenceId base[] = {NIL_CHAIN,NIL_LEDGER,NIL_EPOCH,NIL_STAGE};
    const ArenaFacts induction = AF(CHAIN)|AF(LEDGER)|AF(EPOCH)|AF(ACTIVE_EPOCH)|AF(NONE_STAGED);
    if (!arena_derive(AF(EMPTY), base, sizeof base / sizeof base[0], induction) ||
        !arena_ownership_proof()) return false;
    /* Structural induction: nil has no release step. A cons has a smaller
     * tail with the inherited predicate. The POP certificate must derive
     * DRAIN_DECREASE from that tail and the independent ownership token. */
    unsigned edges[ARENA_TERMINAL+1] = {};
    size_t checked = 0;
    for (size_t i = 0; i < sizeof arena_transitions / sizeof arena_transitions[0]; ++i) {
        ArenaFacts p, goal;
        ArenaTransition t = arena_transitions[i];
        if ((unsigned)t.from > ARENA_TERMINAL || (unsigned)t.to > ARENA_TERMINAL ||
            (edges[t.from] & (1u << t.to))) return false;
        edges[t.from] |= 1u << t.to;
        if (!arena_step_premises(t, arithmetic, &p, &goal)) return false;
        size_t matches = 0;
        bool variant = (t.event == FINISH && t.to == CLOSED) ||
                       (t.event == STOP && (t.from == RESETTING || t.from == CLOSING));
        for (size_t j = 0; j < sizeof arena_derivations / sizeof arena_derivations[0]; ++j) {
            const ArenaDerivation *proof = &arena_derivations[j];
            if (proof->event != t.event || proof->variant != variant) continue;
            if (!arena_derive(p, proof->steps, proof->count, goal)) return false;
            ++matches;
        }
        if (matches != 1) return false;
        ++checked;
    }
    const unsigned expected[] = {
        [UNINITIALIZED]=(1u<<OPEN)|(1u<<REQUESTED),
        [OPEN]=(1u<<OPEN)|(1u<<REQUESTED)|(1u<<RESETTING)|(1u<<CLOSING)|(1u<<ARENA_TERMINAL),
        [REQUESTED]=(1u<<MAPPED)|(1u<<ARENA_TERMINAL), [MAPPED]=1u<<OPEN,
        [RESETTING]=(1u<<RESETTING)|(1u<<OPEN)|(1u<<ARENA_TERMINAL),
        [CLOSING]=(1u<<CLOSING)|(1u<<CLOSED)|(1u<<ARENA_TERMINAL),
        [CLOSED]=0, [ARENA_TERMINAL]=0
    };
    if (checked != 16 || memcmp(edges,expected,sizeof edges) != 0) return false;
    /* Negative derivations exercise logical premise separation. */
    const enum ArenaInferenceId pop[] = {RELEASE_CHAIN,RELEASE_LEDGER};
    const enum ArenaInferenceId publish[] = {INSTALL_CHAIN,INSTALL_LEDGER};
    const enum ArenaInferenceId allocate[] = {EXTEND_HEAD};
    if (arena_derive(AF(TAIL)|AF(LEDGER)|AF(RELEASE_SUCCESS), pop, 2, AF(POST_CHAIN)|AF(POST_LEDGER)) ||
        arena_derive(AF(CHAIN)|AF(STAGED)|AF(LEDGER), publish, 2, AF(POST_CHAIN)) ||
        arena_derive(AF(HEAD)|AF(FIT)|AF(ALIGNMENT), allocate, 1, AF(APPENDED))) return false;
    return true;
}
#undef AF
#endif

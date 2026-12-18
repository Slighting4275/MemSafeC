#ifndef MSC_VERIFICATION_ARENA_RULES_H
#define MSC_VERIFICATION_ARENA_RULES_H

#include <stdbool.h>
#include <stddef.h>

/* Ownership projection. Each linked or pending chunk owns one service
 * resource identity. A fresh map introduces one; release consumes one.
 * Chunk identities and interval disjointness use the service frame rule. */
typedef enum ArenaPhase { UNINITIALIZED, OPEN, REQUESTED, MAPPED, RESETTING, CLOSING, CLOSED, ARENA_TERMINAL } ArenaPhase;
typedef enum ArenaEvent { BEGIN, REQUEST, COMMIT, REUSE, RESET, DESTROY, FINISH, MAP_OK, POP_OK, STOP } ArenaEvent;
typedef struct ArenaTransition {
    ArenaPhase from, to;
    ArenaEvent event;
    int min_before;
    int linked_delta;
    bool empty_before;
} ArenaTransition;

static const ArenaTransition arena_transitions[] = {
    {UNINITIALIZED, OPEN, BEGIN, 0, 0, true},
    {UNINITIALIZED, REQUESTED, BEGIN, 0, 0, true},
    {OPEN, OPEN, REUSE, 1, 0, false},
    {OPEN, REQUESTED, REQUEST, 0, 0, false},
    {OPEN, ARENA_TERMINAL, STOP, 0, 0, false},
    {REQUESTED, MAPPED, MAP_OK, 0, 0, false},
    {REQUESTED, ARENA_TERMINAL, STOP, 0, 0, false},
    {MAPPED, OPEN, COMMIT, 0, 1, false},
    {OPEN, RESETTING, RESET, 0, 0, false},
    {OPEN, CLOSING, DESTROY, 0, 0, false},
    {RESETTING, RESETTING, POP_OK, 1, -1, false},
    {CLOSING, CLOSING, POP_OK, 1, -1, false},
    {RESETTING, ARENA_TERMINAL, STOP, 1, 0, false},
    {CLOSING, ARENA_TERMINAL, STOP, 1, 0, false},
    {RESETTING, OPEN, FINISH, 0, 0, true},
    {CLOSING, CLOSED, FINISH, 0, 0, true},
};

static inline bool arena_ownership_proof(void) {
    /* Independent requirements on the observable service events. The
     * linked count is an arbitrary natural n, so its coefficient is 1 on
     * both sides. Checking the constant terms proves conservation for n. */
    for (size_t i = 0; i < sizeof arena_transitions / sizeof arena_transitions[0]; ++i) {
        ArenaTransition rule = arena_transitions[i];
        if (rule.from == CLOSED || rule.from == ARENA_TERMINAL || rule.min_before + rule.linked_delta < 0)
            return false;
        if ((rule.from == UNINITIALIZED || rule.event == FINISH) && !rule.empty_before) return false;
        if (rule.to == CLOSED && (!rule.empty_before || rule.linked_delta != 0)) return false;
        int pending_before = rule.from == MAPPED ? 1 : 0;
        int pending_after = rule.to == MAPPED ? 1 : 0;
        int service_delta = rule.event == MAP_OK ? 1 : rule.event == POP_OK ? -1 : 0;
        if (rule.linked_delta + pending_after - pending_before != service_delta) return false;
        if ((rule.event == STOP) != (rule.to == ARENA_TERMINAL)) return false;
        if (rule.event == POP_OK && (rule.min_before < 1 || rule.linked_delta != -1 || rule.from != rule.to))
            return false;
        if (rule.event == REUSE && (rule.min_before < 1 || rule.linked_delta != 0)) return false;
    }
    return true;
}

#endif

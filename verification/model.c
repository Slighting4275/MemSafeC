#include "core.h"
#include "test_process.h"

#include <inttypes.h>

enum { MAX_GENERATION = 3, STATE_CAPACITY = 32768 };
enum { SHARED_A = 1, SHARED_B = 2, EXCLUSIVE = 4 };

typedef struct State {
    unsigned owner;             /* 1 or 2, or 0 after drop */
    unsigned loans;             /* two shared readers or one exclusive writer */
    unsigned generation;        /* 1..MAX_GENERATION, or 0 after arena exit */
    unsigned saved_generation;  /* previously captured arena reference */
    unsigned second_generation; /* independent alias, invalidated by the same reset */
    unsigned child_loan;        /* 0, shared reborrow, or exclusive reborrow */
    bool initialized;
    bool arena_initialized;
    bool dropped;
} State;

typedef enum Action {
    INITIALIZE, MOVE, READ_OWNER, DROP, BORROW_A, BORROW_B, BORROW_MUT,
    RELEASE_A, RELEASE_B, RELEASE_MUT, REBORROW_SHARED, REBORROW_MUT,
    READ_PARENT, WRITE_CHILD, END_CHILD, ARENA_ALLOC, ARENA_CAPTURE,
    ARENA_CAPTURE_OTHER, ARENA_READ, ARENA_READ_OTHER, ARENA_RESET, ARENA_EXIT, ACTION_COUNT
} Action;

static bool transition(State *state, Action action) {
    switch (action) {
        case INITIALIZE:
            if (state->owner == 0 || state->initialized) return false;
            state->initialized = true;
            return true;
        case MOVE:
            if (!state->initialized || state->loans != 0) return false;
            state->owner = 3 - state->owner;
            return true;
        case READ_OWNER:
            return state->initialized && state->loans != EXCLUSIVE;
        case DROP:
            if (!state->initialized || state->loans != 0) return false;
            state->owner = 0;
            state->initialized = false;
            state->dropped = true;
            return true;
        case BORROW_A:
        case BORROW_B:
        case BORROW_MUT: {
            const unsigned loan = 1u << (action - BORROW_A);
            const unsigned conflicts = loan == EXCLUSIVE ? SHARED_A | SHARED_B | EXCLUSIVE
                                                          : loan | EXCLUSIVE;
            if (!state->initialized || (state->loans & conflicts) != 0) return false;
            state->loans |= loan;
            return true;
        }
        case RELEASE_A:
        case RELEASE_B:
        case RELEASE_MUT: {
            const unsigned loan = 1u << (action - RELEASE_A);
            if ((state->loans & loan) == 0) return false;
            if (loan == EXCLUSIVE && state->child_loan != 0) return false;
            state->loans &= ~loan;
            return true;
        }
        case REBORROW_SHARED:
        case REBORROW_MUT:
            if (state->loans != EXCLUSIVE || state->child_loan != 0) return false;
            state->child_loan = action == REBORROW_SHARED ? 1u : 2u;
            return true;
        case READ_PARENT:
            return state->loans == EXCLUSIVE && state->child_loan == 0;
        case WRITE_CHILD:
            return state->child_loan == 2;
        case END_CHILD:
            if (state->child_loan == 0) return false;
            state->child_loan = 0;
            return true;
        case ARENA_ALLOC:
            if (state->generation == 0 || state->arena_initialized) return false;
            state->arena_initialized = true;
            return true;
        case ARENA_CAPTURE:
            if (!state->arena_initialized) return false;
            state->saved_generation = state->generation;
            return true;
        case ARENA_CAPTURE_OTHER:
            if (!state->arena_initialized) return false;
            state->second_generation = state->generation;
            return true;
        case ARENA_READ:
            return state->arena_initialized && state->saved_generation == state->generation;
        case ARENA_READ_OTHER:
            return state->arena_initialized && state->second_generation == state->generation;
        case ARENA_RESET:
            if (state->generation == 0 || state->generation == MAX_GENERATION) return false;
            ++state->generation;
            state->arena_initialized = false;
            return true;
        case ARENA_EXIT:
            if (state->generation == 0) return false;
            state->generation = 0;
            state->arena_initialized = false;
            return true;
        case ACTION_COUNT:
            return false;
    }
    return false;
}

static unsigned key(State state) {
    return state.owner | (state.loans << 2) | (state.generation << 5) |
           (state.saved_generation << 7) | ((unsigned)state.initialized << 9) |
           ((unsigned)state.arena_initialized << 10) | (state.second_generation << 11) |
           (state.child_loan << 13);
}

static void check_invariants(State state) {
    REQUIRE(state.owner <= 2);
    REQUIRE(state.generation <= MAX_GENERATION && state.saved_generation <= MAX_GENERATION);
    REQUIRE(state.second_generation <= MAX_GENERATION && state.child_loan <= 2);
    REQUIRE((state.owner == 0) == state.dropped);
    REQUIRE(state.owner != 0 || !state.initialized);
    REQUIRE(state.loans == 0 || state.initialized);
    REQUIRE((state.loans & EXCLUSIVE) == 0 || state.loans == EXCLUSIVE);
    REQUIRE(state.child_loan == 0 || state.loans == EXCLUSIVE);
    REQUIRE(state.generation != 0 || !state.arena_initialized);
    REQUIRE(state.generation == 0 || state.saved_generation <= state.generation);
    REQUIRE(state.generation == 0 || state.second_generation <= state.generation);
}

static void check_step(State before, State after, Action action, bool allowed) {
    check_invariants(after);
    if (!allowed) REQUIRE(key(before) == key(after) && before.dropped == after.dropped);
    if (before.dropped) REQUIRE(after.dropped);
    if (action == READ_OWNER) REQUIRE(allowed == (before.initialized && before.loans != EXCLUSIVE));
    if (action == MOVE) {
        REQUIRE(allowed == (before.initialized && before.loans == 0));
        if (allowed) REQUIRE(before.owner != after.owner && after.initialized);
    }
    if (action == DROP) {
        REQUIRE(allowed == (before.initialized && before.loans == 0));
        if (allowed) REQUIRE(after.dropped && after.owner == 0 && !after.initialized);
    }
    if (action == ARENA_READ || action == ARENA_READ_OTHER) {
        const unsigned captured = action == ARENA_READ ? before.saved_generation : before.second_generation;
        const bool live = before.generation != 0 && captured == before.generation;
        REQUIRE(allowed == (live && before.arena_initialized));
    }
    if (action == WRITE_CHILD) REQUIRE(allowed == (before.child_loan == 2 && before.initialized));
    if (action == READ_PARENT) REQUIRE(allowed == (before.loans == EXCLUSIVE && before.child_loan == 0));
    if (before.child_loan != 0 && action == RELEASE_MUT) REQUIRE(!allowed);
    if (allowed && action == ARENA_CAPTURE) REQUIRE(after.second_generation == before.second_generation);
    if (allowed && action == ARENA_CAPTURE_OTHER) REQUIRE(after.saved_generation == before.saved_generation);
    if (allowed && (action == ARENA_RESET || action == ARENA_EXIT)) {
        REQUIRE(!after.arena_initialized && after.generation != before.generation);
        REQUIRE(after.saved_generation == before.saved_generation);
        REQUIRE(after.second_generation == before.second_generation);
    }
}

static void explore(void) {
    static State queue[STATE_CAPACITY];
    static bool visited[STATE_CAPACITY];
    unsigned allowed[ACTION_COUNT] = {}, refused[ACTION_COUNT] = {};
    queue[0] = (State){ .owner = 1, .generation = 1 };
    visited[key(queue[0])] = true;
    size_t count = 1;
    uint64_t trace = UINT64_C(14695981039346656037);
    for (size_t cursor = 0; cursor < count; ++cursor) {
        const State before = queue[cursor];
        for (Action action = INITIALIZE; action < ACTION_COUNT; ++action) {
            State after = before;
            const bool accepted = transition(&after, action);
            check_step(before, after, action, accepted);
            if (accepted) ++allowed[action];
            else ++refused[action];
            const unsigned index = key(after);
            REQUIRE(index < STATE_CAPACITY);
            trace ^= ((uint64_t)key(before) << 32) | ((uint64_t)index << 8) |
                     ((uint64_t)action << 1) | (uint64_t)accepted;
            trace *= UINT64_C(1099511628211);
            if (visited[index]) continue;
            REQUIRE(count < STATE_CAPACITY);
            visited[index] = true;
            queue[count++] = after;
        }
    }
    for (size_t i = 0; i < ACTION_COUNT; ++i) REQUIRE(allowed[i] != 0 && refused[i] != 0);
    printf("PASS finite state model: %zu reachable states, %zu transitions, all %d actions accepted and rejected\n",
           count, count * ACTION_COUNT, ACTION_COUNT);
    printf("Ownership model limits: %u generations, 2 capture slots, 1 child loan, transition fold %016" PRIx64 "\n",
           MAX_GENERATION, trace);
}

static void check_words(void) {
    const CoreEnv env = { .cells = { 9, 17, 4 } };
    for (unsigned left = 0; left < 256; ++left) {
        for (unsigned right = 0; right < 256; ++right) {
            CoreResult add = core_add(UINT32_MAX - left, right);
            REQUIRE(add.outcome == CORE_VALUE);
            REQUIRE(add.value == (right > left ? right - left - 1u : UINT32_MAX - (left - right)));
            CoreResult div = core_div(left, right);
            if (right == 0) REQUIRE(div.outcome == CORE_DIV_ZERO);
            else {
                REQUIRE(div.outcome == CORE_VALUE);
                REQUIRE(div.value * right <= left && left - div.value * right < right);
            }
        }
        CoreResult read = core_read(&env, left);
        if (left >= CORE_CELL_COUNT) REQUIRE(read.outcome == CORE_BOUNDS);
        else REQUIRE(read.outcome == CORE_VALUE && read.value == env.cells[left]);
    }
    REQUIRE(core_read(&env, UINT32_MAX).outcome == CORE_BOUNDS);
    puts("PASS bounded arithmetic model: 65536 operand pairs each for wrap and division, 257 reads");
}

typedef enum Stage { READY, LOCKED, READ_VALUE, WROTE_VALUE, DONE } Stage;
typedef struct LockState {
    Stage stage[2];
    unsigned owner, value, read[2];
} LockState;

static size_t lock_key(LockState state) {
    return (((((size_t)state.stage[0] * 5 + state.stage[1]) * 3 + state.owner) * 3 + state.value)
            * 3 + state.read[0]) * 3 + state.read[1];
}

static bool schedule(LockState *state, unsigned thread) {
    const unsigned actor = thread + 1;
    switch (state->stage[thread]) {
        case READY:
            if (state->owner != 0) return false;
            state->owner = actor;
            break;
        case LOCKED:
            REQUIRE(state->owner == actor);
            state->read[thread] = state->value;
            break;
        case READ_VALUE:
            REQUIRE(state->owner == actor);
            state->value = state->read[thread] + 1;
            break;
        case WROTE_VALUE:
            REQUIRE(state->owner == actor);
            state->owner = 0;
            break;
        case DONE: return false;
    }
    ++state->stage[thread];
    return true;
}

static void check_lock_state(LockState state) {
    unsigned increments = 0;
    for (unsigned i = 0; i < 2; ++i) {
        Stage stage = state.stage[i];
        REQUIRE((state.owner == i + 1) == (stage >= LOCKED && stage <= WROTE_VALUE));
        increments += stage >= WROTE_VALUE;
        if (stage == READ_VALUE) REQUIRE(state.read[i] == state.value);
    }
    REQUIRE(state.value == increments);
}

static void explore_locks(void) {
    enum { LOCK_STATES = 5 * 5 * 3 * 3 * 3 * 3 };
    LockState queue[LOCK_STATES] = {};
    bool visited[LOCK_STATES] = { true };
    size_t count = 1, terminals = 0, blocked = 0;
    for (size_t i = 0; i < count; ++i) {
        LockState before = queue[i];
        check_lock_state(before);
        if (before.stage[0] == DONE && before.stage[1] == DONE) {
            REQUIRE(before.value == 2 && before.owner == 0);
            ++terminals;
        }
        for (unsigned t = 0; t < 2; ++t) {
            LockState after = before;
            const bool allowed = schedule(&after, t);
            check_lock_state(after);
            const size_t key = lock_key(after);
            REQUIRE(key < LOCK_STATES);
            if (!allowed) {
                REQUIRE(key == lock_key(before));
                if (before.stage[t] == READY && before.owner != 0) ++blocked;
            }
            if (!visited[key]) {
                REQUIRE(count < LOCK_STATES);
                visited[key] = true;
                queue[count++] = after;
            }
        }
    }
    REQUIRE(terminals == 2 && blocked != 0);
    printf("PASS sequentially consistent mutex model: %zu states, %zu scheduler attempts, "
           "%zu blocked acquires and %zu terminal states\n", count, count * 2, blocked, terminals);
}

int main(void) {
    check_words();
    explore();
    explore_locks();
}

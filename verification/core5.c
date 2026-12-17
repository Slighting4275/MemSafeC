#include "sync.h"
#include "test_process.h"

#include <errno.h>
#include <pthread.h>

enum { ACTORS = 2, ROUNDS = 2, CAPACITY = 1024, NO_OWNER = ACTORS };
typedef enum Type { WORD, CELL_WORD, MUTEX_CELL, THREAD_LOCAL_WORD, SHARED_CELL, SHARED_WORD, EXCLUSIVE_WORD } Type;
typedef enum Permission { SEND, SYNC } Permission;

static bool permit(Type type, Permission permission) {
    switch (type) {
        case WORD:
        case MUTEX_CELL:
        case SHARED_WORD:
            return true;
        case CELL_WORD:
        case EXCLUSIVE_WORD:
            return permission == SEND;
        case THREAD_LOCAL_WORD:
        case SHARED_CELL:
            return false;
    }
    return false;
}

typedef enum Phase { ACQUIRE, READ, WRITE, RELEASE, FINISHED } Phase;
typedef struct Actor {
    Phase phase;
    unsigned local_count;
    unsigned observed;
    unsigned seen_epoch;
} Actor;
typedef struct Machine {
    unsigned owner;
    unsigned visible;
    unsigned published_epoch;
    Actor actor[ACTORS];
} Machine;

static bool guarded(const Machine *m, unsigned actor) {
    return m->owner == actor;
}

static bool tls_access(unsigned thread, unsigned slot_owner) {
    return thread == slot_owner;
}

static bool step(Machine *m, unsigned actor) {
    Actor *a = &m->actor[actor];
    switch (a->phase) {
        case ACQUIRE:
            if (m->owner != NO_OWNER) return false;
            m->owner = actor;
            a->seen_epoch = m->published_epoch;
            a->phase = READ;
            return true;
        case READ:
            if (!guarded(m, actor)) return false;
            a->observed = m->visible;
            a->phase = WRITE;
            return true;
        case WRITE:
            if (!guarded(m, actor)) return false;
            ++a->observed; /* Buffered until release in this abstract model. */
            a->phase = RELEASE;
            return true;
        case RELEASE:
            if (!guarded(m, actor) || !tls_access(actor, actor)) return false;
            m->visible = a->observed;
            ++m->published_epoch;
            ++a->local_count;
            a->phase = a->local_count == ROUNDS ? FINISHED : ACQUIRE;
            m->owner = NO_OWNER;
            return true;
        case FINISHED: return false;
    }
    return false;
}

static bool same(Machine a, Machine b) {
    if (a.owner != b.owner || a.visible != b.visible || a.published_epoch != b.published_epoch)
        return false;
    for (unsigned t = 0; t < ACTORS; ++t) {
        Actor x = a.actor[t], y = b.actor[t];
        if (x.phase != y.phase || x.local_count != y.local_count || x.observed != y.observed ||
            x.seen_epoch != y.seen_epoch) return false;
    }
    return true;
}

static void invariant(const Machine *m) {
    REQUIRE(m->owner <= NO_OWNER);
    REQUIRE(m->visible == m->published_epoch);
    REQUIRE(m->visible == m->actor[0].local_count + m->actor[1].local_count);
    for (unsigned t = 0; t < ACTORS; ++t) {
        const Actor a = m->actor[t];
        REQUIRE(a.local_count <= ROUNDS && a.seen_epoch <= m->published_epoch);
        REQUIRE((a.local_count == ROUNDS) == (a.phase == FINISHED));
        REQUIRE(guarded(m, t) == (a.phase == READ || a.phase == WRITE || a.phase == RELEASE));
        REQUIRE(!tls_access(t, 1u - t));
        if (guarded(m, t)) REQUIRE(a.seen_epoch == m->published_epoch);
        if (a.phase == WRITE) REQUIRE(a.observed == m->visible);
        if (a.phase == RELEASE) REQUIRE(a.observed == m->visible + 1);
    }
}

static void explore(void) {
    static Machine queue[CAPACITY];
    queue[0] = (Machine){ .owner = NO_OWNER };
    size_t count = 1, blocked = 0, terminal = 0;
    for (size_t i = 0; i < count; ++i) {
        const Machine before = queue[i];
        invariant(&before);
        if (before.actor[0].phase == FINISHED && before.actor[1].phase == FINISHED) {
            REQUIRE(before.visible == ACTORS * ROUNDS && before.owner == NO_OWNER);
            ++terminal;
        }
        for (unsigned t = 0; t < ACTORS; ++t) {
            Machine after = before;
            if (!step(&after, t)) {
                REQUIRE(same(before, after));
                if (before.actor[t].phase == ACQUIRE) ++blocked;
                continue;
            }
            invariant(&after);
            if (before.actor[t].phase == RELEASE) {
                REQUIRE(after.published_epoch == before.published_epoch + 1);
            } else {
                REQUIRE(after.published_epoch == before.published_epoch && after.visible == before.visible);
            }
            size_t found = 0;
            while (found < count && !same(queue[found], after)) ++found;
            if (found == count) {
                REQUIRE(count < CAPACITY);
                queue[count++] = after;
            }
        }
    }
    REQUIRE(terminal != 0 && blocked != 0);
    printf("PASS Core 5 schedule: %zu states, %zu choices, %zu blocked acquires, %zu terminal states\n",
           count, count * ACTORS, blocked, terminal);
}

enum MessageEvent { INIT_PAYLOAD, WRITE_PAYLOAD, WRITE_FLAG, READ_FLAG, READ_PAYLOAD, EVENTS };
enum { MAX_EVENTS = 7 };

static void close_before(bool before[MAX_EVENTS][MAX_EVENTS], size_t count) {
    for (size_t intermediate = 0; intermediate < count; ++intermediate)
        for (size_t earlier = 0; earlier < count; ++earlier)
            for (size_t later = 0; later < count; ++later)
                before[earlier][later] |= before[earlier][intermediate] && before[intermediate][later];
}

static bool payload_read_allowed(bool release, bool acquire, enum MessageEvent reads_from) {
    bool before[MAX_EVENTS][MAX_EVENTS] = {};
    before[INIT_PAYLOAD][WRITE_PAYLOAD] = true;
    before[INIT_PAYLOAD][READ_PAYLOAD] = true;
    before[WRITE_PAYLOAD][WRITE_FLAG] = true;
    before[READ_FLAG][READ_PAYLOAD] = true;
    before[WRITE_FLAG][READ_FLAG] = release && acquire;
    close_before(before, EVENTS);
    /* With modification order init < write, write-read coherence forbids
     * an earlier source when write happens before read. */
    return reads_from == WRITE_PAYLOAD || !before[WRITE_PAYLOAD][READ_PAYLOAD];
}

static void check_relay(void) {
    enum { PAYLOAD, FIRST_RELEASE, FIRST_ACQUIRE, SECOND_RELEASE, SECOND_ACQUIRE, READ, CHAIN };
    unsigned accepted = 0;
    for (unsigned first = 0; first < 2; ++first) {
        for (unsigned second = 0; second < 2; ++second) {
            bool before[MAX_EVENTS][MAX_EVENTS] = {};
            before[PAYLOAD][FIRST_RELEASE] = true;
            before[FIRST_RELEASE][FIRST_ACQUIRE] = first != 0;
            before[FIRST_ACQUIRE][SECOND_RELEASE] = true;
            before[SECOND_RELEASE][SECOND_ACQUIRE] = second != 0;
            before[SECOND_ACQUIRE][READ] = true;
            close_before(before, CHAIN);
            const bool stale = !before[PAYLOAD][READ];
            REQUIRE(stale == !(first && second));
            accepted += 1 + stale;
        }
    }
    REQUIRE(accepted == 7);
    puts("PASS abstract three-actor relay: 7 of 8 outcomes, two synchronizes-with edges exclude stale payload");
}

static void check_message_passing(void) {
    unsigned accepted = 0;
    for (unsigned release = 0; release <= 1; ++release) {
        for (unsigned acquire = 0; acquire <= 1; ++acquire) {
            ++accepted; /* Reading the initial flag skips the payload read. */
            REQUIRE(payload_read_allowed(release, acquire, WRITE_PAYLOAD));
            ++accepted;
            const bool stale = payload_read_allowed(release, acquire, INIT_PAYLOAD);
            REQUIRE(stale == !(release && acquire));
            accepted += stale;
        }
    }
    REQUIRE(accepted == 11);
    puts("PASS abstract atomic message passing: 11 of 12 candidates, stale read rejected for release/acquire");
}

typedef struct Handoff { ScMutex mutex; int value; } Handoff;
static thread_local int thread_value;

static void *try_held(void *argument) {
    Handoff *state = argument;
    REQUIRE(pthread_mutex_trylock(&state->mutex.raw) == EBUSY);
    return nullptr;
}

static void *receive(void *argument) {
    Handoff *state = argument;
    REQUIRE(thread_value == 0);
    thread_value = 31;
    sc_mutex_lock(&state->mutex);
    REQUIRE(state->value == 19);
    state->value = 23;
    sc_mutex_unlock(&state->mutex);
    return nullptr;
}

static void check_posix(void) {
    Handoff state = { .mutex = SC_MUTEX_INIT };
    pthread_t thread;
    sc_mutex_lock(&state.mutex);
    REQUIRE(pthread_create(&thread, nullptr, try_held, &state) == 0);
    REQUIRE(pthread_join(thread, nullptr) == 0);
    REQUIRE(pthread_create(&thread, nullptr, receive, &state) == 0);
    state.value = 19;
    sc_mutex_unlock(&state.mutex);
    REQUIRE(pthread_join(thread, nullptr) == 0);
    sc_mutex_lock(&state.mutex);
    REQUIRE(state.value == 23);
    REQUIRE(thread_value == 7);
    sc_mutex_unlock(&state.mutex);
    REQUIRE(pthread_mutex_destroy(&state.mutex.raw) == 0);
    puts("PASS Fil-C POSIX mutex shim: competing trylock, synchronized payload handoff and TLS isolation");
}

int main(void) {
    REQUIRE(permit(CELL_WORD, SEND) && !permit(CELL_WORD, SYNC));
    REQUIRE(permit(MUTEX_CELL, SYNC) && permit(SHARED_WORD, SEND));
    REQUIRE(!permit(SHARED_CELL, SEND) && !permit(THREAD_LOCAL_WORD, SEND));
    REQUIRE(permit(EXCLUSIVE_WORD, SEND) && !permit(EXCLUSIVE_WORD, SYNC));
    thread_value = 7;
    explore();
    check_message_passing();
    check_relay();
    check_posix();
}

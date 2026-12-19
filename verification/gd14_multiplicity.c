#include <stdio.h>

/* One static bucket, one distinguished allocation generation. Concrete
 * occurrences partition into survivors and removals. Incoming occurrences
 * may include returns, captures, or children of existing loans. Compute
 * old = survivors + removed and new = survivors + incoming, low bit first.
 * A closed state summarizes all finite columns, including leading zeroes. */
enum {
    OLD_CARRY = 1, NEW_CARRY = 2, OLD = 4, NEW = 8, REMOVED = 16,
    INCOMING = 32, SURVIVING = 64, STATES = 128
};

static unsigned column(unsigned state, unsigned bits) {
    unsigned surviving = bits & 1;
    unsigned removed = (bits >> 1) & 1;
    unsigned incoming = bits >> 2;
    unsigned old = surviving + removed + !!(state & OLD_CARRY);
    unsigned next = surviving + incoming + !!(state & NEW_CARRY);
    unsigned result = state & ~(OLD_CARRY | NEW_CARRY);
    if (old >= 2) result |= OLD_CARRY;
    if (next >= 2) result |= NEW_CARRY;
    if (old & 1) result |= OLD;
    if (next & 1) result |= NEW;
    if (removed) result |= REMOVED;
    if (incoming) result |= INCOMING;
    if (surviving) result |= SURVIVING;
    return result;
}

enum Fault { SOUND, KILL_ON_FIRST_EXIT, IGNORE_RETURN, RESTORE_ON_FIRST_EXIT };

/* One old bucket, its independent incoming support and one target.
 * Back-propagate an observation of any subset of survivors and arrivals,
 * plus cleanup reads of removed occurrences. The reverse IH is that every
 * observed output occurrence demands this target. */
static bool transpose(unsigned state,bool represented,bool generated,bool kill,bool after){
    bool survivors=state&SURVIVING,incoming=state&INCOMING,removed=state&REMOVED;
    for(unsigned m=0;m<32;m++){
        bool keep_use=m&1,new_use=m&2,drop_use=m&4,future=m&8,capture=m&16;
        if((keep_use&&!survivors)||(new_use&&!incoming)||(drop_use&&!removed))continue;
        if(((keep_use||new_use)&&!future)||(drop_use&&!capture))continue;
        bool before=capture||(future&&!kill);
        bool conflict=(represented&&before)||(generated&&future);
        if(conflict!=((after&&future)||(represented&&capture)))return false;
        if((keep_use||drop_use)&&!(represented&&before))return false;
        if(new_use&&!(generated&&future))return false;
        if(!conflict&&(keep_use||drop_use||new_use))return false;
    }
    return true;
}

static bool step(unsigned state, enum Fault fault) {
    bool old = state & OLD, next = state & NEW;
    bool surviving = state & SURVIVING, removed = state & REMOVED;
    bool incoming = state & INCOMING;
    if (old != (surviving || removed) || next != (surviving || incoming)) return false;
    for (unsigned mask = 0; mask < 8; ++mask) {
        bool represented = mask & 1, generated = mask & 2, all_killed = mask & 4;
        if ((old && !represented) || (incoming && !generated)) continue;
        if (all_killed && surviving) continue;
        bool kill = all_killed || (fault == KILL_ON_FIRST_EXIT && removed);
        bool after = (represented && !kill) || (generated && fault != IGNORE_RETURN);
        if (next && !after) return false;
        if(fault==SOUND&&!transpose(state,represented,generated,kill,after))return false;
        /* Instantiate the same bucket with descendants of one parent.
         * Restoring authority requires an empty post-state. */
        bool restore = !after || (fault == RESTORE_ON_FIRST_EXIT && removed);
        if (restore && next) return false;
    }
    return true;
}

static bool closure(enum Fault fault) {
    bool reachable[STATES] = {true};
    bool changed;
    do {
        changed = false;
        for (unsigned state = 0; state < STATES; ++state) {
            if (!reachable[state]) continue;
            if (!(state & (OLD_CARRY | NEW_CARRY)) && !step(state, fault)) return false;
            for (unsigned bits = 0; bits < 8; ++bits) {
                unsigned next = column(state, bits);
                if (!reachable[next]) {
                    reachable[next] = true;
                    changed = true;
                }
            }
        }
    } while (changed);
    return reachable[OLD | NEW | SURVIVING | REMOVED | INCOMING];
}

int main(void) {
    if (!closure(SOUND) || closure(KILL_ON_FIRST_EXIT) ||
        closure(IGNORE_RETURN) || closure(RESTORE_ON_FIRST_EXIT)) return 1;
    puts("GD14 arbitrary multiplicity and descendant support, three invalid rules rejected");
}

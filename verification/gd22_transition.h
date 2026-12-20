/* Traces are symbolic. Fixed counters below denote offsets relative to
 * the incoming count, never the absolute count of a production table. */
typedef struct {
    unsigned count, entries, buckets;
    unsigned bucket_epoch, entry_epoch;
    bool copy, has_entry, has_bucket;
} Progress22;

static bool active22(Progress22 t) {
    return t.has_entry && t.has_bucket && t.count == t.entries && t.count == t.buckets;
}

static bool base22(unsigned request, unsigned expected) {
    unsigned cap = request - 1;
    for (unsigned distance = 1; distance <= 16; distance *= 2) cap |= cap >> distance;
    ++cap;
    if (request <= 16 || cap != expected || cap > UINT32_MAX / 2 ||
        !allocation_fits(cap, sizeof(ScInternEntry), alignof(ScInternEntry)) ||
        !allocation_fits(2*cap, sizeof(ScSymId), alignof(ScSymId))) return false;
    /* Both calloc calls precede the disjunction. Zero bytes define the
       unsigned buckets, but no typed entry is read in this state. */
    for (unsigned outcome = 0; outcome < 4; ++outcome) {
        Progress22 t = {.has_entry = outcome & 1, .has_bucket = outcome & 2};
        bool aborts = !t.has_entry || !t.has_bucket;
        if (aborts == active22(t)) return false;
        if (aborts) continue;
        ScSymId arbitrary_bucket = 0;
        if (arbitrary_bucket != SC_SYM_NONE || t.entries || t.count || t.buckets) return false;
    }
    return true;
}

/* Historical GD22 projection before the GD23 size_t correction. Maintain
 * two order comparisons at every bit prefix. On success, n+1 fits and
 * the initialized range is [0,n] inclusive. Exact key-length equivalence
 * is a separate issue for n above UINT32_MAX. */
static bool string_prefix22(void) {
    if (sizeof(size_t) != 8 || sizeof(ScSymId) != 4) return false;
    unsigned reachable = 1; /* greater, less, high part nonzero */
    for (unsigned bit = 0; bit < 64; ++bit) {
        unsigned image = 0;
        for (unsigned state = 0; state < 8; ++state) {
            if (!(reachable & (1u << state))) continue;
            for (unsigned actual = 0; actual < 2; ++actual) {
                unsigned stored = bit < 32 ? actual : 0;
                unsigned order = stored == actual ? state & 3 : stored > actual ? 1 : 2;
                unsigned high = (state & 4) | (bit >= 32 && actual ? 4u : 0u);
                if (order == 1 || ((order == 0) != (high == 0))) return false;
                image |= 1u << (order | high);
            }
        }
        reachable = image;
    }
    if (reachable != (1u | (1u << 6))) return false;
    /* Free byte j and length n. n-1-j >= 0 implies (n+1)-1-j >= 0.
       Empty prefix requires only the terminator. */
    return consequence(ROW22(0,1,-1), (Form[]){ROW22(-1,1,-1),ROW22(1)},
                       (unsigned[]){1,1}, 2);
}

/* Rehash has two disjoint physical tables: the old map stays intact
 * until the new prefix contains C IDs. The proof applies inverse_step
 * to an arbitrary m<C and discharges both the read and descent bounds.
 * Variables: 1,m,C,E,Bnew. */
static bool migration22(const Byte22 *map, const Byte22 *cursor) {
    Form more = ROW22(-1,-1,1);
    Form entry_space = ROW22(-1,0,-1,1);
    Form bucket_space = ROW22(-1,0,-1,0,1);
    if (!inverse_step(map) || !permutation(cursor,1)) return false;
    if (!consequence(ROW22(-2,-1,0,1), (Form[]){more,entry_space},
                     (unsigned[]){1,1},2) ||
        !consequence(ROW22(-2,-1,0,0,1), (Form[]){more,bucket_space},
                     (unsigned[]){1,1},2)) return false;
    /* The variant C-m is positive on entry. Advancing the represented
       image and the loop cursor by one drops it by exactly one. */
    return consequence(ROW22(0,-1,1), (Form[]){more,ROW22(1)}, (unsigned[]){1,1},2);
}

static bool phase22(const Byte22 *w, Progress22 t, unsigned cut) {
    if (t.buckets > t.entries || t.entries > t.count || t.count > t.buckets + 1)
        return false;
    if (t.entries && !t.copy) return false;
    return w[cut] == t.count + 2*t.entries + 4*t.buckets;
}

static bool transitions22(const Byte22 *phases, const Byte22 *epochs, Transfer op) {
    /* Initialization succeeds before the induction. At an arbitrary
       subsequent call, zero denotes the incoming generation and prefix. */
    if (!base22(64,64) || !base22(256,256) || !string_prefix22()) return false;
    if (op.stride != 1 || op.entry_factor != 2 || op.bucket_factor != 2) return false;
    for (unsigned path = 0; path < 8; ++path) {
        bool rehash = path & 1, miss = path & 2, replace = miss && (path & 4);
        Progress22 t = {.has_bucket = true, .has_entry = true};
        if (!active22(t) || !phase22(phases,t,0)) return false;
        if (rehash) {
            /* Failure in calloc terminates before free. On success the
               completed map replaces the retired generation even on a hit. */
            t.has_bucket = false;
            if (active22(t)) return false;
            ++t.bucket_epoch;
            t.has_bucket = true;
        }
        if (!active22(t)) return false;
        if (miss) {
            if (replace) {
                /* Lookup-local e has gone out of scope. Successful realloc
                   carries the entry values, never that former pointer. */
                t.has_entry = false;
                if (active22(t)) return false;
                ++t.entry_epoch;
                t.has_entry = true;
            }
            ++t.count;
            if (active22(t) || !phase22(phases,t,1)) return false;
            /* A terminal strndup does not execute either of the stores. */
            if (t.entries || t.buckets) return false;
            t.copy = true;
            if (!phase22(phases,t,2)) return false;
            ++t.entries;
            if (active22(t) || !phase22(phases,t,3)) return false;
            ++t.buckets;
            if (!phase22(phases,t,4)) return false;
        }
        if (!active22(t) || epochs[path] != t.bucket_epoch + 2*t.entry_epoch + 4*t.count)
            return false;
        /* sc_intern_destroy invalidates both table capabilities. The
           independent string owner is destroyed later by the caller. */
        t.has_entry = false;
        t.has_bucket = false;
        t.count = t.entries = t.buckets = 0;
        if (active22(t)) return false;
    }
    return true;
}

/* Letter variables m,d,B. There can be at most m distinct occupied
 * visits: injective displacements into slots and the inverse ID map
 * give an injection into [1,m]. A miss at distance d witnesses d+1
 * such visits. Therefore the variant m-d decreases on every back edge. */
static bool progress22(void) {
    Form another = ROW22(-1,1,-1);
    Form room = ROW22(-1,-1,0,1);
    return consequence(ROW22(-2,0,-1,1), (Form[]){another,room},
                       (unsigned[]){1,1},2) &&
           consequence(ROW22(0,1,-1), (Form[]){another,ROW22(1)},
                       (unsigned[]){1,1},2);
}

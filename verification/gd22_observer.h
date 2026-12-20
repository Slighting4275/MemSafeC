/* Fix any positive ID k. Bits denote k within the counter, a complete
 * string reservation, a typed entry in the current array, an occupied
 * preimage, and coverage from the home slot to that preimage. Prefix
 * order and uniqueness are discharged by the separate indexed rules. */
enum Fact22 { Counted22=1, String22=2, Entry22=4, Image22=8, Path22=16 };
enum { Published22=31, Unissued22=0 };

static bool usable22(unsigned q) {
    return (q & (Counted22 | String22 | Entry22)) == (Counted22 | String22 | Entry22);
}

/* During a rebuild, k enters the replacement image at exactly the
 * iteration whose cursor equals k.  A later cursor cannot be the first
 * cursor to cross k without that iteration (unit-stride traversal).
 * Less/equal/greater are comparisons of k with the positive cursor. */
static bool rebuild22(const Byte22 *w, unsigned q, unsigned *out) {
    if (q != Unissued22 && q != Published22) return false;
    for (unsigned order = 0; order < 3; ++order) {
        if (q == Unissued22 && order != 2) continue;
        bool processed = order == 0;
        bool writes = order == 1;
        if (writes && !usable22(q)) return false;
        bool present = processed || writes;
        if (w[order] != present || (processed && writes)) return false;
        /* A previously occupied probe prefix remains occupied because
           the only modification is at a vacancy. The new prefix is the
           one traversed by this terminating probe. */
        if (present != (order != 2)) return false;
    }
    /* At loop exit the processed prefix is the initialized prefix. */
    unsigned rebuilt = q & ~(Image22|Path22);
    if (q & Counted22) rebuilt |= Image22|Path22;
    *out = rebuilt;
    return true;
}

/* Lookups of existing keys and rehash use the same starting slot for
 * equal full hashes. There is no vacancy preceding a stored association.
 * At a mismatching slot the probe advances by exactly one. This checks
 * the branch partition without assuming collision freedom. */
static bool compare22(const Byte22 *table) {
    for (unsigned combination = 0; combination < 16; ++combination) {
        bool hash_equal = combination & 1, length_equal = combination & 2;
        bool empty = combination & 4, equal_bytes = combination & 8;
        unsigned observed = 0;
        if (hash_equal && length_equal) {
            if (!empty) observed |= 1; /* reads the checked prefix */
            if (empty || equal_bytes) observed |= 2; /* existing ID */
        }
        if (table[combination] != observed) return false;
        if ((observed & 1) && (!length_equal || empty)) return false;
        if ((observed & 2) && (!hash_equal || !length_equal || (!empty && !equal_bytes)))
            return false;
    }
    return true;
}

/* Least fixed point of the arbitrary-ID observation at public boundaries.
 * A growing miss can choose k exactly when it is the next positive ID.
 * The complementary case covers every larger k, including reserved but
 * currently unused capacity. On every terminal failure the operation
 * stops before any subsequent use of the partially constructed state. */
static bool observe22(const Byte22 *w, const Byte22 *selection, const Byte22 *epoch) {
    if (!compare22(w+3)) return false;
    uint32_t reached = 1u << Unissued22;
    uint32_t before;
    do {
        before = reached;
        for (unsigned q = 0; q <= Published22; ++q) {
            if (!(before & (1u << q))) continue;
            if (w[19+q] != 1 || ((q & Image22) && !usable22(q))) return false;
            for (unsigned path = 0; path < 8; ++path) {
                unsigned current = q;
                if (path & 1) {
                    if (!rebuild22(w,q,&current)) return false;
                }
                if (current != q) return false;
                if ((current & Image22) && (!usable22(current) || !(current & Path22))) return false;
                if (!(path & 2)) {
                    reached |= 1u << current;
                    continue;
                }
                bool replace = path & 4;
                if (replace) {
                    unsigned source = selection[(q & Entry22) ? 1 : 0];
                    if (!(epoch[path] & 2) || (source == 1) != !!(q & Entry22))
                        return false;
                    current &= ~Entry22;
                    if (source == 1) current |= Entry22;
                }
                for (unsigned next = 0; next <= 1; ++next) {
                    if ((q & Counted22) && next) continue;
                    unsigned result = current;
                    if (next) {
                        result |= Counted22;
                        if (result & Image22) return false;
                        result |= String22;
                        if (selection[6] != 2) return false;
                        result |= Entry22;
                        if (!usable22(result) || (result & Image22)) return false;
                        result |= Image22 | Path22;
                    } else if ((q & Entry22) && selection[5] != 1) return false;
                    if (!next && result != q) return false;
                    reached |= 1u << result;
                }
            }
        }
    } while (reached != before);
    for (unsigned q = 0; q <= Published22; ++q)
        if (w[19+q] != ((reached >> q) & 1)) return false;
    return reached == (1u | (1u << Published22));
}

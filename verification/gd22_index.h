/* Natural counts and ranks in the proof use uint64_t. The largest
 * product is bounded by the width of a production table times 2^32. */
typedef unsigned char Byte22;

static uint32_t unsigned_word(const Byte22 *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool allocation_fits(uint64_t count, size_t stride, size_t alignment) {
    return count && count <= UINT32_MAX && count <= SIZE_MAX / stride &&
        stride % alignment == 0 && alignof(max_align_t) % alignment == 0;
}

/* Partition [0,min(E-1,limit)] at count+1 == E and count == limit.
 * Each branch has constant output capacities. The safety inequalities
 * are monotone in count and are checked at the greatest element. */
static bool capacities(const Byte22 *limits, Transfer op) {
    if (op.numerator <= 0 || op.denominator <= op.numerator ||
        op.entry_factor != 2 || op.bucket_factor != 2) return false;
    for (unsigned b = 7; b <= 31; ++b) {
        uint64_t buckets = UINT64_C(1) << b;
        uint64_t limit = unsigned_word(limits + 4 * (b - 7));
        uint64_t threshold = buckets * op.numerator;
        if (limit * op.denominator >= threshold ||
            (limit + 1) * op.denominator < threshold || limit >= buckets) return false;
        for (unsigned e = 6; e <= 31; ++e) {
            uint64_t entries = UINT64_C(1) << e;
            uint64_t greatest = limit < entries ? limit : entries - 1;
            if (greatest + 1 > UINT32_MAX) return false;
            for (unsigned grow = 0; grow < 2; ++grow) {
                uint64_t low = grow ? limit : 0;
                uint64_t high = grow || greatest < limit ? greatest : limit - 1;
                if (low > high) continue;
                if (grow && buckets > UINT32_MAX / 2) continue; /* terminal guard */
                uint64_t next_b = grow ? buckets * op.bucket_factor : buckets;
                if (!allocation_fits(next_b, sizeof(ScSymId), alignof(ScSymId)) ||
                    high + 1 >= next_b ||
                    (high + 1) * op.denominator >= next_b * op.numerator) return false;
                for (unsigned replace = 0; replace < 2; ++replace) {
                    uint64_t first = replace ? entries - 1 : low;
                    uint64_t last = high;
                    if (!replace && last >= entries - 1) last = entries - 2;
                    if (first > last || first < low) continue;
                    uint64_t next_e = replace ? entries * op.entry_factor : entries;
                    if (last + 1 >= next_e || next_e < entries ||
                        !allocation_fits(next_e, sizeof(ScInternEntry), alignof(ScInternEntry)))
                        return false;
                }
            }
        }
    }
    return true;
}

/* Check a finite-state transducer over symbolic bit streams.  Each low
 * prefix stands for ALL assignments to the processed bits, independently
 * of the unprocessed high bits.  Two displacements from one start have
 * equal output prefixes iff their displacement prefixes agree. */
static bool permutation(const Byte22 *add, unsigned stride) {
    if (stride != 1) return false;
    for (unsigned code = 0; code < 8; ++code) {
        unsigned x = code & 1, y = (code >> 1) & 1, carry = code >> 2;
        unsigned sum = x ^ y ^ carry;
        unsigned out = (x & y) | (carry & (x ^ y));
        if (add[code] != sum + 2 * out) return false;
    }
    unsigned pairs = 1; /* carry A, carry B, different inputs, different outputs */
    unsigned steps = 1u << 6; /* s+d carry, cursor increment, d increment, s+(d+1) carry */
    for (unsigned width = 1; width <= 31; ++width) {
        unsigned next_pairs = 0, next_steps = 0;
        for (unsigned state = 0; state < 16; ++state) {
            for (unsigned start = 0; start <= 1; ++start) {
                for (unsigned d = 0; d <= 1; ++d) {
                    unsigned a = add[start + 2*d + 4*(state & 1)];
                    if (steps & (1u << state)) {
                        unsigned next = add[(a & 1) + 4*((state >> 1) & 1)];
                        unsigned displacement = add[d + 4*((state >> 2) & 1)];
                        unsigned other = add[start + 2*(displacement & 1) + 4*(state >> 3)];
                        if ((next & 1) != (other & 1)) return false;
                        unsigned out = (a >> 1) | (next & 2) | ((displacement & 2) << 1) |
                                       ((other & 2) << 2);
                        next_steps |= 1u << out;
                    }
                    if (!(pairs & (1u << state))) continue;
                    for (unsigned f = 0; f <= 1; ++f) {
                        unsigned b = add[start + 2*f + 4*((state >> 1) & 1)];
                        bool distinct = (state & 4) || d != f;
                        bool different_slot = (state & 8) || ((a ^ b) & 1);
                        if (distinct != different_slot) return false;
                        unsigned out = (a >> 1) + (b & 2) + 4*distinct + 8*different_slot;
                        next_pairs |= 1u << out;
                    }
                }
            }
        }
        if (!next_pairs || !next_steps) return false;
        pairs = next_pairs;
        steps = next_steps;
    }
    return true;
}

/* Prefix image of the inverse P: [1,m] -> [0,B).  For free j and k,
 * B'[j]==k iff P'[k]==j.  The old query is false both at the chosen
 * vacancy and for a fresh ID.  The old relation at j!=slot is retained.
 * Domain/range witnesses for the old prefix survive; the new ID's
 * preimage is the chosen slot.  The occupied set increases by exactly
 * that slot, so all previously occupied probe prefixes remain occupied. */
static bool inverse_step(const Byte22 *image) {
    for (unsigned row = 0; row < 8; ++row) {
        bool at_slot = row & 1, at_id = row & 2, old = row & 4;
        unsigned pair = image[row];
        if (pair > 3 || (pair & 1) != (at_slot ? at_id : old) ||
            (pair >> 1) != (at_id ? at_slot : old)) return false;
        if (old && (at_slot || at_id)) continue; /* incompatible prestate */
        bool associated = pair & 1;
        if (associated != (pair >> 1) || associated != (old || (at_slot && at_id)))
            return false;
        for (unsigned occupied = 0; occupied <= 1; ++occupied) {
            if ((occupied && at_slot) || (old && !occupied)) continue;
            bool now = at_slot || occupied;
            if (associated && !now) return false;
            if ((int)now - (int)occupied != (int)at_slot) return false;
            if (at_id && at_slot && !associated) return false;
        }
    }
    return true;
}

/* Arbitrary positive slot in the survivor prefix, reserved zero, next
 * slot and uninitialized suffix. Realloc preserves old member values,
 * including the separate arena pointer, but retires the table generation. */
static bool prefix_step(const Byte22 *select) {
    for (unsigned append = 0; append <= 1; ++append) {
        for (unsigned region = 0; region < 4; ++region) {
            unsigned src = select[4*append + region];
            bool copied = region == 1;
            bool writes = append && region == 2;
            if (src > 2 || (src == 1) != copied || (src == 2) != writes ||
                (src != 0) != (copied || writes)) return false;
            for (unsigned field = 0; field < 3; ++field) {
                /* A free bit of str's provenance, recorded len, or hash. */
                for (unsigned bits = 0; bits < 4; ++bits) {
                    unsigned values[] = {2, bits & 1, bits >> 1};
                    if (copied && values[src] != (bits & 1)) return false;
                    if (writes && values[src] != (bits >> 1)) return false;
                }
            }
        }
    }
    return true;
}

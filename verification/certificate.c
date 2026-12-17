#include "certificate.h"
#include "core.h"

static const Interval WORD_RANGE = { 0, UINT32_MAX };

static bool valid(Interval interval) {
    return interval.low <= interval.high;
}

static Interval sum_range(Interval left, Interval right) {
    const uint64_t low = (uint64_t)left.low + right.low;
    const uint64_t high = (uint64_t)left.high + right.high;
    if (low <= UINT32_MAX && high > UINT32_MAX) return WORD_RANGE;
    return (Interval){ (uint32_t)low, (uint32_t)high };
}

static Interval union_range(Interval left, Interval right) {
    return (Interval){
        left.low < right.low ? left.low : right.low,
        left.high > right.high ? left.high : right.high,
    };
}

/* The premises are earlier entries, already checked against the same program
 * and input domain. Every rule computes a sound, possibly widened interval. */
bool check_certificate(const Symbol *symbols, const ProofStep *proof, size_t count, Interval input) {
    if (!valid(input) || count == 0) return false;
    for (size_t i = 0; i < count; ++i) {
        const Symbol node = symbols[i];
        const Interval claim = proof[i].claim;
        if (node.op != proof[i].op || !valid(claim)) return false;

        Interval range;
        switch (node.op) {
            case LITERAL:
                range = (Interval){ node.literal, node.literal };
                break;
            case INPUT:
                range = input;
                break;
            case ADD:
                if (node.first >= i || node.second >= i) return false;
                range = sum_range(proof[node.first].claim, proof[node.second].claim);
                break;
            case DIVIDE: {
                if (node.first >= i || node.second >= i) return false;
                const Interval left = proof[node.first].claim;
                const Interval right = proof[node.second].claim;
                if (right.low == 0) return false;
                range = (Interval){ left.low / right.high, left.high / right.low };
                break;
            }
            case READ:
                if (node.first >= i || proof[node.first].claim.high >= CORE_CELL_COUNT) return false;
                range = WORD_RANGE;
                break;
            case IF_ZERO:
                if (node.first >= i || node.second >= i || node.third >= i) return false;
                range = union_range(proof[node.second].claim, proof[node.third].claim);
                break;
            default:
                return false;
        }
        if (claim.low > range.low || claim.high < range.high) return false;
    }
    return true;
}

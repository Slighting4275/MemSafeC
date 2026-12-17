#ifndef MSC_VERIFICATION_ALIGNMENT_RULES_H
#define MSC_VERIFICATION_ALIGNMENT_RULES_H

#include <stdbool.h>

/* Induction over the low bits. Initially negation (~r + 1) carries one
 * and addition (r + negation) carries zero. Each bit preserves the
 * complementary carries and emits a zero sum bit. */
static inline bool check_padding_induction(void) {
    for (unsigned negate_carry = 0; negate_carry <= 1; ++negate_carry) {
        unsigned sum_carry = 1 - negate_carry;
        for (unsigned bit = 0; bit <= 1; ++bit) {
            unsigned negate = (1 - bit) + negate_carry;
            unsigned sum = bit + (negate & 1u) + sum_carry;
            if ((sum & 1u) != 0 || (negate >> 1) + (sum >> 1) != 1) return false;
        }
    }
    return true;
}

#endif

#ifndef MSC_VERIFICATION_ARENA_ARITHMETIC_RULES_H
#define MSC_VERIFICATION_ARENA_ARITHMETIC_RULES_H

#include "affine_consequence.h"
#include "alignment_rules.h"
#include "arena_chain_rules.h"

static bool verify_arena_invariants(void) {
    /* constant, old cursor, padding, request, capacity, old object end */
    const Form premise[] = {
        {{ 0, 1, 0, 0, 0,-1 }}, /* every old object ends at or before the cursor */
        {{ 0, 0, 1, 0, 0, 0 }}, /* padding >= 0 */
        {{-1, 0, 0, 1, 0, 0 }}, /* request >= 1 */
        {{ 0,-1,-1,-1, 1, 0 }}, /* successful fit, including padding */
        {{ 0, 1, 0, 0, 0, 0 }}, /* cursor >= 0 */
    };
    const bool arithmetic = consequence((Form){{ 0, 1, 1, 0, 0,-1 }}, premise, (unsigned[]){1,1,0,0,0}, 5) &&
           consequence((Form){{-1, 0, 1, 1, 0, 0 }}, premise, (unsigned[]){0,1,1,0,0}, 5) &&
           consequence((Form){{-1, 0, 0, 0, 1,-1 }}, premise, (unsigned[]){1,1,1,1,0}, 5) &&
           consequence((Form){{ 0, 0, 0,-1, 1, 0 }}, premise, (unsigned[]){0,1,0,1,1}, 5) &&
           check_padding_induction();
    return arithmetic && arena_chain_theorem(arithmetic);
}

/* Linux maps encode -errno as 2^64-e, for 1 <= e <= 4095.
 * The guard's fit predicate implies e >= length+1 on that domain.
 * These three integer inequalities derive the contradiction -61442 >= 0. */
static bool verify_linux_mapping_guard(void) {
    const Form premises[] = {
        {{-65536,1,0,0,0,0}},     /* length >= 65536 */
        {{4095,0,-1,0,0,0}},      /* e <= 4095 */
        {{-1,-1,1,0,0,0}}       /* hypothetical accepted end */
    };
    return consequence((Form){{-61442,0,0,0,0,0}}, premises, (unsigned[]){1,1,1}, 3);
}

static bool verify_native_address_extent(void) {
    /* Coordinates: constant, maximum address, base, map length, cursor,
     * padded allocation size. Combine the mapping guard and successful fit
     * to bound the actual end address, without evaluating a wrapping sum. */
    const Form premises[] = {
        {{0,1,-1,-1,0,0}},
        {{0,0,0,1,-1,-1}}
    };
    return consequence((Form){{0,1,-1,0,-1,-1}}, premises, (unsigned[]){1,1}, 2);
}

#endif

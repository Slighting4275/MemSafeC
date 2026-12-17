#include "certificate.h"
#include "core.h"
#include "test_process.h"

#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

int main(void) {
    /* Read cells[input + 1], then divide by 1 or 2. */
    Symbol expression[] = {
        { .op = INPUT },
        { .op = LITERAL, .literal = 1 },
        { .op = ADD, .first = 0, .second = 1 },
        { .op = READ, .first = 2 },
        { .op = LITERAL, .literal = 2 },
        { .op = IF_ZERO, .first = 0, .second = 1, .third = 4 },
        { .op = DIVIDE, .first = 3, .second = 5 },
    };
    const ProofStep correct[] = {
        { INPUT, { 0, 1 } },
        { LITERAL, { 1, 1 } },
        { ADD, { 1, 2 } },
        { READ, { 0, UINT32_MAX } },
        { LITERAL, { 2, 2 } },
        { IF_ZERO, { 1, 2 } },
        { DIVIDE, { 0, UINT32_MAX } },
    };
    _Static_assert(COUNT(expression) == COUNT(correct));
    REQUIRE(check_certificate(expression, correct, COUNT(correct), (Interval){ 0, 1 }));
    REQUIRE(!check_certificate(expression, correct, COUNT(correct), (Interval){ 0, 2 }));
    REQUIRE(!check_certificate(expression, correct, COUNT(correct), (Interval){ 1, 0 }));
    REQUIRE(!check_certificate(expression, correct, 0, (Interval){ 0, 1 }));

    ProofStep changed[COUNT(correct)];
    memcpy(changed, correct, sizeof changed);
    changed[2].claim.high = 1;
    REQUIRE(!check_certificate(expression, changed, COUNT(changed), (Interval){ 0, 1 }));
    memcpy(changed, correct, sizeof changed);
    changed[5].claim.low = 0;
    REQUIRE(!check_certificate(expression, changed, COUNT(changed), (Interval){ 0, 1 }));
    memcpy(changed, correct, sizeof changed);
    changed[4].op = READ;
    REQUIRE(!check_certificate(expression, changed, COUNT(changed), (Interval){ 0, 1 }));
    expression[3].first = 3;
    REQUIRE(!check_certificate(expression, correct, COUNT(correct), (Interval){ 0, 1 }));

    const Symbol wrap[] = {
        { .op = INPUT },
        { .op = LITERAL, .literal = UINT32_MAX },
        { .op = ADD, .first = 0, .second = 1 },
    };
    const ProofStep crosses_wrap[] = {
        { INPUT, { 0, 1 } },
        { LITERAL, { UINT32_MAX, UINT32_MAX } },
        { ADD, { 0, UINT32_MAX } },
    };
    const ProofStep always_wraps[] = {
        { INPUT, { 1, 2 } },
        { LITERAL, { UINT32_MAX, UINT32_MAX } },
        { ADD, { 0, 1 } },
    };
    REQUIRE(check_certificate(wrap, crosses_wrap, COUNT(wrap), (Interval){ 0, 1 }));
    REQUIRE(check_certificate(wrap, always_wraps, COUNT(wrap), (Interval){ 1, 2 }));
    REQUIRE(!check_certificate(wrap, always_wraps, COUNT(wrap), (Interval){ 0, 2 }));
    puts("PASS proof certificates: 3 accepted examples, 8 rejected mutations or invalid inputs");
}

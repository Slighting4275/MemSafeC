/* Every ScLirOp must have a described row in lir_op.c. */
#include <stdio.h>
#include <string.h>

#include "backend/lir.h"

int main(void) {
    unsigned failures = 0;
    for (size_t op = 0; op < SC_LIR_OP_COUNT; ++op) {
        const char *name = sc_lir_op_name((ScLirOp)op);
        if (name == nullptr || name[0] == '\0') {
            fprintf(stderr, "FAIL op %zu has no row in src/backend/lir_op.c\n", op);
            ++failures;
            continue;
        }
        for (size_t other = 0; other < op; ++other) {
            const char *seen = sc_lir_op_name((ScLirOp)other);
            if (seen != nullptr && strcmp(seen, name) == 0) {
                fprintf(stderr, "FAIL ops %zu and %zu share the name %s\n", other, op, name);
                ++failures;
            }
        }
    }
    if (sc_lir_op_name((ScLirOp)SC_LIR_OP_COUNT) != nullptr) {
        fputs("FAIL an op past SC_LIR_OP_COUNT has a row\n", stderr);
        ++failures;
    }
    if (failures != 0) return 1;
    printf("PASS all %zu LIR ops are described in lir_op.c\n", SC_LIR_OP_COUNT);
    return 0;
}

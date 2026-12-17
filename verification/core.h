#ifndef MSC_VERIFICATION_CORE_H
#define MSC_VERIFICATION_CORE_H

#include <stdint.h>

enum { CORE_CELL_COUNT = 3 };

typedef enum CoreOutcome {
    CORE_VALUE,
    CORE_BOUNDS,
    CORE_DIV_ZERO,
} CoreOutcome;

typedef struct CoreResult {
    CoreOutcome outcome;
    uint32_t value;
} CoreResult;

typedef struct CoreEnv {
    uint32_t input;
    uint32_t cells[CORE_CELL_COUNT];
} CoreEnv;

static inline CoreResult core_value(uint32_t value) {
    return (CoreResult){ CORE_VALUE, value };
}

static inline CoreResult core_add(uint32_t left, uint32_t right) {
    return core_value((uint32_t)((uint64_t)left + right));
}

static inline CoreResult core_div(uint32_t left, uint32_t right) {
    if (right == 0) return (CoreResult){ CORE_DIV_ZERO, 0 };
    return core_value(left / right);
}

static inline CoreResult core_read(const CoreEnv *env, uint32_t index) {
    if (index >= CORE_CELL_COUNT) return (CoreResult){ CORE_BOUNDS, 0 };
    return core_value(env->cells[index]);
}

#endif

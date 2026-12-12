#include <stdint.h>

extern uint64_t external_dependency(uint64_t value);

uint64_t unresolved_caller(uint64_t value) {
    return external_dependency(value);
}

uint64_t unresolved_wrapper(uint64_t value) { return unresolved_caller(value); }

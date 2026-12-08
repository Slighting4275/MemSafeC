#include <stdint.h>

__unsafe uint64_t external_dependency(uint64_t value);

uint64_t unresolved_caller(uint64_t value) {
    __unsafe { return external_dependency(value); }
}

uint64_t unresolved_wrapper(uint64_t value) { return unresolved_caller(value); }

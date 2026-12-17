#ifndef SC_BACKEND_NATIVE_STORAGE_H
#define SC_BACKEND_NATIVE_STORAGE_H

#include <stdbool.h>
#include <stdint.h>

/* Return the smallest aligned end at or above used + bytes, within limit. */
static inline bool sc_native_aligned_extent(uint64_t used, uint64_t bytes, uint64_t align,
                                            uint64_t limit, uint64_t *end) {
    if (align == 0 || (align & (align - 1)) != 0 || used > limit || bytes > limit - used) {
        return false;
    }
    uint64_t extent = used + bytes;
    uint64_t padding = (0 - extent) & (align - 1);
    if (padding > limit - extent) return false;
    *end = extent + padding;
    return true;
}

#endif

#include "backend/native_storage.h"

bool sc_native_aligned_extent(uint64_t used, uint64_t bytes, uint64_t align,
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

bool sc_native_plan_arena(uint64_t bytes, uint64_t align, uint64_t page, ScNativeArenaPlan *plan) {
    if (align == 0 || align > 8 || (align & (align - 1)) != 0 ||
        page < 8 || page > SC_NATIVE_ARENA_MIN || (page & (page - 1)) != 0) return false;
    const uint64_t limit = UINT64_MAX / 2; /* Largest signed LIR immediate. */
    uint64_t padded, mapped;
    if (!sc_native_aligned_extent(0, bytes == 0 ? 8 : bytes, 8, limit, &padded) ||
        !sc_native_aligned_extent(SC_NATIVE_ARENA_HEADER, padded, page, limit, &mapped)) return false;
    *plan = (ScNativeArenaPlan){ .object_bytes = padded,
                                 .mapping_bytes = mapped < SC_NATIVE_ARENA_MIN ? SC_NATIVE_ARENA_MIN : mapped };
    return true;
}

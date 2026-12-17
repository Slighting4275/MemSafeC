#ifndef SC_BACKEND_NATIVE_STORAGE_H
#define SC_BACKEND_NATIVE_STORAGE_H

#include <stdbool.h>
#include <stdint.h>

enum ScNativeStorage { SC_NATIVE_ARENA_HEADER = 16, SC_NATIVE_ARENA_MIN = 65536 };

typedef struct ScNativeArenaPlan {
    uint64_t object_bytes;
    uint64_t mapping_bytes;
} ScNativeArenaPlan;

/* Return the smallest aligned end at or above used + bytes, within limit.
 * Both planners leave the result object unchanged on failure. */
[[nodiscard]] bool sc_native_aligned_extent(uint64_t used, uint64_t bytes, uint64_t align,
                                            uint64_t limit, uint64_t *end);
[[nodiscard]] bool sc_native_plan_arena(uint64_t bytes, uint64_t align, uint64_t page,
                                        ScNativeArenaPlan *plan);

#endif

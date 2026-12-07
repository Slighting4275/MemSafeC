#include <stddef.h>
#include <stdint.h>

/* A test-only platform bridge for the freestanding allocator object.
 * Linux syscalls return -4095 through -1 on error. Win64 returns null. */
__unsafe uint8_t *_Nullable m6c_map_pages(size_t bytes) {
    uint8_t *p = sc_alloc_pages(bytes);
    if ((uint64_t)p >= 0xfffffffffffff001ULL) return nullptr;
    return p;
}

__unsafe void m6c_unmap_pages(uint8_t *p, size_t bytes) {
    (void)sc_free_pages(p, bytes);
}

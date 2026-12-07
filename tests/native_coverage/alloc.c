#include <stddef.h>

unsigned char *m6c_map_pages(size_t bytes);
void m6c_unmap_pages(unsigned char *p, size_t bytes);

/* Page allocations already have the alignment needed by malloc. Reserve a
 * suitably aligned header for the allocation length so free can release it. */
enum { HEADER_BYTES = alignof(max_align_t) > sizeof(size_t) ?
                      alignof(max_align_t) : sizeof(size_t) };

void *malloc(size_t bytes) {
    if (bytes > (size_t)-1 - HEADER_BYTES) return nullptr;
    size_t total = bytes + HEADER_BYTES;
    unsigned char *base = m6c_map_pages(total);
    if (base == nullptr) return nullptr;
    *(size_t *)base = total;
    return base + HEADER_BYTES;
}

void free(void *ptr) {
    if (ptr == nullptr) return;
    unsigned char *base = (unsigned char *)ptr - HEADER_BYTES;
    m6c_unmap_pages(base, *(size_t *)base);
}

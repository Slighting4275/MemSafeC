#include "storage_api.h"

/* The host supplies alignof(max_align_t) for zero alignment. Round offsets
 * even for non-power-of-two alignments. Only rounding overflow is fatal:
 * a nonrepresentable end still fits at offset zero in a new slab. */
struct StoragePlan storage_plan(size_t used, size_t capacity, size_t standard,
                                size_t count, size_t width, size_t alignment, bool terminate) {
    struct StoragePlan p = { .status = ST_INVALID };
    if (count != 0 && width > SIZE_MAX / count) return p;
    size_t size = count * width;
    if (terminate) {
        if (size == SIZE_MAX) return p;
        ++size;
    }
    if (size == 0) size = 1;
    size_t rem = alignment > 1 ? used % alignment : 0;
    size_t pad = rem == 0 ? 0 : alignment - rem;
    if (pad > SIZE_MAX - used) return p;
    size_t start = used + pad;
    p.size = size;
    if (start <= capacity && size <= capacity - start) {
        p.status = ST_OK;
        p.offset = start;
        p.end = start + size;
        p.capacity = capacity;
    } else {
        p.status = ST_SLAB;
        p.end = size;
        p.capacity = standard < size ? size : standard;
    }
    return p;
}

void storage_copy(uint8_t[_Slice] dst, const uint8_t[_Slice] text) {
    for (size_t i = 0; i < text.len; ++i) dst[i] = text[i];
    dst[text.len] = 0;
}

/* No writes on a growth request. The interner can retry with fresh views. */
struct StoragePlan arena_append(uint8_t[_Slice] bytes, size_t used, size_t standard,
                                const uint8_t[_Slice] text) {
    struct StoragePlan p = storage_plan(used, bytes.len, standard, 1, text.len, 1, true);
    if (p.status == ST_OK) storage_copy(bytes[p.offset..p.end], text);
    return p;
}

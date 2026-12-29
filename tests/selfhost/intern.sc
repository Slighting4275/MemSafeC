#include "arena_api.h"

/* ends[id - 1] is the position just past the terminator. Validate the whole
 * prefix even on a hit, so an early duplicate cannot hide corrupt metadata. */
struct ArenaResult intern(uint8_t[_Slice] bytes, size_t *used, size_t[_Slice] ends, size_t *count,
                          const uint8_t[_Slice] text) {
    struct ArenaResult result = { .status = ARENA_INVALID, .used = *used };
    if (*used > bytes.len || *count > ends.len) return result;
    size_t start = 0;
    for (size_t i = 0; i < *count; ++i) {
        size_t end = ends[i];
        if (end <= start || end > *used || bytes[end - 1] != 0) return result;
        start = end;
    }
    if (start != *used) return result;

    start = 0;
    for (size_t i = 0; i < *count; ++i) {
        if (ends[i] - start - 1 == text.len) {
            size_t j = 0;
            while (j < text.len && bytes[start + j] == text[j]) ++j;
            if (j == text.len) {
                result.status = ARENA_OK;
                result.offset = start;
                result.id = i + 1;
                return result;
            }
        }
        start = ends[i];
    }
    if (*count == ends.len) {
        result.status = ARENA_FULL;
        return result;
    }
    result = arena_append(bytes, *used, text);
    if (result.status == ARENA_OK) {
        /* No fallible operation remains. Publish the count last. */
        ends[*count] = result.used;
        *used = result.used;
        result.id = *count + 1;
        *count = result.id;
    }
    return result;
}

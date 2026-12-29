#include "arena_api.h"

struct ArenaResult arena_append(uint8_t[_Slice] bytes, size_t used, const uint8_t[_Slice] text) {
    struct ArenaResult result = { .status = ARENA_INVALID, .used = used };
    if (used > bytes.len) return result;
    /* Leave one byte for the terminator before adding lengths. */
    if (text.len >= bytes.len - used) {
        result.status = ARENA_FULL;
        return result;
    }
    for (size_t i = 0; i < text.len; ++i) bytes[used + i] = text[i];
    bytes[used + text.len] = 0;
    result.status = ARENA_OK;
    result.offset = used;
    result.used = used + text.len + 1;
    return result;
}

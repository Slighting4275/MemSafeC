#ifndef SELFHOST_ARENA_API_H
#define SELFHOST_ARENA_API_H

#include <stddef.h>
#include <stdint.h>

enum ArenaStatus : uint8_t { ARENA_OK, ARENA_FULL, ARENA_INVALID };

struct ArenaResult {
    enum ArenaStatus status;
    size_t offset;
    size_t used;
    size_t id; /* Only a successful intern assigns a nonzero ID. */
};

struct ArenaResult arena_append(uint8_t[_Slice] bytes, size_t used, const uint8_t[_Slice] text);
/* The caller owns both slices and initializes both counters to zero.
 * Only a new spelling advances either counter. */
struct ArenaResult intern(uint8_t[_Slice] bytes, size_t *used, size_t[_Slice] ends, size_t *count,
                          const uint8_t[_Slice] text);

#endif

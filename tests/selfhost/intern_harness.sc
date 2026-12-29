#include "arena_api.h"

int main(void) {
    uint8_t bytes[9] = { 99, 99, 99, 99, 99, 99, 99, 99, 99 };
    size_t ends[4] = { 0, 0, 0, 0 };
    struct ArenaResult r = intern(bytes[..9], 0, ends[..4], 0, "");
    if (r.status != ARENA_OK || r.id != 1 || r.offset != 0 || r.used != 1 ||
        bytes[0] != 0 || ends[0] != 1) return 1;
    sc_print("empty\n");

    r = intern(bytes[..9], r.used, ends[..4], 1, "a");
    if (r.status != ARENA_OK || r.id != 2 || r.offset != 1 || r.used != 3 ||
        bytes[1] != 'a' || bytes[2] != 0 || ends[1] != 3) return 2;
    sc_print("ordinary\n");

    const uint8_t[_Slice] input = "a\0b!";
    r = intern(bytes[..9], r.used, ends[..4], 2, input[..3]);
    if (r.status != ARENA_OK || r.id != 3 || r.offset != 3 || r.used != 7 ||
        bytes[3] != 'a' || bytes[4] != 0 || bytes[5] != 'b' || bytes[6] != 0 || ends[2] != 7) return 3;
    sc_print("embedded NUL\n");

    /* Even a completely full table and arena must serve existing IDs. */
    r = intern(bytes[..7], r.used, ends[..3], 3, "a\0b");
    if (r.status != ARENA_OK || r.id != 3 || r.offset != 3 || r.used != 7) return 4;
    r = intern(bytes[..7], r.used, ends[..3], 3, "a");
    if (r.status != ARENA_OK || r.id != 2 || r.offset != 1 || r.used != 7) return 4;
    sc_print("duplicate\n");

    r = intern(bytes[..9], 7, ends[..4], 3, "xy");
    if (r.status != ARENA_FULL || r.id != 0 || r.used != 7 ||
        bytes[7] != 99 || bytes[8] != 99 || ends[3] != 0) return 5;
    r = intern(bytes[..9], 7, ends[..3], 3, "x");
    if (r.status != ARENA_FULL || r.id != 0 || r.used != 7 || bytes[7] != 99) return 5;
    sc_print("full\n");

    r = intern(bytes[..9], 7, ends[..4], 3, "x");
    if (r.status != ARENA_OK || r.id != 4 || r.offset != 7 || r.used != 9 ||
        bytes[7] != 'x' || bytes[8] != 0 || ends[3] != 9) return 6;
    r = arena_append(bytes[..9], 9, "");
    if (r.status != ARENA_FULL || r.used != 9) return 6;
    sc_print("exact fit\n");

    r = arena_append(bytes[..9], 10, "");
    if (r.status != ARENA_INVALID || r.used != 10) return 7;
    r = intern(bytes[..9], 10, ends[..4], 4, "a");
    if (r.status != ARENA_INVALID || r.id != 0 || r.used != 10) return 7;
    r = intern(bytes[..9], 8, ends[..4], 4, "a");
    if (r.status != ARENA_INVALID || r.id != 0 || r.used != 8 || ends[3] != 9 || bytes[7] != 'x') return 7;
    sc_print("invalid usage\n");
    return 0;
}

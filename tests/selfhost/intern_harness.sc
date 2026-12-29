#include "arena_api.h"

/* The C workflow writes one length byte followed by that many raw bytes.
 * Report the stored length and bytes, including the trailing terminator. */
static int replay(const uint8_t[_Slice] file) {
    uint8_t bytes[1024] = {};
    size_t ends[128] = {};
    size_t used = 0;
    size_t count = 0;
    size_t at = 0;
    while (at < file.len) {
        size_t len = (size_t)file[at];
        ++at;
        if (len > file.len - at) return 11;
        struct ArenaResult r = intern(bytes[..1024], &used, ends[..128], &count, file[at..at + len]);
        if (r.status != ARENA_OK || r.id == 0 || r.id > count || r.used != used) return 12;
        size_t start = r.id == 1 ? 0 : ends[r.id - 2];
        size_t end = ends[r.id - 1];
        if (start != r.offset || end <= start || end > used || ends[count - 1] != used) return 13;
        sc_print_u64((uint64_t)r.id);
        sc_print(" ");
        sc_print_u64((uint64_t)count);
        sc_print(" ");
        sc_print_u64((uint64_t)(end - start - 1));
        for (size_t i = start; i < end; ++i) {
            sc_print(" ");
            sc_print_u64((uint64_t)bytes[i]);
        }
        sc_print("\n");
        at += len;
    }
    return 0;
}

static bool unchanged(const uint8_t[_Slice] bytes, const size_t[_Slice] ends, size_t used, size_t count) {
    return used == 7 && count == 3 && ends[0] == 1 && ends[1] == 3 && ends[2] == 7 && ends[3] == 0 &&
           bytes[0] == 0 && bytes[1] == 'a' && bytes[2] == 0 && bytes[3] == 'a' && bytes[4] == 0 &&
           bytes[5] == 'b' && bytes[6] == 0 && bytes[7] == 99 && bytes[8] == 99;
}

int main(int argc, char *argv[]) {
    if (argc == 2) {
        int fd = sc_open_read(argv[1]);
        if (fd < 0) return 8;
        uint8_t buffer[4096] = {};
        int64_t got = sc_read_fd(fd, &buffer[0], sizeof(buffer));
        if (sc_close_fd(fd) != 0 || got <= 0 || (size_t)got >= sizeof(buffer)) return 9;
        return replay(buffer[..(size_t)got]);
    }
    uint8_t bytes[9] = { 99, 99, 99, 99, 99, 99, 99, 99, 99 };
    size_t ends[4] = { 0, 0, 0, 0 };
    size_t used = 0;
    size_t count = 0;
    struct ArenaResult r = intern(bytes[..9], &used, ends[..4], &count, "");
    if (r.status != ARENA_OK || r.id != 1 || r.offset != 0 || r.used != 1 ||
        used != 1 || count != 1 || bytes[0] != 0 || ends[0] != 1) return 1;
    sc_print("empty\n");

    r = intern(bytes[..9], &used, ends[..4], &count, "a");
    if (r.status != ARENA_OK || r.id != 2 || r.offset != 1 || r.used != 3 ||
        used != 3 || count != 2 || bytes[1] != 'a' || bytes[2] != 0 || ends[1] != 3) return 2;
    sc_print("ordinary\n");

    const uint8_t[_Slice] input = "a\0b!";
    r = intern(bytes[..9], &used, ends[..4], &count, input[..3]);
    if (r.status != ARENA_OK || r.id != 3 || r.offset != 3 || r.used != 7 ||
        !unchanged(bytes[..9], ends[..4], used, count)) return 3;
    sc_print("embedded NUL\n");

    /* Even a completely full table and arena must serve existing IDs. */
    r = intern(bytes[..7], &used, ends[..3], &count, "a\0b");
    if (r.status != ARENA_OK || r.id != 3 || r.offset != 3 || r.used != 7 ||
        !unchanged(bytes[..9], ends[..4], used, count)) return 4;
    r = intern(bytes[..7], &used, ends[..3], &count, "a");
    if (r.status != ARENA_OK || r.id != 2 || r.offset != 1 || r.used != 7 ||
        !unchanged(bytes[..9], ends[..4], used, count)) return 4;
    sc_print("duplicate\n");

    r = intern(bytes[..9], &used, ends[..4], &count, "xy");
    if (r.status != ARENA_FULL || r.id != 0 || r.used != 7 ||
        !unchanged(bytes[..9], ends[..4], used, count)) return 5;
    r = intern(bytes[..9], &used, ends[..3], &count, "x");
    if (r.status != ARENA_FULL || r.id != 0 || r.used != 7 ||
        !unchanged(bytes[..9], ends[..4], used, count)) return 5;
    sc_print("full\n");

    /* Corruption after an early match must still fail before any write. */
    bytes[6] = 42;
    r = intern(bytes[..9], &used, ends[..4], &count, "a");
    if (r.status != ARENA_INVALID || r.id != 0 || bytes[6] != 42) return 7;
    bytes[6] = 0;
    if (!unchanged(bytes[..9], ends[..4], used, count)) return 7;
    r = intern(bytes[..9], &used, ends[..4], &count, "x");
    if (r.status != ARENA_OK || r.id != 4 || r.offset != 7 || r.used != 9 ||
        used != 9 || count != 4 || bytes[7] != 'x' || bytes[8] != 0 || ends[3] != 9) return 6;
    r = arena_append(bytes[..9], 9, "");
    if (r.status != ARENA_FULL || r.used != 9) return 6;
    sc_print("exact fit\n");

    r = arena_append(bytes[..9], 10, "");
    if (r.status != ARENA_INVALID || r.used != 10) return 7;
    size_t bad = 10;
    r = intern(bytes[..9], &bad, ends[..4], &count, "a");
    if (r.status != ARENA_INVALID || r.id != 0 || r.used != 10 || bad != 10 || count != 4) return 7;
    bad = 8;
    r = intern(bytes[..9], &bad, ends[..4], &count, "a");
    if (r.status != ARENA_INVALID || r.id != 0 || r.used != 8 || bad != 8 || count != 4 ||
        ends[3] != 9 || bytes[7] != 'x') return 7;
    sc_print("invalid usage\n");
    return 0;
}

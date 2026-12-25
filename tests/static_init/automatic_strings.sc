#include <stddef.h>
#include <stdint.h>

/* A string literal fills a character array inside an automatic aggregate. The
 * array gets the literal's bytes and zeros after them, whatever the stack held
 * before. */

struct Name { char name[8]; int x; };
struct Bytes { uint8_t name[8]; int x; };
struct Signed { int8_t name[4]; volatile char mark[3]; uint8_t after; };
struct Exact { char name[3]; char after; };
struct Outer { int before; struct Name inner; char tail[4]; };
struct Large { char name[300]; int x; };
struct Partial { int first; char name[5]; long long last; };

static int check(int id, bool ok) {
    if (!ok) sc_print_i64(id);
    return ok ? 0 : 1;
}

/* Leaves nonzero bytes where the next call puts its locals. */
static int dirty(int seed) {
    uint8_t stack[512] = {};
    for (size_t i = 0; i < 512; ++i) stack[i] = (uint8_t)(255 - (seed & 1));
    int sum = 0;
    for (size_t i = 0; i < 512; ++i) sum += stack[i];
    return sum;
}

static bool holds(const char[_Slice] got, const uint8_t[_Slice] want) {
    if (got.len < want.len) return false;
    for (size_t i = 0; i < want.len; ++i) {
        if (got[i] != (char)want[i]) return false;
    }
    for (size_t i = want.len; i < got.len; ++i) {
        if (got[i] != 0) return false;
    }
    return true;
}

static int declared(void) {
    struct Name designated = { .name = "abc", .x = 42 };
    struct Name positional = { "abc", 42 };
    struct Name padded = { "abcdefg", 7 };
    struct Name full = { "abcdefgh", 8 };
    struct Name empty = { "", 9 };
    struct Name reversed = { .x = 5, .name = "zy" };
    const struct Name constant = { ("paren"), 6 };
    constexpr struct Name fixed = { "cx", 3 };
    struct Exact exact = { "abc", 7 };
    return check(1, holds(designated.name[0..8], "abc") && designated.x == 42) +
           check(2, holds(positional.name[0..8], "abc") && positional.x == 42) +
           check(3, holds(padded.name[0..8], "abcdefg") && padded.x == 7) +
           check(4, holds(full.name[0..8], "abcdefgh") && full.x == 8) +
           check(5, holds(empty.name[0..8], "") && empty.x == 9) +
           check(6, holds(reversed.name[0..8], "zy") && reversed.x == 5) +
           check(7, holds(constant.name[0..8], "paren") && constant.x == 6) +
           check(8, fixed.name[0] == 'c' && fixed.name[1] == 'x' && fixed.name[2] == 0 && fixed.x == 3) +
           check(9, holds(exact.name[0..3], "abc") && exact.after == 7);
}

static int elements(void) {
    struct Bytes bytes = { "xyz", 1 };
    struct Signed narrow = { "ab", "cd", 200 };
    bool rest = true;
    for (size_t i = 3; i < 8; ++i) rest = rest && bytes.name[i] == 0;
    return check(20, bytes.name[0] == 'x' && bytes.name[1] == 'y' && bytes.name[2] == 'z' && rest && bytes.x == 1) +
           check(21, narrow.name[0] == 'a' && narrow.name[1] == 'b' && narrow.name[2] == 0 && narrow.name[3] == 0) +
           check(22, narrow.mark[0] == 'c' && narrow.mark[1] == 'd' && narrow.mark[2] == 0 && narrow.after == 200);
}

static int nested(void) {
    struct Outer outer = { 1, { "in", 2 }, "tl" };
    struct Outer partial = { .inner = { .name = "deep" }, .tail = "" };
    struct Name row[3] = { { "r0", 10 }, { "row-one", 11 } };
    struct Partial middle = { .name = "abcd", .last = -5 };
    struct Large large = { "a string of more than sixteen bytes", 4 };
    return check(30, outer.before == 1 && holds(outer.inner.name[0..8], "in") && outer.inner.x == 2 &&
                         holds(outer.tail[0..4], "tl")) +
           check(31, partial.before == 0 && holds(partial.inner.name[0..8], "deep") && partial.inner.x == 0 &&
                         holds(partial.tail[0..4], "")) +
           check(32, holds(row[0].name[0..8], "r0") && row[0].x == 10 && holds(row[1].name[0..8], "row-one") &&
                         row[1].x == 11 && holds(row[2].name[0..8], "") && row[2].x == 0) +
           check(33, middle.first == 0 && holds(middle.name[0..5], "abcd") && middle.last == -5) +
           check(34, holds(large.name[0..300], "a string of more than sixteen bytes") && large.x == 4);
}

static struct Name returned(int x) { return (struct Name){ .name = "ret", .x = x }; }
static bool passed(struct Name value, int x) { return holds(value.name[0..8], "arg") && value.x == x; }

static int literals(int k) {
    struct Name value = returned(3);
    int failed = check(40, holds(value.name[0..8], "ret") && value.x == 3) +
                 check(41, passed((struct Name){ "arg", k }, k));
    value = (struct Name){ "longer", 4 };
    value = (struct Name){ "ab", 5 };
    failed += check(42, holds(value.name[0..8], "ab") && value.x == 5);
    struct Name chosen = k > 100 ? (struct Name){ "x", 1 } : (struct Name){ "yes", 2 };
    failed += check(43, holds(chosen.name[0..8], "yes") && chosen.x == 2);
    for (int i = 0; i < 2; ++i) {
        struct Name fresh = { "loop", i };
        failed += check(44 + i, holds(fresh.name[0..8], "loop") && fresh.x == i);
        fresh.name[6] = 'z';
    }
    return failed;
}

int main(void) {
    int failed = 0;
    for (int i = 0; i < 2; ++i) {
        failed += check(90, dirty(i) != 0) + declared();
        failed += check(91, dirty(i) != 0) + elements();
        failed += check(92, dirty(i) != 0) + nested();
        failed += check(93, dirty(i) != 0) + literals(i + 1);
    }
    if (failed == 0) sc_print("automatic strings ok\n");
    return failed;
}

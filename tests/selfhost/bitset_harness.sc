/*
 * Runs src/common/bitset.sc itself. Each line of the file has two sets and a bit:
 *   WIDTH WORDS... WIDTH WORDS... BIT
 * in decimal, with one word for each 64 bits or part of them. It prints what every
 * operation makes of the first set, with the second set or the bit, and what it returns.
 * The names are those of selfhost_bitset.c. "self" is the first set with itself, which
 * Safe C23 allows only for the two operations that change neither.
 *
 * With a second argument, "set", "clear" or "test", it does that with the first bit of
 * a word that the slice does not have, which must trap.
 */
#include "common/bitset.sc"

static constexpr size_t MAX_FILE = 262144;
static constexpr size_t MAX_WORDS = 16;

struct Set {
    uint32_t bits;
    size_t len;
    uint64_t words[MAX_WORDS];
};

static uint64_t read_number(const uint8_t[_Slice] file, size_t *at) {
    uint64_t n = 0;
    while (file[*at] >= '0') {
        n = n * 10 + (uint64_t)(file[*at] - '0');
        ++*at;
    }
    ++*at;
    return n;
}

static struct Set read_set(const uint8_t[_Slice] file, size_t *at) {
    struct Set s = { .bits = (uint32_t)read_number(file, at) };
    s.len = ((size_t)s.bits + 63) / 64;
    for (size_t i = 0; i < s.len; ++i) s.words[i] = read_number(file, at);
    return s;
}

static void print_number(uint64_t n) {
    sc_print(" ");
    sc_print_u64(n);
}

static void print_words(const struct Set *s) {
    for (size_t i = 0; i < s->len; ++i) print_number(s->words[i]);
}

static void answer(const struct Set *a, const struct Set *b, uint32_t bit) {
    struct Set x = *a;
    sc_bitset_core_set(x.words[..x.len], x.bits, bit);
    sc_print("set");
    print_words(&x);
    x = *a;
    sc_bitset_core_clear(x.words[..x.len], x.bits, bit);
    sc_print(" clear");
    print_words(&x);
    x = *a;
    bool changed = sc_bitset_core_union_with(x.words[..x.len], b->words[..b->len]);
    sc_print(" union");
    print_number(changed ? 1 : 0);
    print_words(&x);
    x = *a;
    changed = sc_bitset_core_intersect_with(x.words[..x.len], b->words[..b->len]);
    sc_print(" intersect");
    print_number(changed ? 1 : 0);
    print_words(&x);
    x = *a;
    changed = sc_bitset_core_diff_with(x.words[..x.len], b->words[..b->len]);
    sc_print(" diff");
    print_number(changed ? 1 : 0);
    print_words(&x);
    x = *a;
    sc_bitset_core_copy(x.words[..x.len], b->words[..b->len]);
    sc_print(" copy");
    print_words(&x);
    sc_bitset_core_clear_all(x.words[..x.len]);
    sc_print(" none");
    print_words(&x);

    const uint64_t[_Slice] words = a->words[..a->len];
    const uint64_t[_Slice] others = b->words[..b->len];
    sc_print(" test");
    print_number(sc_bitset_core_test(words, a->bits, bit) ? 1 : 0);
    sc_print(" equals");
    print_number(a->bits == b->bits && sc_bitset_core_equals(words, others) ? 1 : 0);
    sc_print(" intersects");
    print_number(sc_bitset_core_intersects(words, others) ? 1 : 0);
    sc_print(" count");
    print_number(sc_bitset_core_count(words));
    sc_print(" self");
    print_number(sc_bitset_core_equals(words, words) ? 1 : 0);
    print_number(sc_bitset_core_intersects(words, words) ? 1 : 0);
    sc_print("\n");
}

static void reach_past(const uint8_t[_Slice] operation) {
    uint64_t words[2] = {};
    sc_print("past ");
    if (operation[0] == 's') sc_bitset_core_set(words[..1], 128, 64);
    else if (operation[0] == 'c') sc_bitset_core_clear(words[..1], 128, 64);
    else print_number(sc_bitset_core_test(words[..1], 128, 64) ? 1 : 0);
}

int main(int argc, char *argv[]) {
    if (argc < 2) return 2;
    if (argc > 2) {
        reach_past(sc_bytes(argv[2]));
        return 5;
    }
    int fd = sc_open_read(argv[1]);
    if (fd < 0) return 3;
    uint8_t buffer[MAX_FILE] = {};
    int64_t got = sc_read_fd(fd, &buffer[0], sizeof(buffer));
    if (sc_close_fd(fd) != 0 || got <= 0 || (size_t)got >= sizeof(buffer)) return 4;
    const uint8_t[_Slice] file = buffer[..(size_t)got];

    size_t at = 0;
    while (at < file.len) {
        const struct Set a = read_set(file, &at);
        const struct Set b = read_set(file, &at);
        answer(&a, &b, (uint32_t)read_number(file, &at));
    }
    return 0;
}

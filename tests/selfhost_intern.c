#include "selfhost_intern.h"

#include "common/intern.h"
#include "test_process.h"

#include <string.h>

static void spelling(ScInterner *table, FILE *queries, FILE *answers, const char *bytes, size_t length, ScSymId expected) {
    REQUIRE(length <= UINT8_MAX && fputc((int)length, queries) != EOF);
    REQUIRE(fwrite(bytes, 1, length, queries) == length);
    ScSymId id = sc_intern_n(table, bytes, length);
    const char *stored = sc_intern_str(table, id);
    size_t len = sc_intern_len(table, id);
    REQUIRE(id == expected && len == length && memcmp(stored, bytes, len) == 0 && stored[len] == 0);
    REQUIRE(fprintf(answers, "%u %u %zu", (unsigned)id, (unsigned)table->count, len) > 0);
    for (size_t i = 0; i <= len; ++i) REQUIRE(fprintf(answers, " %u", (unsigned)(unsigned char)stored[i]) > 0);
    REQUIRE(fputc('\n', answers) != EOF);
}

size_t selfhost_intern_cases(FILE *queries, FILE *answers) {
    ScArena arena = {};
    ScInterner table = {};
    sc_arena_init(&arena, 4096);
    sc_intern_init(&table, &arena, SC_INTERN_MIN_CAP);
    static const struct {
        const char *bytes;
        size_t length;
        ScSymId id;
    } cases[] = {
        { "a", 1, 1 }, { "a\0b", 3, 2 }, { "a\0c", 3, 3 }, { "a\0b", 3, 2 },
        { "", 0, 4 }, { "\0", 1, 5 }, { "", 0, 4 }, { "a", 1, 1 },
    };
    size_t operations = 0;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        spelling(&table, queries, answers, cases[i].bytes, cases[i].length, cases[i].id);
        ++operations;
    }
    /* Grow the C table, then look up every generated spelling in reverse.
     * No operation needs to grow the checked fixture's backing slices. */
    for (unsigned pass = 0; pass < 2; ++pass) {
        for (unsigned i = 0; i < 64; ++i) {
            unsigned n = pass == 0 ? i : 63 - i;
            const char key[] = { '\xff', 0, (char)n };
            spelling(&table, queries, answers, key, sizeof key, 6 + n);
            ++operations;
        }
    }
    REQUIRE(table.count == 69);
    sc_intern_destroy(&table);
    sc_arena_destroy(&arena);
    return operations;
}

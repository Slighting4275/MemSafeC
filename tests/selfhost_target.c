/* See selfhost_target.h. */

#include "selfhost_target.h"
#include "common/target.h"
#include "target_sc.h"
#include "test_process.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define sc_target_default stage0_target_default
#define sc_target_parse stage0_target_parse
#define sc_target_list_help stage0_target_list_help
#include "common/target.c"
#undef sc_target_default
#undef sc_target_parse
#undef sc_target_list_help

const char *const SELFHOST_TRIPLES[SELFHOST_TARGET_COUNT] = {
    [TG_X86_64_LINUX_GNU] = "x86_64-linux-gnu",
    [TG_AARCH64_LINUX_GNU] = "aarch64-linux-gnu",
    [TG_X86_64_WINDOWS_MSVC] = "x86_64-windows-msvc",
    [TG_AARCH64_MACOS] = "aarch64-macos",
    [TG_X86_64_MACOS] = "x86_64-macos",
};
static_assert(sizeof SC_TARGETS / sizeof *SC_TARGETS == SELFHOST_TARGET_COUNT);

/* No padding, so the bytes after the triple show a field that the list below lacks. */
static_assert(sizeof(ScTargetInfo) == offsetof(ScTargetInfo, x86_avx2) + sizeof(bool));

/* Every field but the triple, in order. */
static constexpr size_t FACTS = 18;
typedef struct Facts {
    unsigned values[FACTS];
} Facts;

static Facts facts(const ScTargetInfo *t) {
    return (Facts){ { t->arch, t->os, t->obj_fmt, t->call_conv, t->ptr_size, t->ptr_align, t->long_size, t->long_align,
                      t->llong_size, t->llong_align, t->wchar_size, t->page_size, t->shadow_space, t->stack_probe_size,
                      t->char_is_signed, t->pie_mandatory, t->slice_uses_hidden_ptr, t->x86_avx2 } };
}

static void require_same_target(const ScTargetInfo *stage0, const ScTargetInfo *shipped) {
    REQUIRE(strlen(stage0->triple) == strlen(shipped->triple) && strcmp(stage0->triple, shipped->triple) == 0);
    Facts a = facts(stage0), b = facts(shipped);
    for (size_t i = 0; i < FACTS; ++i) {
        if (a.values[i] != b.values[i]) {
            fprintf(stderr, "%s: field %zu is %u in stage 0 and %u as shipped\n", stage0->triple, i, a.values[i], b.values[i]);
        }
        REQUIRE(a.values[i] == b.values[i]);
    }
    REQUIRE(memcmp(&stage0->arch, &shipped->arch, sizeof *stage0 - offsetof(ScTargetInfo, arch)) == 0);
    REQUIRE(!stage0->x86_avx2 && !shipped->x86_avx2);
}

/* `size` counts the NUL. */
static void require_terminated(sc_slice_c_uint8_t text, const char *expected) {
    REQUIRE(text.len == strlen(expected) + 1 && memcmp(text.ptr, expected, text.len) == 0);
}

/* Both tables on one name, which goes to the harness too. Returns whether it was refused. */
static size_t ask(FILE *queries, FILE *answers, const char *name) {
    ScTargetInfo unset, stage0, shipped;
    memset(&unset, 0xa5, sizeof unset);
    stage0 = shipped = unset;
    bool found = stage0_target_parse(name, &stage0), shipped_found = sc_target_parse(name, &shipped);
    if (shipped_found != found) fprintf(stderr, "only one table has \"%s\"\n", name);
    REQUIRE(shipped_found == found);
    fprintf(queries, "%zu\n%s", strlen(name), name);
    if (!found) {
        REQUIRE(memcmp(&stage0, &unset, sizeof unset) == 0 && memcmp(&shipped, &unset, sizeof unset) == 0);
        fputs("-\n", answers);
        return 1;
    }
    require_same_target(&stage0, &shipped);
    size_t i = 0;
    while (strcmp(SELFHOST_TRIPLES[i], name) != 0) ++i;
    fprintf(answers, "%zu\n", i);
    return 0;
}

static const char *const REJECTED[] = {
    "", " ", "-", ",", "x86_64", "aarch64", "linux", "native", "host", "default", "0",
    "x86_64-linux", "x86_64-linux-musl", "x86_64-unknown-linux-gnu", "x86_64-pc-linux-gnu", "x86_64_linux_gnu",
    "x86-64-linux-gnu", "amd64-linux-gnu", "i686-linux-gnu", "x86_64-linux-gnux32", "X86_64-LINUX-GNU", "x86_64-Linux-gnu",
    "aarch64-linux", "arm64-linux-gnu", "aarch64_be-linux-gnu", "x86_64-windows", "x86_64-windows-gnu", "x86_64-pc-windows-msvc",
    "aarch64-windows-msvc", "arm64-macos", "aarch64-apple-darwin", "aarch64-macos13", "aarch64-macOS", "x86_64-macos-gnu",
    "x86_64-darwin", "mips64-unknown-none", "x86_64-linux-gnu\n", "x86_64-linux-gnu,aarch64-linux-gnu", "=x86_64-linux-gnu",
    "x86_64-linux-gnu, aarch64-linux-gnu, x86_64-windows-msvc, aarch64-macos, x86_64-macos",
};

/* Every name one edit away from a triple: cut short, or a byte changed, dropped or doubled. */
static size_t ask_near_misses(FILE *queries, FILE *answers, const char *triple) {
    size_t rejected = 0, length = strlen(triple);
    char name[64];
    for (size_t i = 0; i < length; ++i) {
        snprintf(name, sizeof name, "%.*s", (int)i, triple);
        rejected += ask(queries, answers, name);
        snprintf(name, sizeof name, "%.*s%s", (int)i, triple, triple + i + 1);
        rejected += ask(queries, answers, name);
        snprintf(name, sizeof name, "%.*s%s", (int)i + 1, triple, triple + i);
        rejected += ask(queries, answers, name);
        static const unsigned char FLIPS[] = { 0x01, 0x20, 0x80 }; /* The case, among others. */
        for (size_t f = 0; f < sizeof FLIPS; ++f) {
            snprintf(name, sizeof name, "%s", triple);
            name[i] = (char)((unsigned char)name[i] ^ FLIPS[f]);
            rejected += ask(queries, answers, name);
        }
    }
    for (unsigned c = 1; c <= 0xff; ++c) {
        snprintf(name, sizeof name, "%s%c", triple, (int)c);
        rejected += ask(queries, answers, name);
        snprintf(name, sizeof name, "%c%s", (int)c, triple);
        rejected += ask(queries, answers, name);
    }
    REQUIRE(rejected == 6 * length + 2 * 0xff);
    return rejected;
}

TargetCounts selfhost_target_cases(FILE *queries, FILE *answers) {
    TargetCounts counts = { .fields = FACTS + 1 };
    for (size_t i = 0; i < SELFHOST_TARGET_COUNT; ++i) {
        ScTargetInfo t = {}, again = {};
        REQUIRE(stage0_target_parse(SELFHOST_TRIPLES[i], &t));
        fprintf(answers, "%zu %s 0", strlen(t.triple) + 1, t.triple);
        Facts f = facts(&t);
        for (size_t k = 0; k < FACTS - 1; ++k) fprintf(answers, " %u", f.values[k]); /* target.sc has no x86_avx2. */
        fputc('\n', answers);

        /* The triple is static storage, not the caller's name. */
        require_terminated(sc_target_core_triple((enum TgTarget)i), SELFHOST_TRIPLES[i]);
        REQUIRE(sc_target_parse(SELFHOST_TRIPLES[i], &t) && sc_target_parse(SELFHOST_TRIPLES[i], &again));
        REQUIRE(t.triple == again.triple && t.triple != SELFHOST_TRIPLES[i]);
        REQUIRE(strstr(sc_target_list_help(), t.triple) != nullptr);
    }
    REQUIRE(strcmp(stage0_target_list_help(), sc_target_list_help()) == 0);
    require_terminated(sc_target_core_help(), stage0_target_list_help());
    fprintf(answers, "%zu %s 0\n", strlen(stage0_target_list_help()) + 1, stage0_target_list_help());

    const ScTargetInfo host0 = stage0_target_default(), host = sc_target_default();
    require_same_target(&host0, &host);

    ScTargetInfo t = {};
    REQUIRE(!stage0_target_parse(nullptr, &t) && !sc_target_parse(nullptr, &t) && t.triple == nullptr);
    REQUIRE(!stage0_target_parse(SELFHOST_TRIPLES[0], nullptr) && !sc_target_parse(SELFHOST_TRIPLES[0], nullptr));
    REQUIRE(!stage0_target_parse(nullptr, nullptr) && !sc_target_parse(nullptr, nullptr));

    for (size_t i = 0; i < sizeof REJECTED / sizeof *REJECTED; ++i) counts.rejected += ask(queries, answers, REJECTED[i]);
    REQUIRE(counts.rejected == sizeof REJECTED / sizeof *REJECTED);
    for (size_t i = 0; i < SELFHOST_TARGET_COUNT; ++i) {
        REQUIRE(ask(queries, answers, SELFHOST_TRIPLES[i]) == 0);
        counts.rejected += ask_near_misses(queries, answers, SELFHOST_TRIPLES[i]);
    }
    static constexpr size_t LONG = 4096;
    char *name = malloc(LONG + 1);
    REQUIRE(name != nullptr);
    memset(name, 'x', LONG);
    name[LONG] = '\0';
    counts.rejected += ask(queries, answers, name);
    free(name);

    /* A C string cannot hold these, but a slice can: a name with its terminator, and more. */
    fprintf(queries, "%zu\n%s%c", strlen(SELFHOST_TRIPLES[0]) + 1, SELFHOST_TRIPLES[0], 0);
    fprintf(queries, "%zu\n%s%cx", strlen(SELFHOST_TRIPLES[0]) + 2, SELFHOST_TRIPLES[0], 0);
    fputs("-\n-\n", answers);
    counts.rejected += 2;
    return counts;
}

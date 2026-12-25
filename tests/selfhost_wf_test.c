/*
 * The self-hosting gate. src/pkg/semver.sc and src/backend/sha256.sc are
 * compiler modules written in Safe C23: build/safec23-stage0 emits them and
 * build/safec23 links the results.
 *
 *   1. Fixed point: the finished compiler emits the same bytes as stage 0.
 *   2. Each module gives the same answers on both backends and through the C API
 *      the compiler itself uses.
 *   3. `emit-c --lib` units compile, link together and keep their run-time
 *      checks, and library mode rejects everything ordinary compilation does.
 *   4. String literals become const uint8_t[_Slice] values with the same bytes
 *      and traps on both backends and in library units.
 *
 * Usage: selfhost_wf_test COMPILER, with the bootstrap outputs beside it.
 * Outputs go under build/, since /tmp may be mounted noexec.
 */

#define _XOPEN_SOURCE 700

#include "backend/sha256.h"
#include "pkg/semver.h"
#include "test_process.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SEMVER_HARNESS "tests/selfhost/semver_harness.sc"
#define SHA256_HARNESS "tests/selfhost/sha256_harness.sc"
#define BYTE_LITERALS "tests/selfhost/byte_literals.sc"
#define FILCC "/opt/fil/bin/filcc"

static constexpr size_t PATH_SIZE = 512;
static constexpr unsigned SECONDS = 120;

typedef struct Setup {
    const char *compiler;
    char stage0[PATH_SIZE];
    char generated[PATH_SIZE]; /* The directory of the units the compiler links. */
    char work[PATH_SIZE];
} Setup;

static void path_in(char out[static PATH_SIZE], const char *dir, const char *name) {
    int n = snprintf(out, PATH_SIZE, "%s/%s", dir, name);
    REQUIRE(n > 0 && (size_t)n < PATH_SIZE);
}

static void require_success(const char *const argv[]) {
    Result r = run_command_timeout(argv, SECONDS);
    if (r.status != 0) fprintf(stderr, "%s", r.err.data);
    REQUIRE(r.status == 0);
    free_result(r);
}

static void remove_file(const Setup *s, const char *name) {
    char path[PATH_SIZE];
    path_in(path, s->work, name);
    REQUIRE(unlink(path) == 0);
}

/* ------------------------------------------------------------------------- */

static void require_same_file(const char *a_dir, const char *b_dir, const char *name) {
    char a_path[PATH_SIZE], b_path[PATH_SIZE];
    path_in(a_path, a_dir, name);
    path_in(b_path, b_dir, name);
    Blob a = read_file(a_path), b = read_file(b_path);
    REQUIRE(a.size > 0 && a.size == b.size && memcmp(a.data, b.data, a.size) == 0);
    free(a.data);
    free(b.data);
}

typedef struct Module {
    const char *source;
    const char *unit;
    const char *header;
} Module;

static const Module MODULES[] = {
    { "src/pkg/semver.sc", "semver_sc.c", "semver_sc.h" },
    { "src/backend/sha256.sc", "sha256_sc.c", "sha256_sc.h" },
};

static void test_fixed_point(const Setup *s, const Module *m) {
    /* Stage 0 runs again to show that the linked unit is not stale. */
    const char *const stages[] = { s->stage0, s->compiler };
    for (size_t i = 0; i < 2; ++i) {
        char unit[PATH_SIZE], header[PATH_SIZE], header_option[PATH_SIZE + 16];
        path_in(unit, s->work, m->unit);
        path_in(header, s->work, m->header);
        snprintf(header_option, sizeof header_option, "--lib-header=%s", header);
        require_success((const char *const[]){ stages[i], "emit-c", "--lib", header_option, "-o", unit, m->source, nullptr });
        require_same_file(s->generated, s->work, m->unit);
        require_same_file(s->generated, s->work, m->header);

        Blob text = read_file(unit);
        REQUIRE(strstr(text.data, "stdbool.h") == nullptr && strstr(text.data, " main(") == nullptr);
        free(text.data);
        remove_file(s, m->unit);
        remove_file(s, m->header);
    }
    printf("PASS self-host fixed point: stage 0 and stage 1 emit identical %s and %s\n", m->unit, m->header);
}

/* ------------------------------------------------------------------------- */

typedef struct Case {
    const char *query;
    const char *answer;
} Case;

/* What SEMVER_HARNESS prints for its own string-literal arguments, before any query. */
static const char LITERAL_ANSWERS[] =
    "0 1 2 3 -6:5 -12:1 +14:7\n1\n2\n" /* "1.2.3-alpha.1+build.7", "", "1.2.3\0" */
    "-1\n1\n";

/* Numbers after "p", and after "e", are enum SvStatus values. */
static const Case PARSE_CASES[] = {
    { "p\t0.0.0", "0 0 0 0" },
    { "p\t1.2.3", "0 1 2 3" },
    { "p\t18446744073709551615.0.0", "0 18446744073709551615 0 0" },
    { "p\t1.2.3-alpha.1", "0 1 2 3 -6:5 -12:1" },
    { "p\t1.2.3-0", "0 1 2 3 -6:1" },
    { "p\t1.2.3-0a.-", "0 1 2 3 -6:2 -9:1" },
    { "p\t1.2.3+001.b-7", "0 1 2 3 +6:7" },
    { "p\t1.2.3-rc.1+b", "0 1 2 3 -6:2 -9:1 +11:1" },
    { "p\t", "1" },
    { "p\t1", "2" },
    { "p\t1.2", "2" },
    { "p\t1.2.", "2" },
    { "p\t1.2.3.4", "2" },
    { "p\t01.2.3", "2" },
    { "p\t1.02.3", "2" },
    { "p\t1.2.03", "2" },
    { "p\tv1.2.3", "2" },
    { "p\t 1.2.3", "2" },
    { "p\t1.2.3 ", "2" },
    { "p\t-1.2.3", "2" },
    { "p\t18446744073709551616.0.0", "2" },
    { "p\t1.2.3-a_b", "2" },
    { "p\t1.2.3-", "4" },
    { "p\t1.2.3-a..b", "4" },
    { "p\t1.2.3-a.", "4" },
    { "p\t1.2.3-01", "4" },
    { "p\t1.2.3+", "5" },
    { "p\t1.2.3+a..b", "5" },
    { "p\t1.2.3-1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1.1", "3" },
};

/* Ascending SemVer 2.0.0 section 11 precedence; every pair is compared. */
static const char *const PRECEDENCE[] = {
    "0.0.1", "0.1.0", "1.0.0-0", "1.0.0-2", "1.0.0-10", "1.0.0-99999999999999999999", "1.0.0--", "1.0.0-0a",
    "1.0.0-A", "1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-alphabet", "1.0.0-beta", "1.0.0-beta.2",
    "1.0.0-beta.11", "1.0.0-rc.1", "1.0.0", "1.0.1", "1.2.0", "1.10.0", "2.0.0", "10.0.0",
};
static constexpr size_t PRECEDENCE_COUNT = sizeof PRECEDENCE / sizeof *PRECEDENCE;

static const Case ORDER_CASES[] = {
    { "c\t1.0.0+a\t1.0.0+b", "0" },
    { "c\t1.0.0-x+a\t1.0.0-x", "0" },
    { "c\t1.0.0+z\t1.0.1", "-1" },
};

static const Case MATCH_CASES[] = {
    /* Caret keeps the leftmost nonzero part given; a bare version is a caret. */
    { "m\t^1.2.3\t1.2.3", "1" }, { "m\t^1.2.3\t1.9.0", "1" }, { "m\t^1.2.3\t1.2.2", "0" }, { "m\t^1.2.3\t2.0.0", "0" },
    { "m\t1.2.3\t1.9.0", "1" }, { "m\t1.2.3\t2.0.0", "0" }, { "m\t^0.2.3\t0.2.9", "1" }, { "m\t^0.2.3\t0.3.0", "0" },
    { "m\t^0.0.3\t0.0.3", "1" }, { "m\t^0.0.3\t0.0.4", "0" }, { "m\t^0.0\t0.0.9", "1" }, { "m\t^0.0\t0.1.0", "0" },
    { "m\t^0\t0.9.9", "1" }, { "m\t^0\t1.0.0", "0" }, { "m\t^1\t1.99.0", "1" },
    /* Tilde keeps MAJOR.MINOR, or MAJOR alone. */
    { "m\t~1.2.3\t1.2.9", "1" }, { "m\t~1.2.3\t1.3.0", "0" }, { "m\t~1.2.3\t1.2.2", "0" }, { "m\t~1.2\t1.2.0", "1" },
    { "m\t~1.2\t1.3.0", "0" }, { "m\t~1\t1.9.0", "1" }, { "m\t~1\t2.0.0", "0" },
    { "m\t=1.2.3\t1.2.3", "1" }, { "m\t=1.2.3\t1.2.3+b", "1" }, { "m\t=1.2.3\t1.2.4", "0" }, { "m\t=1.2\t1.2.9", "1" },
    { "m\t=1\t1.7.0", "1" }, { "m\t=1\t2.0.0", "0" },
    { "m\t>1.2.3\t1.2.4", "1" }, { "m\t>1.2.3\t1.2.3", "0" }, { "m\t>1.2\t1.2.9", "0" }, { "m\t>1.2\t1.3.0", "1" },
    { "m\t>1\t1.9.9", "0" }, { "m\t>1\t2.0.0", "1" },
    { "m\t>=1.2.3\t1.2.3", "1" }, { "m\t>=1.2.3\t1.2.2", "0" }, { "m\t>=1.2\t1.2.0", "1" }, { "m\t>=1.2\t1.1.9", "0" },
    { "m\t<1.2.3\t1.2.2", "1" }, { "m\t<1.2.3\t1.2.3", "0" }, { "m\t<1.2\t1.1.9", "1" }, { "m\t<1.2\t1.2.0", "0" },
    { "m\t<=1.2.3\t1.2.3", "1" }, { "m\t<=1.2.3\t1.2.4", "0" }, { "m\t<=1.2\t1.2.9", "1" }, { "m\t<=1\t1.9.9", "1" },
    { "m\t<=1\t2.0.0", "0" }, { "m\t*\t0.0.1", "1" }, { "m\t *  \t9.9.9", "1" },
    /* Every clause must hold. */
    { "m\t>=1.2.0, <2.0.0\t1.9.9", "1" }, { "m\t>=1.2.0, <2.0.0\t2.0.0", "0" }, { "m\t>= 1.2 ,< 1.5,>1.3\t1.4.0", "1" },
    { "m\t>= 1.2 ,< 1.5,>1.3\t1.3.9", "0" }, { "m\t*,=1\t2.0.0", "0" },
    /* A prerelease needs a clause that names one of the same release. */
    { "m\t*\t1.0.0-a", "0" }, { "m\t^1.2.3\t1.2.4-a", "0" }, { "m\t>=1.2.3-a\t1.2.3-b", "1" },
    { "m\t>=1.2.3-b\t1.2.3-a", "0" }, { "m\t>=1.2.3-a\t1.2.4-a", "0" }, { "m\t^1.2.3-a\t1.2.3", "1" },
    { "m\t>=1.0.0, <1.2.3-c\t1.2.3-b", "1" },
    /* Bad requirements: status, then the clause at fault. */
    { "m\t\t1.0.0", "e6 0:0" }, { "m\t \t1.0.0", "e7 1:0" }, { "m\t^1,\t1.0.0", "e7 3:0" }, { "m\t!1\t1.0.0", "e8 0:2" },
    { "m\t^1, **\t1.0.0", "e8 4:2" }, { "m\t^x\t1.0.0", "e9 0:2" }, { "m\t^1.x\t1.0.0", "e10 0:4" },
    { "m\t^1.*\t1.0.0", "e10 0:4" }, { "m\t^1.2.x\t1.0.0", "e11 0:6" }, { "m\t^1.2.3-\t1.0.0", "e4 0:7" },
    { "m\t^1.2.3 4\t1.0.0", "e12 0:8" }, { "m\t1.2-a\t1.0.0", "e12 0:5" }, { "m\t^01\t1.0.0", "e9 0:3" },
    { "m\t*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*\t1.0.0", "1" },
    { "m\t*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*,*\t1.0.0", "e13 0:65" },
};

/* The same query through semver.h. */
static void check_c_api(const char *query, const char *answer) {
    char text[1024];
    snprintf(text, sizeof text, "%s", query + 2);
    char *second = strchr(text, '\t');
    if (second != nullptr) *second++ = '\0';
    char err[128];
    ScSemver a = {}, b = {};
    if (query[0] == 'p') {
        bool parsed = sc_semver_parse(text, &a, err, sizeof err);
        REQUIRE(parsed == (strncmp(answer, "0 ", 2) == 0) && (err[0] == '\0') == parsed);
    } else if (query[0] == 'c') {
        REQUIRE(second != nullptr && sc_semver_parse(text, &a, err, sizeof err) &&
                sc_semver_parse(second, &b, err, sizeof err));
        REQUIRE(sc_semver_cmp(&a, &b) == atoi(answer));
    } else {
        ScSemverReq req = {};
        REQUIRE(second != nullptr && sc_semver_parse(second, &b, err, sizeof err));
        bool parsed = sc_semver_req_parse(text, &req, err, sizeof err);
        REQUIRE(parsed == (answer[0] != 'e') && (err[0] == '\0') == parsed);
        if (parsed) REQUIRE(sc_semver_req_matches(&req, &b) == (answer[0] == '1'));
        sc_semver_req_destroy(&req);
    }
    sc_semver_destroy(&a);
    sc_semver_destroy(&b);
}

static size_t ask(FILE *queries, FILE *answers, const char *query, const char *answer) {
    check_c_api(query, answer);
    REQUIRE(fprintf(queries, "%s\n", query) > 0 && fprintf(answers, "%s\n", answer) > 0);
    return 1;
}

static size_t ask_all(FILE *queries, FILE *answers, const Case *cases, size_t count) {
    for (size_t i = 0; i < count; ++i) ask(queries, answers, cases[i].query, cases[i].answer);
    return count;
}

static void test_semver(const Setup *s) {
    char query_path[PATH_SIZE], answer_path[PATH_SIZE], binary[PATH_SIZE];
    path_in(query_path, s->work, "queries");
    path_in(answer_path, s->work, "answers");
    path_in(binary, s->work, "harness");
    FILE *queries = fopen(query_path, "wb"), *answers = fopen(answer_path, "wb");
    REQUIRE(queries != nullptr && answers != nullptr);
    REQUIRE(fputs(LITERAL_ANSWERS, answers) >= 0);
    size_t count = ask_all(queries, answers, PARSE_CASES, sizeof PARSE_CASES / sizeof *PARSE_CASES);
    count += ask_all(queries, answers, ORDER_CASES, sizeof ORDER_CASES / sizeof *ORDER_CASES);
    count += ask_all(queries, answers, MATCH_CASES, sizeof MATCH_CASES / sizeof *MATCH_CASES);
    for (size_t i = 0; i < PRECEDENCE_COUNT; ++i) {
        for (size_t j = 0; j < PRECEDENCE_COUNT; ++j) {
            char query[128];
            snprintf(query, sizeof query, "c\t%s\t%s", PRECEDENCE[i], PRECEDENCE[j]);
            count += ask(queries, answers, query, i == j ? "0" : i < j ? "-1" : "1");
        }
    }
    REQUIRE(fclose(queries) == 0 && fclose(answers) == 0);
    Blob expected = read_file(answer_path);

    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               SEMVER_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, query_path, nullptr });
        if (strcmp(got.data, expected.data) != 0) fprintf(stderr, "wrong answers with %s:\n%s", backends[i], got.data);
        REQUIRE(got.size == expected.size && memcmp(got.data, expected.data, got.size) == 0);
        free(got.data);
        remove_file(s, "harness");
        if (i == 0) remove_file(s, "harness.c"); /* Backend A keeps its C. */
    }
    free(expected.data);
    remove_file(s, "queries");
    remove_file(s, "answers");
    printf("PASS self-host backends: %zu SemVer queries answered alike by filcc, native and the C API\n", count);
}

/* ------------------------------------------------------------------------- */

typedef struct Digest {
    size_t length;
    const char *hex;
    const char *text; /* Null for a prefix of the pattern i * 7 + 3. */
} Digest;

/* The NIST examples and the lengths around the padding boundaries, whose
 * digests came from another implementation (GNU coreutils sha256sum). */
static const Digest DIGESTS[] = {
    { 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "" },
    { 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "abc" },
    { 56, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
      "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq" },
    { 55, "e7313d333c272e639f790978283f9eb392e843d0f29b7016828bb1daa4aac70b", nullptr },
    { 56, "4324d65f3c103567f5589c710bc08f8523f929a9272e3af36fc968e52abc6c27", nullptr },
    { 63, "81c80242132f230c3bd41b3e63bbcff16107339549214a99614ff26664625055", nullptr },
    { 64, "39e3d7b6b5d075d37d053ad89b24b41bef4f3c29760c84447cab3f3be1882241", nullptr },
    { 65, "aacca6ff74fdbb296d165a45cecfa04e5127bc008770fbbdd48006f2d2fae95e", nullptr },
    { 119, "9ce7368e4daf32341631b492e80359dc9f594b48453cd0dd5bf0b19279cc177e", nullptr },
    { 120, "7836b787757e95e58b3ca5aec90b1b004e8deba1e50e9675af9cabf1a13a04b5", nullptr },
    { 128, "d2742f1f4ac6bb7ca2b239ee18402ba8b3f9f8e652d2a72973c2b9ba11c08cf6", nullptr },
};
static constexpr size_t DIGEST_COUNT = sizeof DIGESTS / sizeof *DIGESTS;
static constexpr size_t TEXT_COUNT = 3; /* They come first. */
static constexpr size_t MILLION = 1'000'000;
static const char MILLION_HEX[] = "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0";

static void check_sha256_api(const uint8_t *data, size_t length, const char *hex) {
    uint8_t digest[32];
    char got[65];
    sc_sha256(data, length, digest);
    for (size_t i = 0; i < 32; ++i) snprintf(got + 2 * i, 3, "%02x", digest[i]);
    REQUIRE(strcmp(got, hex) == 0);
}

static void test_sha256(const Setup *s) {
    static constexpr size_t STEPS = 6; /* Chunk sizes SHA256_HARNESS tries after each first piece. */
    uint8_t pattern[128];
    for (size_t i = 0; i < sizeof pattern; ++i) pattern[i] = (uint8_t)(i * 7 + 3);
    char expected[2048];
    size_t used = 0, splits = 0;
    for (size_t i = 0; i < TEXT_COUNT; ++i) {
        const Digest *d = &DIGESTS[i];
        check_sha256_api((const uint8_t *)d->text, d->length, d->hex);
        used += (size_t)snprintf(expected + used, sizeof expected - used, "%s\n", d->hex);
    }
    used += (size_t)snprintf(expected + used, sizeof expected - used, "%s\n", MILLION_HEX);
    for (size_t i = TEXT_COUNT; i < DIGEST_COUNT; ++i) {
        const Digest *d = &DIGESTS[i];
        size_t ways = (d->length + 1) * STEPS;
        check_sha256_api(pattern, d->length, d->hex);
        used += (size_t)snprintf(expected + used, sizeof expected - used, "%zu %s %zu\n", d->length, d->hex, ways);
        REQUIRE(used < sizeof expected);
        splits += ways;
    }
    check_sha256_api(nullptr, 0, DIGESTS[0].hex);
    uint8_t *million = malloc(MILLION);
    REQUIRE(million != nullptr);
    memset(million, 'a', MILLION);
    check_sha256_api(million, MILLION, MILLION_HEX);
    free(million);

    char binary[PATH_SIZE];
    path_in(binary, s->work, "sha256");
    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-I", "src", "-o", binary,
                                               SHA256_HARNESS, nullptr });
        Blob got = command_output((const char *const[]){ binary, nullptr });
        if (strcmp(got.data, expected) != 0) fprintf(stderr, "wrong digests with %s:\n%s", backends[i], got.data);
        REQUIRE(strcmp(got.data, expected) == 0);
        free(got.data);
        Result trap = run_command_timeout((const char *const[]){ binary, "short", nullptr }, SECONDS);
        REQUIRE(trap.status == -SIGILL || trap.status == -SIGTRAP);
        free_result(trap);
        remove_file(s, "sha256");
        if (i == 0) remove_file(s, "sha256.c");
    }
    printf("PASS self-host backends: %zu SHA-256 digests and %zu streamed splits alike on filcc and native, "
           "the digests also through the C API\n", DIGEST_COUNT + 1, splits);
}

/* ------------------------------------------------------------------------- */

static void emit_library(const Setup *s, const char *source_text, const char *name) {
    char source[PATH_SIZE], unit[PATH_SIZE], object[PATH_SIZE], header[PATH_SIZE], file[64], option[PATH_SIZE + 16];
    snprintf(file, sizeof file, "%s.sc", name);
    path_in(source, s->work, file);
    write_file(source, source_text);
    snprintf(file, sizeof file, "%s.c", name);
    path_in(unit, s->work, file);
    snprintf(file, sizeof file, "%s.o", name);
    path_in(object, s->work, file);
    snprintf(file, sizeof file, "%s.h", name);
    path_in(header, s->work, file);
    snprintf(option, sizeof option, "--lib-header=%s", header);
    require_success((const char *const[]){ s->compiler, "emit-c", "--lib", option, "-o", unit, source, nullptr });
    require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-fwrapv", "-Wall", "-Wextra", "-Werror", "-Iinclude",
                                           "-Istdlib", "-c", "-o", object, unit, nullptr });
}

/* Two units with the same private names and unused statics, one with drop glue,
 * linked into a C program that reaches each through its header. */
static void test_library_link(const Setup *s) {
    emit_library(s,
                 "#include <stdint.h>\n#include <stddef.h>\n"
                 "static const uint32_t scale = 2;\n"
                 "static uint32_t helper(uint32_t x) { return x * scale; }\n"
                 "static uint32_t unused(uint32_t x) { return x; }\n"
                 "uint32_t first_at(const uint32_t[_Slice] v, size_t i) { return helper(v[i]); }\n",
                 "first");
    emit_library(s,
                 "#include <stdint.h>\n#include <stdlib.h>\n"
                 "struct Box { uint32_t *_Owned _Nullable value; };\n"
                 "static uint32_t helper(uint32_t x) { return x + 1; }\n"
                 "uint32_t second(uint32_t x) {\n"
                 "    struct Box box = {};\n"
                 "    return box.value == nullptr ? helper(x) : 0;\n"
                 "}\n",
                 "second");
    char program[PATH_SIZE], binary[PATH_SIZE], first[PATH_SIZE], second[PATH_SIZE], include[PATH_SIZE + 2];
    path_in(program, s->work, "program.c");
    path_in(binary, s->work, "program");
    path_in(first, s->work, "first.o");
    path_in(second, s->work, "second.o");
    snprintf(include, sizeof include, "-I%s", s->work);
    write_file(program,
               "#include \"first.h\"\n"
               "uint32_t second(uint32_t x);\n"
               "int main(int argc, char **argv) {\n"
               "    (void)argv;\n"
               "    static const uint32_t values[8] = { 1, 2, 3 };\n"
               "    const sc_slice_c_uint32_t slice = { .ptr = values, .len = 3 };\n"
               "    if (argc > 1) return (int)first_at(slice, 3);\n"
               "    return first_at(slice, 2) == 6 && second(4) == 5 ? 0 : 1;\n"
               "}\n");
    require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib",
                                           include, "-o", binary, program, first, second, nullptr });
    require_success((const char *const[]){ binary, nullptr });
    /* The slice ends inside the array, so only the emitted check can stop this. */
    Result trap = run_command_timeout((const char *const[]){ binary, "x", nullptr }, SECONDS);
    REQUIRE(trap.status == -SIGILL || trap.status == -SIGTRAP);
    free_result(trap);

    static const char *const files[] = { "first.sc", "first.c", "first.o", "first.h", "second.sc", "second.c", "second.o",
                                         "second.h", "program.c", "program" };
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) remove_file(s, files[i]);
    puts("PASS self-host library units: strict object builds, two linked units, retained bounds trap");
}

typedef struct Rejection {
    const char *code;
    const char *source;
} Rejection;

static const Rejection REJECTIONS[] = {
    { "SC0016", "int main(void) { return 0; }\n" },
    { "SC0241", "int f(void) { __unsafe { return 1; } }\n" },
    { "SC0226", "int foreign(int x);\nint f(void) { return foreign(1); }\n" },
    { "SC0226", "[[sc::filc_extern]] int foreign(int x);\nint f(void) { return foreign(1); }\n" },
    { "SC0205", "int f(int n, ...) { return n; }\n" },
    { "SC0601", "int f(void) { int a[4] = {}; return a[4]; }\n" },
    { "SC0302", "void eat(int *_Owned p) {}\n"
                "void f(int *_Owned p) { eat(p); eat(p); }\n" },
    { "SC0401", "int f(void) {\n    int x = 1;\n    const int *p = &x;\n    int *q = &x;\n    *q = 2;\n    return *p;\n}\n" },
    { "SC0501", "int f(const int *_Nullable p) { return *p; }\n" },
};

static void test_rejections(const Setup *s) {
    char source[PATH_SIZE], unit[PATH_SIZE], header[PATH_SIZE], option[PATH_SIZE + 16];
    path_in(source, s->work, "reject.sc");
    path_in(unit, s->work, "reject.c");
    path_in(header, s->work, "reject.h");
    snprintf(option, sizeof option, "--lib-header=%s", header);
    const char *const stages[] = { s->stage0, s->compiler };
    static constexpr size_t COUNT = sizeof REJECTIONS / sizeof *REJECTIONS;
    for (size_t i = 0; i < COUNT; ++i) {
        write_file(source, REJECTIONS[i].source);
        for (size_t k = 0; k < 2; ++k) {
            Result r = run_command_timeout((const char *const[]){ stages[k], "emit-c", "--lib", option, "-o", unit, source,
                                                                  nullptr }, SECONDS);
            char code[32];
            snprintf(code, sizeof code, "error[%s]", REJECTIONS[i].code);
            if (strstr(r.err.data, code) == nullptr) fprintf(stderr, "expected %s:\n%s", code, r.err.data);
            REQUIRE(r.status == 1 && strstr(r.err.data, code) != nullptr);
            REQUIRE(access(unit, F_OK) != 0 && access(header, F_OK) != 0);
            free_result(r);
        }
    }

    /* Stage 0 has no other mode, and the option belongs to emit-c alone. */
    write_file(source, "int main(void) { return 0; }\n");
    const char *const usage[][6] = {
        { s->stage0, "build", source, nullptr },
        { s->stage0, "check", source, nullptr },
        { s->stage0, "emit-c", source, nullptr },
        { s->compiler, "check", "--lib", source, nullptr },
        { s->compiler, "emit-c", option, source, nullptr },
    };
    for (size_t i = 0; i < sizeof usage / sizeof *usage; ++i) {
        Result r = run_command_timeout(usage[i], SECONDS);
        REQUIRE(r.status == 2 && r.out.size == 0 && r.err.size > 0);
        free_result(r);
    }
    /* Without --lib a program with main is still emitted. */
    require_success((const char *const[]){ s->compiler, "emit-c", "-o", unit, source, nullptr });
    remove_file(s, "reject.sc");
    remove_file(s, "reject.c");
    printf("PASS self-host safety: %zu unsafe units rejected by both stages in library mode\n", COUNT);
}

/* ------------------------------------------------------------------------- */

/* What BYTE_LITERALS prints: each value's length, then its bytes. */
static const char BYTE_LITERAL_ANSWERS[] =
    "0\n3 97 98 99\n5 10 9 13 34 92\n3 97 0 98\n3 0 127 255\n6 108 105 110 101 49 10\n6 7 8 12 11 63 39\n"
    "0\n3 97 98 99\n3 97 0 98\n"
    "3 111 110 101\n3 116 119 111\n2 113 114\n"
    "3 50 51 52\n0\n3 121 101 115\n4 116 101 120 116\n2 1 2\n"
    "4 97 117 116 111\n2 101 108\n3 0\n97\n1\n"
    "1 5 2 100\n3 0 97\n";

static const Rejection BYTE_LITERAL_REJECTIONS[] = {
    /* A literal never becomes a mutable or owned slice. */
    { "SC0214", "void f(void) { uint8_t[_Slice] s = \"abc\"; }\n" },
    { "SC0214", "void f(uint8_t[_Slice] s) { s = \"abc\"; }\n" },
    { "SC0214", "void g(uint8_t[_Slice] s) {}\nvoid f(void) { g(\"abc\"); }\n" },
    { "SC0214", "uint8_t[_Slice] f(void) { return \"abc\"; }\n" },
    { "SC0214", "struct S { uint8_t[_Slice] s; };\nvoid f(void) { struct S v = { .s = \"abc\" }; }\n" },
    { "SC0214", "void f(void) { uint8_t[_Slice] s = sc_bytes(\"abc\"); }\n" },
    { "SC0214", "void f(void) { const uint8_t[_Slice] _Owned s = \"abc\"; }\n" },
    { "SC0214", "void f(const char[_Slice] s) { s = \"abc\"; }\n" },
    /* Nor through a conditional, whose result is read-only if either arm is. */
    { "SC0214", "void f(bool c, uint8_t[_Slice] m) { uint8_t[_Slice] s = c ? m : \"abc\"; }\n" },
    { "SC0214", "void f(bool c, uint8_t[_Slice] m, const uint8_t[_Slice] r) { uint8_t[_Slice] s = c ? m : r; }\n" },
    { "SC0214", "void f(bool c, const uint8_t[_Slice] r) { const uint8_t[_Slice] s = c ? r : 5; }\n" },
    { "SC0229", "void f(void) { const uint8_t[_Slice] s = \"abc\"; s[0] = 1; }\n" },
    { "SC0229", "void f(void) { sc_bytes(\"abc\")[0] = 1; }\n" },
    { "SC0229", "void f(void) { const uint8_t[_Slice] *p = &sc_bytes(\"abc\"); }\n" },
    { "SC0225", "void f(const char *p) { const uint8_t[_Slice] s = sc_bytes(p); }\n" },
    { "SC0225", "void f(void) { const uint8_t[_Slice] s = sc_bytes(\"a\", \"b\"); }\n" },
    /* Escapes this compiler does not decode as C would, and static storage. */
    { "SC0214", "void f(void) { const uint8_t[_Slice] s = \"\\101\"; }\n" },
    { "SC0214", "void f(void) { const uint8_t[_Slice] s = \"\\x123\"; }\n" },
    { "SC0214", "static const uint8_t[_Slice] s = \"abc\";\n" },
    { "SC0214", "void f(void) { static const uint8_t[_Slice] s = \"abc\"; }\n" },
    /* Only the literal is static: the other arm still points into the frame. */
    { "SC0402", "const uint8_t[_Slice] f(bool c) { uint8_t b[2] = { 1, 2 }; return c ? \"abc\" : b[0..2]; }\n" },
};

static void test_byte_literals(const Setup *s) {
    char binary[PATH_SIZE], source[PATH_SIZE], unit[PATH_SIZE];
    path_in(binary, s->work, "literals");
    path_in(source, s->work, "reject.sc");
    path_in(unit, s->work, "reject.out");
    static const char *const backends[] = { "--backend=filcc", "--backend=native" };
    static constexpr size_t TRAPS = 4;
    static constexpr size_t REJECTED = sizeof BYTE_LITERAL_REJECTIONS / sizeof *BYTE_LITERAL_REJECTIONS;
    for (size_t i = 0; i < 2; ++i) {
        require_success((const char *const[]){ s->compiler, "build", "--no-review", backends[i], "-o", binary,
                                               BYTE_LITERALS, nullptr });
        Blob got = command_output((const char *const[]){ binary, nullptr });
        if (strcmp(got.data, BYTE_LITERAL_ANSWERS) != 0) fprintf(stderr, "wrong bytes with %s:\n%s", backends[i], got.data);
        REQUIRE(strcmp(got.data, BYTE_LITERAL_ANSWERS) == 0);
        free(got.data);
        for (size_t count = 1; count <= TRAPS; ++count) {
            const char *argv[TRAPS + 2] = { binary };
            for (size_t a = 1; a <= count; ++a) argv[a] = "x";
            Result trap = run_command_timeout(argv, SECONDS);
            REQUIRE(trap.status == -SIGILL || trap.status == -SIGTRAP);
            free_result(trap);
        }
        remove_file(s, "literals");
        if (i == 0) remove_file(s, "literals.c");
    }

    for (size_t i = 0; i < REJECTED; ++i) {
        const Rejection *c = &BYTE_LITERAL_REJECTIONS[i];
        char text[512], code[32];
        int n = snprintf(text, sizeof text, "#include <stddef.h>\n#include <stdint.h>\n%s", c->source);
        REQUIRE(n > 0 && (size_t)n < sizeof text);
        write_file(source, text);
        snprintf(code, sizeof code, "error[%s]", c->code);
        const char *const modes[][7] = {
            { s->stage0, "emit-c", "--lib", "-o", unit, source, nullptr },
            { s->compiler, "emit-c", "--lib", "-o", unit, source, nullptr },
            { s->compiler, "build", backends[0], "-o", unit, source, nullptr },
            { s->compiler, "build", backends[1], "-o", unit, source, nullptr },
        };
        for (size_t m = 0; m < sizeof modes / sizeof *modes; ++m) {
            Result r = run_command_timeout(modes[m], SECONDS);
            if (r.status != 1 || strstr(r.err.data, code) == nullptr) {
                fprintf(stderr, "expected %s for:\n%s%s", code, c->source, r.err.data);
            }
            REQUIRE(r.status == 1 && strstr(r.err.data, code) != nullptr && access(unit, F_OK) != 0);
            free_result(r);
        }
    }
    remove_file(s, "reject.sc");
    printf("PASS byte-string literals: exact bytes and %zu traps alike on both backends, %zu misuses rejected\n", TRAPS, REJECTED);
}

/* Two units that hold the same literals, linked into one C program. */
static void test_byte_literal_library(const Setup *s) {
    emit_library(s,
                 "#include <stddef.h>\n#include <stdint.h>\n"
                 "struct Named { const uint8_t[_Slice] name; uint32_t id; };\n"
                 "const uint8_t[_Slice] word(uint32_t n) { return n == 0 ? \"\" : n == 1 ? \"abc\" : \"a\\0b\"; }\n"
                 "struct Named named(void) { struct Named v = { .name = \"\\x00\\x7f\\xff\", .id = 7 }; return v; }\n",
                 "words");
    emit_library(s,
                 "#include <stddef.h>\n#include <stdint.h>\n"
                 "uint8_t letter(size_t i) { const uint8_t[_Slice] s = \"abc\"; return s[i]; }\n"
                 "size_t empty(void) { return sc_bytes(\"\").len; }\n",
                 "letters");
    /* Both stages must agree on the new arrays too. */
    char source[PATH_SIZE], unit[PATH_SIZE], again[PATH_SIZE];
    path_in(source, s->work, "words.sc");
    path_in(unit, s->work, "words.c");
    path_in(again, s->work, "words0.c");
    require_success((const char *const[]){ s->stage0, "emit-c", "--lib", "-o", again, source, nullptr });
    Blob one = read_file(unit), zero = read_file(again);
    REQUIRE(one.size == zero.size && memcmp(one.data, zero.data, one.size) == 0);
    REQUIRE(strstr(one.data, "static const uint8_t _sc_bytes_0[1] = { 0 };") != nullptr);
    free(one.data);
    free(zero.data);

    char program[PATH_SIZE], binary[PATH_SIZE], words[PATH_SIZE], letters[PATH_SIZE], include[PATH_SIZE + 2];
    path_in(program, s->work, "program.c");
    path_in(binary, s->work, "program");
    path_in(words, s->work, "words.o");
    path_in(letters, s->work, "letters.o");
    snprintf(include, sizeof include, "-I%s", s->work);
    write_file(program,
               "#include \"words.h\"\n"
               "#include <string.h>\n"
               "uint8_t letter(size_t i);\n"
               "size_t empty(void);\n"
               "int main(int argc, char **argv) {\n"
               "    (void)argv;\n"
               "    if (argc > 1) return letter(3);\n"
               "    sc_slice_c_uint8_t none = word(0), abc = word(1), nul = word(2);\n"
               "    struct Named v = named();\n"
               "    if (none.len != 0 || none.ptr == nullptr || empty() != 0) return 1;\n"
               "    if (abc.len != 3 || memcmp(abc.ptr, \"abc\", 3) != 0) return 2;\n"
               "    if (nul.len != 3 || memcmp(nul.ptr, \"a\\0b\", 3) != 0) return 3;\n"
               "    if (v.name.len != 3 || memcmp(v.name.ptr, \"\\x00\\x7f\\xff\", 3) != 0 || v.id != 7) return 4;\n"
               "    return letter(2) == 'c' && word(1).ptr == abc.ptr ? 0 : 5;\n"
               "}\n");
    require_success((const char *const[]){ FILCC, "-std=c23", "-O2", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib",
                                           include, "-o", binary, program, words, letters, nullptr });
    require_success((const char *const[]){ binary, nullptr });
    Result trap = run_command_timeout((const char *const[]){ binary, "x", nullptr }, SECONDS);
    REQUIRE(trap.status == -SIGILL || trap.status == -SIGTRAP);
    free_result(trap);

    static const char *const files[] = { "words.sc", "words.c", "words0.c", "words.o", "words.h", "letters.sc", "letters.c",
                                         "letters.o", "letters.h", "program.c", "program" };
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) remove_file(s, files[i]);
    puts("PASS byte-string library units: static literals returned to C, two linked units, both stages alike");
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    const char *slash = strrchr(argv[1], '/');
    REQUIRE(slash != nullptr);
    char build[PATH_SIZE];
    int n = snprintf(build, sizeof build, "%.*s", (int)(slash - argv[1]), argv[1]);
    REQUIRE(n > 0 && (size_t)n < sizeof build);

    Setup s = { .compiler = argv[1] };
    path_in(s.stage0, build, "safec23-stage0");
    path_in(s.generated, build, "selfhost");
    path_in(s.work, build, "selfhost-wf.XXXXXX");
    REQUIRE(mkdtemp(s.work) != nullptr);

    for (size_t i = 0; i < sizeof MODULES / sizeof *MODULES; ++i) test_fixed_point(&s, &MODULES[i]);
    test_semver(&s);
    test_sha256(&s);
    test_library_link(&s);
    test_rejections(&s);
    test_byte_literals(&s);
    test_byte_literal_library(&s);
    REQUIRE(rmdir(s.work) == 0);
    puts("PASS [selfhost_wf_test] stage 0/1 byte fixed point, dual-backend SemVer and SHA-256 parity, emit-c --lib linking & safety gates");
    return 0;
}

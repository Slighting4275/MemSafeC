#define _POSIX_C_SOURCE 200809L

#include "arena.h"
#include "test_process.h"

#include <signal.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

static void check_arena(const char *self) {
    ScRtArena arena = sc_rt_arena_new(32);
    uint8_t *first = sc_rt_arena_alloc(&arena, 3, 1);
    REQUIRE(first[0] == 0 && first[2] == 0);
    first[2] = 53;
    const ScRtArenaChunk *head = arena.head;
    uint64_t *ordinary = sc_rt_arena_alloc(&arena, sizeof *ordinary, alignof(uint64_t));
    REQUIRE(arena.head == head && (uintptr_t)ordinary % alignof(uint64_t) == 0 && *ordinary == 0);
    uint8_t *aligned = sc_rt_arena_alloc(&arena, 4097, 64);
    REQUIRE((uintptr_t)aligned % 64 == 0 && aligned[0] == 0 && aligned[4096] == 0);
    uint8_t *reuse = sc_rt_arena_alloc(&arena, 1, 32);
    REQUIRE((uintptr_t)reuse % 32 == 0 && reuse[0] == 0);
    reuse[0] = 71;
    REQUIRE(first[2] == 53 && aligned[4096] == 0);
    sc_rt_arena_free(&arena);
    REQUIRE(arena.head == nullptr);
    uint8_t *fresh = sc_rt_arena_alloc(&arena, 1, 64);
    REQUIRE((uintptr_t)fresh % 64 == 0 && fresh[0] == 0);
    sc_rt_arena_free(&arena);
    Result invalid = run_command_timeout((const char *const[]){ self, "--overflow", nullptr }, 5);
    /* Both Fil-C libc variants report abort with SIGTRAP. Their diagnostic
       headers differ in the spelling of abort. */
    const bool reported_abort =
        strstr(invalid.err.data, "filc user error: abort(3) called.\n") == invalid.err.data ||
        strstr(invalid.err.data, "filc user error: abort() called\n") == invalid.err.data;
    if (invalid.status != target_trap_status(TEST_RUN_FILC) || !reported_abort) {
        fprintf(stderr, "arena overflow exited with status %d\n%s", invalid.status, invalid.err.data);
    }
    REQUIRE(invalid.status == target_trap_status(TEST_RUN_FILC));
    REQUIRE(reported_abort);
    free_result(invalid);
    puts("PASS MSC-015/024 C arena alignment, zeroing, growth, reuse, and oversized allocation failure");
}

static void write_fixture(const char *path, const char *text) {
    FILE *out = fopen(path, "w");
    REQUIRE(out != nullptr && fputs(text, out) >= 0 && fclose(out) == 0);
}

static void reject(const char *compiler, const char *path, const char *diagnostic) {
    Result result = run_command_timeout((const char *const[]){ compiler, "check", path, nullptr }, 15);
    if (result.status != 1 || strstr(result.err.data, diagnostic) == nullptr) {
        fprintf(stderr, "%s expected %s, got %d\n%s", path, diagnostic, result.status, result.err.data);
        exit(EXIT_FAILURE);
    }
    free_result(result);
}

static void check_threads(const char *compiler, const char *path) {
    const char *const cases[] = {
        "return value ? 0 : 1;", "return 1 ? value : 0;", "return 0 ? 0 : value;",
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char source[256];
        snprintf(source, sizeof source,
                 "[[sc::guarded_by(lock)]] static int value = 7; int main(void) { %s }\n", cases[i]);
        write_fixture(path, source);
        reject(compiler, path, "error[SC0703]");
    }
    FILE *out = fopen(path, "w");
    REQUIRE(out != nullptr);
    for (size_t i = 0; i < 65; ++i) {
        fprintf(out, "[[sc::guarded_by(lock)]] static int guarded%zu = 0;\n", i);
    }
    REQUIRE(fputs("int main(void) { return guarded64; }\n", out) >= 0 && fclose(out) == 0);
    reject(compiler, path, "error[SC0703]");

    write_fixture(path, "[[sc::guarded_by(lock)]] static int value = 7;\n"
                        "int main(void) { return sizeof(value) == sizeof(int) ? 0 : 1; }\n");
    Blob checked = command_output((const char *const[]){ compiler, "check", path, nullptr });
    free(checked.data);
    write_fixture(path, "[[sc::guarded_by(lock)]] static int value = 7;\n"
                        "int main(void) { int value = 2; return value ? 0 : 1; }\n");
    checked = command_output((const char *const[]){ compiler, "check", path, nullptr });
    free(checked.data);
    puts("PASS MSC-020/021 three conditional positions, 65th guarded declaration, sizeof, and local shadow");
}

static void check_restrict(const char *compiler, const char *path, const char *generated) {
    write_fixture(path, "[[sc::cell]] struct Cell { int v; };\n"
                        "struct Wrapper { struct Cell nested[2]; };\n"
                        "struct Plain { int v; };\n"
                        "int read_cell(struct Wrapper *p) { return p->nested[0u].v; }\n"
                        "int read_plain(struct Plain *p) { return p->v; }\n");
    Blob emitted = command_output((const char *const[]){ compiler, "emit-c", "-o", generated, path, nullptr });
    free(emitted.data);
    FILE *file = fopen(generated, "r");
    REQUIRE(file != nullptr);
    char *line = nullptr;
    size_t capacity = 0, cell = 0, plain = 0;
    while (getline(&line, &capacity, file) >= 0) {
        if (strstr(line, "read_cell(") != nullptr) {
            ++cell;
            REQUIRE(strstr(line, "restrict") == nullptr);
        }
        if (strstr(line, "read_plain(") != nullptr) {
            ++plain;
            REQUIRE(strstr(line, "restrict") != nullptr);
        }
    }
    REQUIRE(cell != 0 && plain != 0 && feof(file) && fclose(file) == 0);
    free(line);
    write_fixture(path, "[[sc::cell]] struct Cell { int v; };\n"
                        "struct Wrapper { struct Cell nested[2]; };\n"
                        "static const struct Wrapper shared = {};\n"
                        "int main(void) { return 0; }\n");
    reject(compiler, path, "error[SC0702]");
    puts("PASS MSC-017/019 nested Cell blocks restrict and Sync, with an ordinary restrict control");
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    if (strcmp(argv[1], "--overflow") == 0) {
        ScRtArena arena = sc_rt_arena_new(32);
        return sc_rt_arena_alloc(&arena, SIZE_MAX, 64) == nullptr;
    }
    char tmp[] = "build/coverage.XXXXXX";
    REQUIRE(mkdtemp(tmp) != nullptr);
    char path[128], generated[128];
    snprintf(path, sizeof path, "%s/probe.sc", tmp);
    snprintf(generated, sizeof generated, "%s/probe.c", tmp);
    check_arena(argv[0]);
    check_threads(argv[1], path);
    check_restrict(argv[1], path, generated);
}

#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

static void build(const char *compiler, const char *backend, const char *output, const char *source,
                  const char *option) {
    const char *const argv[] = { compiler, "build", backend, "-o", output, source, option, nullptr };
    Result result = run_command_timeout(argv, 30);
    if (result.status != 0) fprintf(stderr, "%s%s", result.out.data, result.err.data);
    REQUIRE(result.status == 0);
    free_result(result);
}

static void read_contract(const char *compiler, const char *source, const char *output, const char *dir) {
    static const char format[] =
        "#include <stdint.h>\n"
        "int main(int argc, char **argv) {\n"
        "    if (argc != 2) return 1;\n"
        "    int fd = sc_open_read(argv[1u]); if (fd < 0) return 2;\n"
        "    uint8_t bytes[5] = {65, 66, 67, 68, 69}; uint8_t[_Slice] view = bytes[1u..4u];\n"
        "    int64_t n = sc_read_fd(fd, &view[0u], 0u); if (n != 0 || bytes[1u] != 66u) return 3;\n"
        "%s"
        "    n = sc_read_fd(fd, &view[0u], 3u);\n"
        "    if (n != 2 || bytes[0u] != 65u || bytes[3u] != 68u || bytes[4u] != 69u) return 4;\n"
        "%s"
        "    if (sc_write_stdout(&view[0u], 2u) != 2) return 5;\n"
        "    n = sc_read_fd(fd, &view[0u], 1u); if (n != 0 || view[0u] != 79u) return 6;\n"
        "    if (sc_close_fd(fd) != 0) return 7;\n"
        "    return sc_read_fd(-1, &view[0u], 1u) < 0 && view[0u] == 79u ? 0 : 8;\n"
        "}\n";
    char program[2048];
    /* The original subject reuses an exclusive view after inspecting
     * the backing array. Keep that program as a diagnostic control. */
    int size = snprintf(program, sizeof program, format, "", "");
    REQUIRE(size > 0 && (size_t)size < sizeof program);
    write_file(source, program);
    Result stale = run_command((const char *[]){ compiler, "check", source, nullptr });
    REQUIRE(stale.status == 1 && strstr(stale.err.data, "error[SC0401]"));
    free_result(stale);
    const char renew[] = "    view = bytes[1u..4u];\n";
    size = snprintf(program, sizeof program, format, renew, renew);
    REQUIRE(size > 0 && (size_t)size < sizeof program);
    char input[160];
    snprintf(input, sizeof input, "%s/input", dir);
    write_file(input, "OK");
    write_file(source, program);
    const char *opts[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < sizeof opts / sizeof opts[0]; ++i) {
        build(compiler, opts[i], output, source, nullptr);
        Result run = run_command_timeout((const char *const[]){ output, input, nullptr }, 15);
        if (run.status != 0) fprintf(stderr, "short read %s exit %d: %s", opts[i], run.status, run.err.data);
        REQUIRE(run.status == 0 && run.out.size == 2 && memcmp(run.out.data, "OK", 2) == 0 && run.err.size == 0);
        free_result(run);
    }
    puts("PASS MSC-023/024 zero read, short read, EOF, invalid descriptor and unchanged buffer tail");
}

static void mapping_failure(const char *compiler, const char *source, const char *output) {
    static const char program[] =
        "#include <stdint.h>\n"
        "struct Large { uint8_t bytes[67108864]; };\n"
        "int main(void) {\n"
        "    sc_write_stdout(\"before\\n\", 7u);\n"
        "    arena A { sc_write_stdout(\"open\\n\", 5u);\n"
        "        struct Large *p = arena_alloc(A, struct Large); p->bytes[0u] = 42u;\n"
        "        return p->bytes[0u] == 42u ? 0 : 9; }\n"
        "}\n";
    write_file(source, program);
    build(compiler, "--backend=native", output, source, "--static-syscall");
    const char *const command[] = { output, nullptr };
    Result normal = run_command_timeout(command, 10);
    REQUIRE(normal.status == 0 && strcmp(normal.out.data, "before\nopen\n") == 0 && normal.err.size == 0);
    free_result(normal);
    /* Apply RLIMIT_AS in the system launcher so Fil-C can finish its
       exec preparation before the limit takes effect. */
    const char *const constrained[] = { "prlimit", "--as=33554432:33554432", "--", output, nullptr };
    Result limited = run_command_timeout(constrained, 10);
    if (limited.status != -SIGILL || strcmp(limited.out.data, "before\nopen\n") != 0 || limited.err.size != 0) {
        fprintf(stderr, "limited allocation returned %d\nstdout: %sstderr: %s",
                limited.status, limited.out.data, limited.err.data);
    }
    REQUIRE(limited.status == -SIGILL && strcmp(limited.out.data, "before\nopen\n") == 0 && limited.err.size == 0);
    free_result(limited);
    /* Linux also applies RLIMIT_DATA to writable anonymous mappings. The
       static probe can start with this limit, but its initial arena cannot. */
    const char *const no_data[] = { "prlimit", "--data=0:0", "--", output, nullptr };
    Result entry = run_command_timeout(no_data, 10);
    REQUIRE(entry.status == -SIGILL && strcmp(entry.out.data, "before\n") == 0 && entry.err.size == 0);
    free_result(entry);
    puts("PASS MSC-024 native initial mapping and growth fail with the defined trap before storage is handed out");
}

static void reject_explicit_alignment(const char *compiler, const char *source) {
    const char *samples[] = {
        "alignas(32) struct Big { long word; }; int main(void) { return 0; }",
        "int main(void) { _Alignas(16) int value = 1; return value; }",
    };
    for (size_t i = 0; i < sizeof samples / sizeof samples[0]; ++i) {
        write_file(source, samples[i]);
        Result check = run_command_timeout((const char *const[]){ compiler, "check", source, nullptr }, 10);
        REQUIRE(check.status == 1 && strstr(check.err.data, "SC0112") != nullptr &&
                strstr(check.err.data, "explicit object alignment is not supported") != nullptr);
        free_result(check);
    }
    puts("PASS MSC-015 unsupported explicit alignment rejected in file and block scope");
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    char dir[] = "build/runtime-contracts.XXXXXX", source[160], output[160];
    REQUIRE(mkdtemp(dir) != nullptr);
    snprintf(source, sizeof source, "%s/input.sc", dir);
    snprintf(output, sizeof output, "%s/image", dir);
    read_contract(argv[1], source, output, dir);
    mapping_failure(argv[1], source, output);
    reject_explicit_alignment(argv[1], source);
}

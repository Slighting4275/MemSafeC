#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

static void write_file(const char *path, const char *data) {
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr && fputs(data, file) >= 0 && fclose(file) == 0);
}

static void build(const char *compiler, const char *backend, const char *output, const char *source,
                  const char *option) {
    const char *const argv[] = { compiler, "build", backend, "-o", output, source, option, nullptr };
    Result result = run_command_timeout(argv, 30);
    if (result.status != 0) fprintf(stderr, "%s%s", result.out.data, result.err.data);
    REQUIRE(result.status == 0);
    free_result(result);
}

static void read_contract(const char *compiler, const char *source, const char *output, const char *dir) {
    static const char program[] =
        "#include <stdint.h>\n"
        "int main(int argc, char **argv) {\n"
        "    if (argc != 2) return 1;\n"
        "    int fd = sc_open_read(argv[1u]); if (fd < 0) return 2;\n"
        "    uint8_t bytes[5] = {65, 66, 67, 68, 69}; uint8_t[_Slice] view = bytes[1u..4u];\n"
        "    int64_t n = sc_read_fd(fd, &view[0u], 0u); if (n != 0 || bytes[1u] != 66u) return 3;\n"
        "    n = sc_read_fd(fd, &view[0u], 3u);\n"
        "    if (n != 2 || bytes[0u] != 65u || bytes[3u] != 68u || bytes[4u] != 69u) return 4;\n"
        "    if (sc_write_stdout(&view[0u], 2u) != 2) return 5;\n"
        "    n = sc_read_fd(fd, &view[0u], 1u); if (n != 0 || view[0u] != 79u) return 6;\n"
        "    if (sc_close_fd(fd) != 0) return 7;\n"
        "    return sc_read_fd(-1, &view[0u], 1u) < 0 && view[0u] == 79u ? 0 : 8;\n"
        "}\n";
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
        "    arena A { struct Large *p = arena_alloc(A, struct Large); p->bytes[0u] = 42u;\n"
        "        return p->bytes[0u] == 42u ? 0 : 9; }\n"
        "}\n";
    write_file(source, program);
    build(compiler, "--backend=native", output, source, "--static-syscall");
    const char *const command[] = { output, nullptr };
    Result normal = run_command_timeout(command, 10);
    REQUIRE(normal.status == 0 && strcmp(normal.out.data, "before\n") == 0 && normal.err.size == 0);
    free_result(normal);
    /* Apply RLIMIT_AS in the system launcher so Fil-C can finish its
       exec preparation before the limit takes effect. */
    const char *const constrained[] = { "prlimit", "--as=33554432:33554432", "--", output, nullptr };
    Result limited = run_command_timeout(constrained, 10);
    if (limited.status != -SIGILL || strcmp(limited.out.data, "before\n") != 0 || limited.err.size != 0) {
        fprintf(stderr, "limited allocation returned %d\nstdout: %sstderr: %s",
                limited.status, limited.out.data, limited.err.data);
    }
    REQUIRE(limited.status == -SIGILL && strcmp(limited.out.data, "before\n") == 0 && limited.err.size == 0);
    free_result(limited);
    puts("PASS MSC-024 native mapping failure traps before the access under a 32 MiB address-space limit");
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
}

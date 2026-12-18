#define _POSIX_C_SOURCE 200809L

#include "filcc_workflows.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

const char *compiler;
static char *const *workflow_argv;
const char *const backend_names[BACKEND_COUNT] = {
    "backend-a", "native-x64", "native-avx2", "native-a64", "native-win64", "filc",
};

void add_arg(Args *args, const char *item) {
    REQUIRE(item != nullptr && args->count + 1 < sizeof args->items / sizeof args->items[0]);
    args->items[args->count++] = item;
    args->items[args->count] = nullptr;
}

void append_args(Args *args, const char *const items[]) {
    if (items != nullptr) for (size_t i = 0; items[i] != nullptr; ++i) add_arg(args, items[i]);
}

void path_format(Path out, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int size = vsnprintf(out, sizeof(Path), format, args);
    va_end(args);
    REQUIRE(size >= 0 && (size_t)size < sizeof(Path));
}

void make_dir(const char *path) {
    REQUIRE(mkdir(path, 0755) == 0 || errno == EEXIST);
}

void work_dir(Path out, const char *parent, const char *prefix) {
    make_dir(parent);
    path_format(out, "%s/%s.XXXXXX", parent, prefix);
    REQUIRE(mkdtemp(out) != nullptr);
}

void put_blob(const char *path, Blob blob) {
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr && fwrite(blob.data, 1, blob.size, file) == blob.size && fclose(file) == 0);
}

bool blob_equal(Blob a, Blob b) {
    return a.size == b.size && (a.size == 0 || memcmp(a.data, b.data, a.size) == 0);
}

bool tool_available(const char *name) {
    if (strchr(name, '/') != nullptr) return access(name, X_OK) == 0;
    const char *path = getenv("PATH");
    if (path == nullptr) return false;
    do {
        size_t n = strcspn(path, ":");
        Path candidate;
        if (n == 0) path_format(candidate, "./%s", name);
        else path_format(candidate, "%.*s/%s", (int)n, path, name);
        if (access(candidate, X_OK) == 0) return true;
        path += n;
    } while (*path++ == ':');
    return false;
}

bool native_avx2(void) {
#if defined(__x86_64__)
    FILE *file = fopen("/proc/cpuinfo", "r");
    if (file == nullptr) return false;
    char *line = nullptr;
    size_t cap = 0;
    bool seen = false, available = true;
    while (getline(&line, &cap, file) >= 0) {
        if (strncmp(line, "flags", 5) != 0) continue;
        seen = true;
        available &= strstr(line, " avx2 ") != nullptr;
    }
    free(line);
    REQUIRE(fclose(file) == 0);
    return seen && available;
#else
    return false;
#endif
}

bool backend_available(TestBackend backend) {
    return backend != BACKEND_AVX2 || native_avx2() || tool_available("qemu-x86_64");
}

static void print_replay_argument(const char *argument) {
    fputs(" '", stderr);
    for (const char *p = argument; *p != '\0'; ++p) {
        if (*p == '\'') fputs("'\\''", stderr);
        else fputc(*p, stderr);
    }
    fputc('\'', stderr);
}

void print_replay_command(const char *const argv[]) {
    fputs("Replay:", stderr);
    for (size_t i = 0; argv[i] != nullptr; ++i) print_replay_argument(argv[i]);
    fputc('\n', stderr);
}

static void replay_failed_workflow(void) {
    if (workflow_argv == nullptr) return;
    fputs("Replay:", stderr);
    for (size_t i = 0; workflow_argv[i] != nullptr; ++i) print_replay_argument(workflow_argv[i]);
    fputc('\n', stderr);
}

void require_result(const char *label, Result result, int status, const char *out, const char *err) {
    bool status_ok = result.status == status;
    bool stdout_ok = out == nullptr || blob_equal(result.out, (Blob){ (char *)out, strlen(out) });
    bool stderr_ok = err == nullptr ? result.err.size == 0 : strstr(result.err.data, err) != nullptr;
    if (!status_ok || !stdout_ok || !stderr_ok) {
        fprintf(stderr, "FAIL %s\n", label);
        if (!status_ok) fprintf(stderr, "  Exit status mismatch: expected %d, got %d\n", status, result.status);
        if (!stdout_ok) {
            fprintf(stderr, "  Stdout mismatch: expected %zu bytes, got %zu\n", strlen(out), result.out.size);
            fprintf(stderr, "  Expected stdout: <%s>\n", out);
        }
        if (!stderr_ok) {
            if (err == nullptr) fprintf(stderr, "  Unexpected stderr: expected empty, got %zu bytes\n", result.err.size);
            else fprintf(stderr, "  Stderr mismatch: expected it to contain <%s>\n", err);
        }
        if (result.out.size != 0) fprintf(stderr, "  Actual stdout: <%s>\n", result.out.data);
        if (result.err.size != 0) fprintf(stderr, "  Actual stderr: <%s>\n", result.err.data);
        free_result(result);
        exit(1);
    }
    free_result(result);
}

void command_ok(const char *const args[]) {
    Result result = run_command(args);
    if (result.status != 0) {
        for (size_t i = 0; args[i] != nullptr; ++i) fprintf(stderr, "%s ", args[i]);
        fprintf(stderr, "\nexit %d\n%s%s", result.status, result.out.data, result.err.data);
        exit(1);
    }
    if (result.out.size != 0) fwrite(result.out.data, 1, result.out.size, stdout);
    if (result.err.size != 0) fwrite(result.err.data, 1, result.err.size, stderr);
    free_result(result);
}

void build_test(TestBackend backend, const char *output, const char *const sources[],
                const char *const options[]) {
    static const char *const targets[BACKEND_COUNT] = {
        nullptr, "--target=x86_64-linux-gnu", "--target=x86_64-linux-gnu",
        "--target=aarch64-linux-gnu", "--target=x86_64-windows-msvc", nullptr,
    };
    Args args = {};
    add_arg(&args, compiler);
    add_arg(&args, backend == BACKEND_CC ? "emit-c" : backend == BACKEND_FILC ? "verify-filc" : "build");
    if (targets[backend] != nullptr) {
        add_arg(&args, "--backend=native");
        add_arg(&args, targets[backend]);
        if (backend == BACKEND_AVX2) add_arg(&args, "--cpu-features=avx2");
    }
    append_args(&args, options);
    add_arg(&args, "-o");
    Path emitted;
    if (backend == BACKEND_CC) path_format(emitted, "%s.c", output);
    add_arg(&args, backend == BACKEND_CC ? emitted : output);
    append_args(&args, sources);
    command_ok(args.items);
    if (backend == BACKEND_CC) command_ok((const char *const[]){
        "/opt/fil/bin/filcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Wno-unused-function", "-Werror",
        "-Iinclude", "-Istdlib", "-o", output, emitted, nullptr,
    });
}

static TestRunner test_runner(TestBackend backend) {
    if (backend == BACKEND_NEON) return TEST_RUN_QEMU_A64;
    if (backend == BACKEND_AVX2 && !native_avx2()) return TEST_RUN_QEMU_X64_MAX;
    if (backend == BACKEND_WIN64) return TEST_RUN_WINE;
    if (backend == BACKEND_FILC || backend == BACKEND_CC) return TEST_RUN_FILC;
    return TEST_RUN_DIRECT;
}

Result run_test(TestBackend backend, const char *binary, const char *const arguments[]) {
    Args args = {};
    add_arg(&args, binary);
    append_args(&args, arguments);
    return run_target(test_runner(backend), args.items, (RunOptions){ .seconds = 90 });
}

int trap_status(TestBackend backend) {
    return target_trap_status(test_runner(backend));
}

const char *trap_message(TestBackend backend) {
    return target_trap_message(test_runner(backend));
}

void oob_oracle(void) {
    require_result("Fil-C OOB oracle", run_command((const char *const[]){ compiler, nullptr }),
                   -SIGTRAP, "", "filc safety error");
    puts("PASS: Fil-C OOB oracle trapped with SIGTRAP");
}

void missing_tools(void) {
    REQUIRE(setenv("PATH", "/nonexistent", 1) == 0);
    require_result("missing M5d tools", run_command((const char *const[]){ compiler, nullptr }), 1,
                   nullptr, "FAIL [M5d tools] required tool missing: qemu-aarch64");
}

void missing_corpus(void) {
    Path empty, absolute;
    const char *program = compiler;
    if (program[0] != '/') {
        Path cwd;
        REQUIRE(getcwd(cwd, sizeof cwd) != nullptr);
        path_format(absolute, "%s/%s", cwd, program);
        program = absolute;
    }
    work_dir(empty, "build", "fuzz-missing");
    int root = open(".", O_RDONLY);
    REQUIRE(root >= 0 && chdir(empty) == 0);
    Result result = run_command((const char *const[]){ program, nullptr });
    REQUIRE(fchdir(root) == 0 && close(root) == 0 && rmdir(empty) == 0);
    require_result("missing fuzz corpus", result, 1, nullptr, "FAIL [fuzz corpus] cannot open tests/pass");
}

/* filcc_workflows MODE COMPILER [EXTRA...]   one mode (see test_plan.c)
 * filcc_workflows suite ...                  a whole suite */
int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    /* Suites run each step with the caller's environment, as make did. */
    if (argc >= 2 && strcmp(argv[1], "suite") == 0) return run_suite(argv[0], argc - 2, argv + 2);
    REQUIRE(argc >= 3);
    REQUIRE(atexit(replay_failed_workflow) == 0);
    workflow_argv = argv;
    const char *mode = argv[1];
    compiler = argv[2];
    REQUIRE(setenv("LC_ALL", "C", 1) == 0 && setenv("SC_BACKEND_WERROR", "1", 1) == 0);
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    run_workflow(mode, argc - 3, argv + 3);
    workflow_argv = nullptr;
    return 0;
}

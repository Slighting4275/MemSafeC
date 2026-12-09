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

void require_result(const char *label, Result result, int status, const char *out, const char *err) {
    if (result.status != status || (out != nullptr && !blob_equal(result.out, (Blob){ (char *)out, strlen(out) })) ||
        (err != nullptr && strstr(result.err.data, err) == nullptr) ||
        (err == nullptr && result.err.size != 0)) {
        fprintf(stderr, "FAIL %s: exit %d, expected %d\n%s%s", label, result.status, status,
                result.out.data, result.err.data);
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
        "gcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Werror",
        "-Iinclude", "-Istdlib", "-o", output, emitted, nullptr,
    });
}

Result run_test(TestBackend backend, const char *binary, const char *const arguments[]) {
    Args args = {};
    if (backend == BACKEND_NEON) add_arg(&args, "qemu-aarch64");
    if (backend == BACKEND_AVX2 && !native_avx2())
        append_args(&args, (const char *const[]){ "qemu-x86_64", "-cpu", "max", nullptr });
    if (backend == BACKEND_WIN64)
        append_args(&args, (const char *const[]){ "timeout", "-k", "5", "90", "env", "WINEDEBUG=-all",
            "WINEDLLOVERRIDES=winedbg.exe=d", "firejail", "--quiet", "--deterministic-exit-code", "/usr/bin/wine", nullptr });
    add_arg(&args, binary);
    append_args(&args, arguments);
    return run_command_timeout(args.items, backend == BACKEND_WIN64 ? 0 : 90);
}

int trap_status(TestBackend backend) {
    if (backend == BACKEND_WIN64) return 29;
    return backend == BACKEND_NEON || backend == BACKEND_FILC ? -SIGTRAP : -SIGILL;
}

const char *trap_message(TestBackend backend) {
    if (backend == BACKEND_WIN64) return "Unhandled illegal instruction";
    if (backend == BACKEND_NEON) return "uncaught target signal 5";
    if (backend == BACKEND_FILC) return "filc safety error: llvm trap intrinsic";
    if (backend == BACKEND_AVX2 && !native_avx2()) return "uncaught target signal 4";
    return nullptr;
}

int main(int argc, char **argv) {
    REQUIRE(argc >= 3);
    const char *mode = argv[1];
    compiler = argv[2];
    REQUIRE(setenv("LC_ALL", "C", 1) == 0 && setenv("SC_BACKEND_WERROR", "1", 1) == 0);
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (strcmp(mode, "oob-oracle") == 0 && argc == 3) {
        require_result("Fil-C OOB oracle", run_command((const char *const[]){ compiler, nullptr }),
                       -SIGTRAP, "", "filc safety error");
        puts("PASS: Fil-C OOB oracle trapped with SIGTRAP");
    } else if (strcmp(mode, "missing-tools") == 0 && argc == 3) {
        REQUIRE(setenv("PATH", "/nonexistent", 1) == 0);
        require_result("missing M5d tools", run_command((const char *const[]){ compiler, nullptr }), 1,
                       nullptr, "FAIL [M5d tools] required tool missing: qemu-aarch64");
    } else if (strcmp(mode, "missing-corpus") == 0 && argc == 3) {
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
    } else if (strncmp(mode, "m12", 3) == 0) lifetime_tests(mode);
    else if (strncmp(mode, "m11", 3) == 0 || strncmp(mode, "m17", 3) == 0 || strcmp(mode, "wav-debug") == 0 ||
             strcmp(mode, "stereo-debug") == 0 || strcmp(mode, "img-debug") == 0 ||
             strcmp(mode, "planar-debug") == 0 || strcmp(mode, "metrics-debug") == 0 || strcmp(mode, "pack-debug") == 0 ||
             strcmp(mode, "pack-traps") == 0)
        debug_workflow(mode, argc > 3 ? argv[3] : nullptr);
    else if (strcmp(mode, "img-audit") == 0) img_audit();
    else if (strcmp(mode, "img-metrics-audit") == 0) img_metrics_audit();
    else if (strncmp(mode, "img-", 4) == 0) img_workflow(mode, argc - 3, argv + 3);
    else if (strncmp(mode, "pack-", 5) == 0) pack_workflow(mode, argc > 3 ? argv[3] : nullptr);
    else if (strcmp(mode, "inspect") == 0 || strcmp(mode, "inspect-debug") == 0)
        inspector_workflow(strcmp(mode, "inspect-debug") == 0);
    else if (strcmp(mode, "wav-audit") == 0) wav_audit();
    else if (strncmp(mode, "m9", 2) == 0 || strncmp(mode, "m10", 3) == 0) simd_workflow(mode);
    else io_workflow(mode, argc - 3, argv + 3);
    return 0;
}

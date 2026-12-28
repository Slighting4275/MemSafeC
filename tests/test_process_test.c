/*
 * Regression test for the shared child-process runner (test_process.c).
 *
 * The private runners it replaced read the child's stdout to EOF before
 * reading stderr. A child that wrote more than one pipe buffer (64 KiB) to
 * stderr then blocked forever, and so did the test runner. This test runs
 * itself as the child, writing past that size to both streams, and fails if
 * run_command does not return the exact bytes within the watchdog.
 *
 * It also stands in for firejail, timeout and QEMU, to check how run_target
 * calls them: Wine runs on one prefix never overlap, and each has a time limit.
 */

#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static constexpr unsigned WATCHDOG_SECONDS = 20;

static void on_watchdog(int) {
    static const char msg[] = "FAIL [test_process] run_command hung on a child with large output\n";
    (void)write(STDERR_FILENO, msg, sizeof msg - 1);
    _exit(1);
}

static void emit(FILE *stream, size_t bytes, char fill) {
    char chunk[4096];
    memset(chunk, fill, sizeof chunk);
    while (bytes > 0) {
        size_t n = bytes < sizeof chunk ? bytes : sizeof chunk;
        if (fwrite(chunk, 1, n, stream) != n) exit(3);
        bytes -= n;
    }
    if (fflush(stream) != 0) exit(3);
}

/* Child mode: "emit ERR_BYTES OUT_BYTES". Writes stderr first, the order that
 * deadlocked the old runners. */
static int child(const char *err_bytes, const char *out_bytes) {
    emit(stderr, strtoul(err_bytes, nullptr, 10), 'e');
    emit(stdout, strtoul(out_bytes, nullptr, 10), 'o');
    return 7;
}

static bool all_bytes(Blob blob, size_t size, char fill) {
    if (blob.size != size) return false;
    for (size_t i = 0; i < size; ++i) {
        if (blob.data[i] != fill) return false;
    }
    return true;
}

static void check(const char *self, size_t err_bytes, size_t out_bytes) {
    char err_arg[32], out_arg[32];
    snprintf(err_arg, sizeof err_arg, "%zu", err_bytes);
    snprintf(out_arg, sizeof out_arg, "%zu", out_bytes);
    const char *const argv[] = { self, "emit", err_arg, out_arg, nullptr };
    Result result = run_command(argv);
    if (result.status != 7 || !all_bytes(result.err, err_bytes, 'e') || !all_bytes(result.out, out_bytes, 'o')) {
        fprintf(stderr, "FAIL [test_process] stderr %zu, stdout %zu: got status %d, stderr %zu, stdout %zu\n",
                err_bytes, out_bytes, result.status, result.err.size, result.out.size);
        exit(1);
    }
    free_result(result);
}

static const char WINE_STDERR[] =
    "program diagnostic\n"
    "wine client error:124: sendmsg: Socket operation on non-socket\n"
    "wine client error:00fa: sendmsg: Socket operation on non-socket\n"
    "wine client error:120: some other fault\n";
static const char PROGRAM_STDERR[] = "program diagnostic\nwine client error:120: some other fault\n";

/* A program that must be the only one on its prefix. */
static int run_alone(void) {
    char busy[256];
    REQUIRE(snprintf(busy, sizeof busy, "%s/busy", getenv("WINEPREFIX")) < (int)sizeof busy);
    if (mkdir(busy, 0755) != 0) return 9;
    nanosleep(&(struct timespec){ .tv_nsec = 20'000'000 }, nullptr);
    return rmdir(busy) == 0 ? 0 : 10;
}

static int fake_firejail(int argc, char **argv) {
    if (argc == 5 && strcmp(argv[4], "alone.exe") == 0) return run_alone();
    REQUIRE(argc == 5 && strcmp(argv[1], "--quiet") == 0 &&
            strcmp(argv[2], "--deterministic-exit-code") == 0 && strcmp(argv[3], "/usr/bin/wine") == 0);
    REQUIRE(strcmp(argv[4], "fixture.exe") == 0);
    fputs(WINE_STDERR, stderr);
    puts("program output");
    return 7;
}

/* Test programs in different processes share a prefix. Their Wine runs may not overlap. */
static void check_wine_lock(void) {
    pid_t jobs[4];
    for (size_t i = 0; i < sizeof jobs / sizeof *jobs; ++i) {
        jobs[i] = fork();
        REQUIRE(jobs[i] >= 0);
        if (jobs[i] != 0) continue;
        int status = 0;
        for (int round = 0; round < 3 && status == 0; ++round) {
            Result result = run_target(TEST_RUN_WINE, (const char *const[]){ "alone.exe", nullptr },
                                       (RunOptions){ .seconds = 5 });
            status = result.status;
            free_result(result);
        }
        _exit(status);
    }
    bool alone = true;
    for (size_t i = 0; i < sizeof jobs / sizeof *jobs; ++i) {
        int status;
        REQUIRE(waitpid(jobs[i], &status, 0) == jobs[i]);
        alone = alone && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }
    if (!alone) {
        fputs("FAIL [test_process] two Wine runs used one prefix at the same time\n", stderr);
        exit(1);
    }
}

/* A Wine run without a limit of its own still gets one. */
static void check_wine_limit(const char *dir, const char *self) {
    char launcher[128];
    REQUIRE(snprintf(launcher, sizeof launcher, "%s/timeout", dir) < (int)sizeof launcher);
    REQUIRE(symlink(self, launcher) == 0);
    Result result = run_target(TEST_RUN_WINE, (const char *const[]){ "fixture.exe", nullptr }, (RunOptions){});
    if (result.status != 11) {
        fputs("FAIL [test_process] a Wine run has no time limit\n", stderr);
        exit(1);
    }
    free_result(result);
    REQUIRE(unlink(launcher) == 0);
}

static int fake_timeout(int argc, char **argv) {
    return argc > 4 && strcmp(argv[1], "-k") == 0 && strtoul(argv[3], nullptr, 10) > 0 ? 11 : 12;
}

static void check_wine_runner(void) {
    char dir[] = "/tmp/sc-test-runner.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    char launcher[128], self[4096];
    REQUIRE(snprintf(launcher, sizeof launcher, "%s/firejail", dir) < (int)sizeof launcher);
    ssize_t length = readlink("/proc/self/exe", self, sizeof self - 1);
    REQUIRE(length > 0 && (size_t)length < sizeof self - 1);
    self[length] = '\0';
    REQUIRE(symlink(self, launcher) == 0);
    const char *original_path = getenv("PATH");
    REQUIRE(original_path != nullptr);
    size_t path_size = strlen(dir) + strlen(original_path) + 2;
    char *path = malloc(path_size);
    REQUIRE(path != nullptr);
    snprintf(path, path_size, "%s:%s", dir, original_path);
    REQUIRE(setenv("PATH", path, 1) == 0);
    free(path);
    char prefix[128];
    REQUIRE(snprintf(prefix, sizeof prefix, "%s/prefix", dir) < (int)sizeof prefix);
    REQUIRE(setenv("WINEPREFIX", prefix, 1) == 0);
    Result result = run_target(TEST_RUN_WINE, (const char *const[]){ "fixture.exe", nullptr },
                               (RunOptions){ .seconds = 5 });
    REQUIRE(result.status == 7 && strcmp(result.out.data, "program output\n") == 0);
    REQUIRE(result.err.size == sizeof PROGRAM_STDERR - 1 && strcmp(result.err.data, PROGRAM_STDERR) == 0);
    REQUIRE(result.raw_err.size == sizeof WINE_STDERR - 1 && strcmp(result.raw_err.data, WINE_STDERR) == 0);
    free_result(result);
    check_wine_lock();
    check_wine_limit(dir, self);
    REQUIRE(rmdir(prefix) == 0 && unlink(launcher) == 0 && rmdir(dir) == 0);
}

static int fake_qemu_a64(int argc, char **argv) {
    REQUIRE(argc == 2);
    if (strcmp(argv[1], "trap-quiet") == 0) {
        kill(getpid(), SIGTRAP);
        return 99;
    }
    if (strcmp(argv[1], "trap-banner") == 0) {
        fputs("qemu: uncaught target signal 5 (Trace/breakpoint trap)\n", stderr);
        fflush(stderr);
        kill(getpid(), SIGTRAP);
        return 99;
    }
    if (strcmp(argv[1], "wrong-signal") == 0) {
        kill(getpid(), SIGILL);
        return 99;
    }
    if (strcmp(argv[1], "clean-exit") == 0) return 0;
    return 98;
}

static void check_qemu_trap_runner(void) {
    char dir[] = "/tmp/sc-test-qemu.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    char launcher[128], self[4096];
    REQUIRE(snprintf(launcher, sizeof launcher, "%s/qemu-aarch64", dir) < (int)sizeof launcher);
    ssize_t length = readlink("/proc/self/exe", self, sizeof self - 1);
    REQUIRE(length > 0 && (size_t)length < sizeof self - 1);
    self[length] = '\0';
    REQUIRE(symlink(self, launcher) == 0);
    const char *original_path = getenv("PATH");
    REQUIRE(original_path != nullptr);
    char *saved_path = strdup(original_path);
    REQUIRE(saved_path != nullptr);
    size_t path_size = strlen(dir) + strlen(original_path) + 2;
    char *path = malloc(path_size);
    REQUIRE(path != nullptr);
    snprintf(path, path_size, "%s:%s", dir, original_path);
    REQUIRE(setenv("PATH", path, 1) == 0);
    free(path);

    const char *banner = target_trap_message(TEST_RUN_QEMU_A64);
    REQUIRE(banner != nullptr);

    /* Direct SIGTRAP without stderr banner (QEMU 11.2+ default). */
    Result quiet = run_target(TEST_RUN_QEMU_A64, (const char *const[]){ "trap-quiet", nullptr },
                              (RunOptions){ .seconds = 5 });
    REQUIRE(quiet.status == -SIGTRAP && strstr(quiet.err.data, banner) != nullptr && quiet.raw_err.size == 0);
    free_result(quiet);

    /* Legacy / QEMU_LOG=guest_errors SIGTRAP with banner preserved verbatim. */
    Result with_banner = run_target(TEST_RUN_QEMU_A64, (const char *const[]){ "trap-banner", nullptr },
                                    (RunOptions){ .seconds = 5 });
    REQUIRE(with_banner.status == -SIGTRAP && strstr(with_banner.err.data, banner) != nullptr &&
            with_banner.raw_err.data == nullptr);
    free_result(with_banner);

    /* Wrong signal must NOT receive a synthetic SIGTRAP banner. */
    Result wrong = run_target(TEST_RUN_QEMU_A64, (const char *const[]){ "wrong-signal", nullptr },
                              (RunOptions){ .seconds = 5 });
    REQUIRE(wrong.status == -SIGILL && wrong.err.size == 0 && strstr(wrong.err.data, banner) == nullptr);
    free_result(wrong);

    /* Clean exit must NOT receive a synthetic banner. */
    Result clean = run_target(TEST_RUN_QEMU_A64, (const char *const[]){ "clean-exit", nullptr },
                              (RunOptions){ .seconds = 5 });
    REQUIRE(clean.status == 0 && clean.err.size == 0);
    free_result(clean);

    REQUIRE(setenv("PATH", saved_path, 1) == 0);
    free(saved_path);
    REQUIRE(unlink(launcher) == 0 && rmdir(dir) == 0);
}

int main(int argc, char **argv) {
    if (strcmp(argv[0], "firejail") == 0) return fake_firejail(argc, argv);
    if (strcmp(argv[0], "timeout") == 0) return fake_timeout(argc, argv);
    if (strcmp(argv[0], "qemu-aarch64") == 0) return fake_qemu_a64(argc, argv);
    if (argc == 4 && strcmp(argv[1], "emit") == 0) return child(argv[2], argv[3]);
    signal(SIGALRM, on_watchdog);
    alarm(WATCHDOG_SECONDS);
    static constexpr size_t PIPE_BYTES = 65536;
    check(argv[0], 0, 0);
    check(argv[0], 100, 100);
    check(argv[0], PIPE_BYTES, 0);
    check(argv[0], PIPE_BYTES + 1, 0);
    check(argv[0], 1 << 20, 1 << 20);
    check_wine_runner();
    check_qemu_trap_runner();
    printf("PASS [test_process]\n");
    return 0;
}

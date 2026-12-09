/*
 * Regression test for the shared child-process runner (test_process.c).
 *
 * The private runners it replaced read the child's stdout to EOF before
 * reading stderr. A child that wrote more than one pipe buffer (64 KiB) to
 * stderr then blocked forever, and so did the test runner. This test runs
 * itself as the child, writing past that size to both streams, and fails if
 * run_command does not return the exact bytes within the watchdog.
 */

#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>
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

int main(int argc, char **argv) {
    if (argc == 4 && strcmp(argv[1], "emit") == 0) return child(argv[2], argv[3]);
    signal(SIGALRM, on_watchdog);
    alarm(WATCHDOG_SECONDS);
    static constexpr size_t PIPE_BYTES = 65536;
    check(argv[0], 0, 0);
    check(argv[0], 100, 100);
    check(argv[0], PIPE_BYTES, 0);
    check(argv[0], PIPE_BYTES + 1, 0);
    check(argv[0], 1 << 20, 1 << 20);
    printf("PASS [test_process]\n");
    return 0;
}

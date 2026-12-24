/* Injected-fault unit harness for include/safec23.h and stdlib/arena.h.
 * Compiled into build/tests/runtime_contract_test to exercise failure paths
 * that cannot be reliably forced through real OS calls alone:
 *  - sc_getrandom fread error / 0-byte read for len > 0
 *  - sc_getpid fopen failure (must return -1, never fabricated 1)
 *  - sc_clock_ns timespec_get failure and int64_t overflow guard
 *  - sc_sleep_ms(UINT64_MAX) overflow rejection (immediate -1)
 *  - sc_write_stdout / sc_write_stderr short-write preservation vs /dev/full flush failure
 *  - sc_read_stdin ferror vs EOF distinction
 *  - sc_rt_arena_alloc defensive post-malloc alignment/extent guard (off + size > cap)
 */
#include <fcntl.h>
#include <signal.h>
#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static void fault_fail(const char *expr, int line) {
    fprintf(stderr, "FAIL [runtime_contract_faults:%d]: %s\n", line, expr);
    _exit(1);
}

#define FCHECK(cond) do { if (!(cond)) fault_fail(#cond, __LINE__); } while (0)

/* Controllable mock hooks for stdio, time, and malloc. */
static bool g_mock_fopen_fail = false;
static bool g_mock_fread_active = false;
static size_t g_mock_fread_ret = 0;
static int g_mock_ferror_ret = 0;
static bool g_mock_fwrite_active = false;
static size_t g_mock_fwrite_ret = 0;
static bool g_mock_write_active = false;
static ssize_t g_mock_write_ret = 0;
static bool g_mock_fflush_active = false;
static int g_mock_fflush_ret = 0;
static bool g_mock_clock_active = false;
static int g_mock_clock_ret = 0;
static struct timespec g_mock_clock_ts = {};
static bool g_mock_underaligned_malloc = false;
static uint8_t g_underaligned_buf[64];

static FILE *hook_fopen(const char *path, const char *mode) {
    if (g_mock_fopen_fail) return nullptr;
    return fopen(path, mode);
}

static size_t hook_fread(void *ptr, size_t sz, size_t n, FILE *f) {
    if (g_mock_fread_active) return g_mock_fread_ret;
    return fread(ptr, sz, n, f);
}

static size_t hook_fwrite(const void *ptr, size_t sz, size_t n, FILE *f) {
    if (g_mock_fwrite_active) return g_mock_fwrite_ret;
    return fwrite(ptr, sz, n, f);
}

static ssize_t hook_write(int fd, const void *buf, size_t len) {
    if (g_mock_write_active) return g_mock_write_ret;
    return write(fd, buf, len);
}

static int hook_fflush(FILE *f) {
    if (g_mock_fflush_active) return g_mock_fflush_ret;
    return fflush(f);
}

static int hook_ferror(FILE *f) {
    if (g_mock_fread_active || g_mock_fwrite_active) return g_mock_ferror_ret;
    return ferror(f);
}

static int hook_timespec_get(struct timespec *ts, int base) {
    if (g_mock_clock_active) {
        *ts = g_mock_clock_ts;
        return g_mock_clock_ret;
    }
    return timespec_get(ts, base);
}

static void *hook_malloc(size_t n) {
    if (g_mock_underaligned_malloc && n == 1U) {
        /* Return an intentionally odd (1-byte aligned) 1-byte buffer:
         * for align=alignof(max_align_t) on a zero-initialized ScRtArena (chunk_size=0),
         * cap=1, slack=0, off>=1 -> off + size > cap must abort before memset. */
        uintptr_t base = (uintptr_t)g_underaligned_buf;
        size_t odd_off = (base & 1U) == 0U ? 1U : 0U;
        return &g_underaligned_buf[odd_off];
    }
    return malloc(n);
}

static void hook_free(void *p) {
    if (p >= (void *)g_underaligned_buf && p < (void *)(g_underaligned_buf + sizeof g_underaligned_buf)) {
        return;
    }
    free(p);
}

#define fopen hook_fopen
#define fread hook_fread
#define fwrite hook_fwrite
#define write hook_write
#define fflush hook_fflush
#define ferror hook_ferror
#define timespec_get hook_timespec_get
#define malloc hook_malloc
#define free hook_free

#include "safec23.h"
#include "../stdlib/arena.h"

#undef free
#undef malloc
#undef timespec_get
#undef ferror
#undef fflush
#undef write
#undef fwrite
#undef fread
#undef fopen

void run_injected_runtime_faults(void) {
    /* 1. sc_getpid returns -1 on fopen failure (never fabricated 1). */
    g_mock_fopen_fail = true;
    FCHECK(sc_getpid() == -1);
    g_mock_fopen_fail = false;
    FCHECK(sc_getpid() > 0);

    /* 2. sc_getrandom returns -1 on fopen failure, fread error, or 0-byte read for len > 0. */
    uint8_t rnd[8] = { 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A };
    g_mock_fopen_fail = true;
    FCHECK(sc_getrandom(rnd, sizeof rnd) == -1);
    g_mock_fopen_fail = false;

    g_mock_fread_active = true;
    g_mock_fread_ret = 0;
    g_mock_ferror_ret = 1;
    FCHECK(sc_getrandom(rnd, sizeof rnd) == -1);
    FCHECK(rnd[0] == 0x5A && rnd[7] == 0x5A);

    g_mock_ferror_ret = 0; /* EOF / 0 bytes on len > 0 must still fail */
    FCHECK(sc_getrandom(rnd, sizeof rnd) == -1);
    FCHECK(sc_getrandom(rnd, 0) == 0);
    g_mock_fread_active = false;

    /* 3. sc_clock_ns returns -1 on timespec_get failure, negative fields, or int64 overflow. */
    g_mock_clock_active = true;
    g_mock_clock_ret = 0;
    g_mock_clock_ts = (struct timespec){ .tv_sec = 10, .tv_nsec = 5 };
    FCHECK(sc_clock_ns() == -1);

    g_mock_clock_ret =
#ifdef TIME_MONOTONIC
        TIME_MONOTONIC;
#else
        TIME_UTC;
#endif
    g_mock_clock_ts = (struct timespec){ .tv_sec = INT64_MAX, .tv_nsec = 0 };
    FCHECK(sc_clock_ns() == -1);
    g_mock_clock_ts = (struct timespec){ .tv_sec = 1, .tv_nsec = 1000000000L };
    FCHECK(sc_clock_ns() == -1);
    g_mock_clock_ts = (struct timespec){ .tv_sec = -1, .tv_nsec = 0 };
    FCHECK(sc_clock_ns() == -1);
    g_mock_clock_ts = (struct timespec){ .tv_sec = 2, .tv_nsec = 345 };
    FCHECK(sc_clock_ns() == 2000000345LL);
    g_mock_clock_active = false;

    /* 4. sc_sleep_ms rejects overflowing ms immediately with -1 (no wrap/hang). */
    FCHECK(sc_sleep_ms(UINT64_MAX) == -1);
    FCHECK(sc_sleep_ms(0ULL) == 0);

    /* 5. sc_write_stdout / sc_write_stderr:
     *    - POSIX sc_write_stdout uses write(1, ...) directly (preserving short
     *      writes, returning -1 on write errors or len > INT64_MAX)
     *    - sc_write_stderr preserves genuine partial writes even if fflush
     *      returns EOF, and returns -1 on flush failure or zero-byte error */
    g_mock_write_active = true;
    g_mock_write_ret = 3;
    FCHECK(sc_write_stdout("ABCDEFG", 7) == 3);
    g_mock_write_ret = -1;
    FCHECK(sc_write_stdout("ABCDEFG", 7) == -1);
    FCHECK(sc_write_stdout("ABCDEFG", (size_t)INT64_MAX + 1U) == -1);
    g_mock_write_active = false;

    g_mock_fwrite_active = true;
    g_mock_fflush_active = true;

    g_mock_fwrite_ret = 3;
    g_mock_fflush_ret = EOF;
    g_mock_ferror_ret = 1;
    FCHECK(sc_write_stderr("ABCDEFG", 7) == 3);

    g_mock_fwrite_ret = 7;
    g_mock_fflush_ret = EOF;
    g_mock_ferror_ret = 0;
    FCHECK(sc_write_stderr("ABCDEFG", 7) == -1);

    g_mock_fwrite_ret = 0;
    g_mock_fflush_ret = 0;
    g_mock_ferror_ret = 1;
    FCHECK(sc_write_stderr("ABCDEFG", 7) == -1);

    g_mock_fwrite_active = false;
    g_mock_fflush_active = false;

    /* 6. sc_read_stdin distinguishes ferror (-1) from EOF (0). */
    uint8_t inbuf[4] = {};
    g_mock_fread_active = true;
    g_mock_fread_ret = 0;
    g_mock_ferror_ret = 1;
    FCHECK(sc_read_stdin(inbuf, sizeof inbuf) == -1);
    g_mock_ferror_ret = 0;
    FCHECK(sc_read_stdin(inbuf, sizeof inbuf) == 0);
    g_mock_fread_active = false;

    /* 7. sc_rt_arena_alloc aborts cleanly if post-malloc off + size > cap
     *    (zero-initialized chunk_size + under-aligned 1-byte malloc). */
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    FCHECK(pid >= 0);
    if (pid == 0) {
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        memset(g_underaligned_buf, 0xCC, sizeof g_underaligned_buf);
        g_mock_underaligned_malloc = true;
        ScRtArena uninit = {};
        /* Use alignof(max_align_t) rather than hardcoded 16 so slack stays 0 across
         * both glibc (alignof(max_align_t) == 16) and musl (alignof(max_align_t) == 8)
         * Fil-C builds, guaranteeing cap == 1 and exercising the under-aligned guard. */
        static_assert(alignof(max_align_t) >= 2U && (alignof(max_align_t) & (alignof(max_align_t) - 1U)) == 0U);
        (void)sc_rt_arena_alloc(&uninit, 1U, alignof(max_align_t));
        _exit(0);
    }
    int status = 0;
    FCHECK(waitpid(pid, &status, 0) == pid);
    bool aborted = WIFSIGNALED(status) && (WTERMSIG(status) == SIGABRT || WTERMSIG(status) == SIGILL ||
                                           WTERMSIG(status) == SIGTRAP || WTERMSIG(status) == SIGKILL);
    if (!aborted) {
        fprintf(stderr, "FAIL [runtime_contract_faults:%d]: status=0x%x exited=%d code=%d sig=%d max_align=%zu\n",
                __LINE__, status, WIFEXITED(status), WIFEXITED(status) ? WEXITSTATUS(status) : -1,
                WIFSIGNALED(status) ? WTERMSIG(status) : 0, (size_t)alignof(max_align_t));
        _exit(1);
    }
}

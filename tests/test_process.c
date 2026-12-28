#define _POSIX_C_SOURCE 200809L

#include "m13c/harness.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

[[noreturn]] void fail_at(const char *file, int line, const char *check) {
    fprintf(stderr, "FAIL [test harness] %s:%d: %s\n", file, line, check);
    exit(1);
}

Blob read_stream(FILE *file) {
    REQUIRE(fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    REQUIRE(length >= 0 && fseek(file, 0, SEEK_SET) == 0);
    size_t size = (size_t)length;
    char *data = malloc(size + 1);
    REQUIRE(data != nullptr && fread(data, 1, size, file) == size);
    data[size] = '\0';
    return (Blob){ data, size };
}

Blob read_file(const char *path) {
    FILE *file = fopen(path, "rb");
    REQUIRE(file != nullptr);
    Blob blob = read_stream(file);
    REQUIRE(fclose(file) == 0);
    return blob;
}

void write_file(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr && fputs(text, file) >= 0 && fclose(file) == 0);
}

/* In a child: makes descriptor fd this file. */
static void redirect(int fd, const char *path, int flags) {
    int opened = open(path, flags, 0644);
    if (opened < 0 || dup2(opened, fd) < 0) _exit(126);
    if (opened != fd) close(opened);
}

static Result run_command_impl(const char *const argv[], RunOptions options) {
    FILE *out = tmpfile(), *err = tmpfile();
    REQUIRE(out != nullptr && err != nullptr);
    /* Under Fil-C, calling setrlimit(RLIMIT_AS) below the forked parent's live
     * virtual footprint before execvp can cause Fil-C's libpas allocator inside
     * the exec wrapper to abort with SIGTRAP before execve runs. Delegate the
     * RLIMIT_AS drop to native /usr/bin/prlimit when available so Fil-C execs
     * under the parent's normal address-space limit. */
    char as_arg[64] = {};
    const char **prlimit_argv = nullptr;
    bool use_prlimit = options.address_limit != 0 && access("/usr/bin/prlimit", X_OK) == 0;
    if (use_prlimit) {
        size_t argc = 0;
        while (argv[argc] != nullptr) ++argc;
        snprintf(as_arg, sizeof as_arg, "--as=%lu", options.address_limit);
        prlimit_argv = malloc((argc + 4) * sizeof(*prlimit_argv));
        REQUIRE(prlimit_argv != nullptr);
        prlimit_argv[0] = "/usr/bin/prlimit";
        prlimit_argv[1] = as_arg;
        prlimit_argv[2] = "--";
        memcpy(prlimit_argv + 3, argv, (argc + 1) * sizeof(*prlimit_argv));
    }
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        if (options.cwd != nullptr && chdir(options.cwd) != 0) _exit(126);
        if (options.close_stdio) {
            (void)close(STDIN_FILENO);
            (void)close(STDOUT_FILENO);
            (void)close(STDERR_FILENO);
        } else {
            const char *in = options.null_stdin ? "/dev/null" : options.stdin_path;
            int sink = options.stdout_to_fd ? options.stdout_fd : fileno(out);
            if (dup2(sink, STDOUT_FILENO) < 0 || dup2(fileno(err), STDERR_FILENO) < 0) _exit(126);
            if (in != nullptr) redirect(STDIN_FILENO, in, O_RDONLY);
            if (options.stdout_path != nullptr) redirect(STDOUT_FILENO, options.stdout_path, O_WRONLY | O_CREAT | O_TRUNC);
            if (options.stderr_path != nullptr) redirect(STDERR_FILENO, options.stderr_path, O_WRONLY | O_CREAT | O_TRUNC);
        }
        fclose(out);
        fclose(err);
        if (options.file_limit != 0) {
            const struct rlimit limit = { .rlim_cur = options.file_limit, .rlim_max = options.file_limit };
            if (signal(SIGXFSZ, SIG_IGN) == SIG_ERR || setrlimit(RLIMIT_FSIZE, &limit) != 0) _exit(126);
        }
        if (use_prlimit) {
            execv(prlimit_argv[0], (char *const *)prlimit_argv);
            _exit(127);
        }
        if (options.address_limit != 0) {
            const struct rlimit limit = { .rlim_cur = options.address_limit, .rlim_max = options.address_limit };
            if (setrlimit(RLIMIT_AS, &limit) != 0) {
                perror("setrlimit(RLIMIT_AS)");
                _exit(126);
            }
        }
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    free(prlimit_argv);
    unsigned seconds = options.seconds;
    int status;
    pid_t waited;
    bool timed_out = false;
    struct timespec start = {};
    if (seconds != 0) REQUIRE(clock_gettime(CLOCK_MONOTONIC, &start) == 0);
    do {
        waited = waitpid(pid, &status, seconds != 0 && !timed_out ? WNOHANG : 0);
        if (waited == 0) {
            struct timespec now;
            REQUIRE(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
            time_t elapsed = now.tv_sec - start.tv_sec - (now.tv_nsec < start.tv_nsec);
            if (elapsed >= (time_t)seconds) {
                timed_out = true;
                (void)kill(pid, SIGKILL);
            } else nanosleep(&(struct timespec){ .tv_nsec = 2000000 }, nullptr);
        }
    } while (waited == 0 || (waited < 0 && errno == EINTR));
    REQUIRE(waited == pid && (WIFEXITED(status) || WIFSIGNALED(status)));
    Result result = {
        .out = read_stream(out), .err = read_stream(err),
        .status = timed_out ? 124 : WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status),
    };
    REQUIRE(fclose(out) == 0 && fclose(err) == 0);
    return result;
}

Result run_command_options(const char *const argv[], RunOptions options) {
    return run_command_impl(argv, options);
}

Result run_command_timeout(const char *const argv[], unsigned seconds) {
    return run_command_impl(argv, (RunOptions){ .seconds = seconds });
}

Result run_command(const char *const argv[]) {
    return run_command_timeout(argv, 0);
}

Result run_command_with_stdout(const char *const argv[], int stdout_fd) {
    return run_command_impl(argv, (RunOptions){ .seconds = 90, .stdout_to_fd = true, .stdout_fd = stdout_fd });
}

static bool wine_socket_diagnostic(const char *line, size_t length) {
    static const char PREFIX[] = "wine client error:";
    static const char SUFFIX[] = ": sendmsg: Socket operation on non-socket";
    size_t prefix = sizeof PREFIX - 1, suffix = sizeof SUFFIX - 1;
    if (length <= prefix + suffix || length > prefix + suffix + 8 || memcmp(line, PREFIX, prefix) != 0 ||
        memcmp(line + length - suffix, SUFFIX, suffix) != 0) return false;
    for (size_t i = prefix; i < length - suffix; ++i) {
        char digit = line[i];
        if (!(digit >= '0' && digit <= '9') && !(digit >= 'a' && digit <= 'f') &&
            !(digit >= 'A' && digit <= 'F')) return false;
    }
    return true;
}

static void report_wine_diagnostics(Result *result, const char *program) {
    Blob raw = result->err;
    char *program_err = nullptr;
    size_t kept = 0;
    for (size_t start = 0; start < raw.size;) {
        const char *line = raw.data + start;
        const char *end = memchr(line, '\n', raw.size - start);
        size_t length = end != nullptr ? (size_t)(end - line) : raw.size - start;
        size_t span = length + (end != nullptr);
        if (wine_socket_diagnostic(line, length)) {
            if (program_err == nullptr) {
                program_err = malloc(raw.size + 1);
                REQUIRE(program_err != nullptr);
                memcpy(program_err, raw.data, start);
                kept = start;
            }
            fprintf(stderr, "[Wine launcher for %s] ", program);
            fwrite(line, 1, length, stderr);
            fputc('\n', stderr);
        } else if (program_err != nullptr) {
            memcpy(program_err + kept, line, span);
            kept += span;
        }
        start += span;
    }
    if (program_err != nullptr) {
        program_err[kept] = '\0';
        result->raw_err = raw;
        result->err = (Blob){ program_err, kept };
    }
}

static void normalize_qemu_trap(TestRunner runner, Result *result) {
    if (runner != TEST_RUN_QEMU_A64 && runner != TEST_RUN_QEMU_X64_MAX) return;
    if (result->status != target_trap_status(runner)) return;
    const char *banner = target_trap_message(runner);
    if (banner == nullptr || strstr(result->err.data, banner) != nullptr) return;
    /* QEMU 11.2+ suppresses "uncaught target signal N" on stderr unless
     * QEMU_LOG=guest_errors is set, while still terminating directly with the
     * guest trap signal. Accept direct trap-signal termination alongside the
     * banner without altering wrong signals or clean exits. */
    Blob raw = result->err;
    size_t banner_len = strlen(banner);
    bool need_nl = raw.size > 0 && raw.data[raw.size - 1] != '\n';
    size_t total = raw.size + (need_nl ? 1 : 0) + banner_len + 1;
    char *normalized = malloc(total + 1);
    REQUIRE(normalized != nullptr);
    size_t pos = 0;
    if (raw.size > 0) {
        memcpy(normalized, raw.data, raw.size);
        pos += raw.size;
    }
    if (need_nl) normalized[pos++] = '\n';
    memcpy(normalized + pos, banner, banner_len);
    pos += banner_len;
    normalized[pos++] = '\n';
    normalized[pos] = '\0';
    result->raw_err = raw;
    result->err = (Blob){ normalized, pos };
}

/* Programs on one Wine prefix share a wineserver, which signals their threads by
 * process ID. Firejail gives each run process IDs of its own, so while two runs
 * overlap, the server of one signals the wrong processes of the other: they hang
 * or lose their exit status. One run at a time holds the prefix, in every process.
 * Returns the descriptor that holds the lock, or -1 if there is no prefix yet. */
static int lock_wine_prefix(void) {
    const char *prefix = getenv("WINEPREFIX");
    char standard[4096];
    if (prefix != nullptr) {
        REQUIRE(mkdir(prefix, 0755) == 0 || errno == EEXIST);
    } else {
        const char *home = getenv("HOME");
        REQUIRE(home != nullptr && snprintf(standard, sizeof standard, "%s/.wine", home) < (int)sizeof standard);
        prefix = standard;
    }
    const int lock = open(prefix, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (lock < 0) {
        REQUIRE(prefix == standard && errno == ENOENT);
        return -1;
    }
    while (flock(lock, LOCK_EX) != 0) REQUIRE(errno == EINTR);
    return lock;
}

/* For a Wine run that names no limit. */
static constexpr unsigned WINE_SECONDS = 300;

Result run_target(TestRunner runner, const char *const argv[], RunOptions options) {
    static const char *const qemu_a64[] = { "qemu-aarch64", nullptr };
    static const char *const qemu_x64[] = { "qemu-x86_64", "-cpu", "max", nullptr };
    static const char *const wine[] = {
        "env", "WINEDEBUG=-all", "WINEDLLOVERRIDES=winedbg.exe=d",
        "firejail", "--quiet", "--deterministic-exit-code", "/usr/bin/wine", nullptr,
    };
    if (runner == TEST_RUN_DIRECT || runner == TEST_RUN_FILC) return run_command_options(argv, options);
    const char *const *prefix = runner == TEST_RUN_WINE ? wine
                               : runner == TEST_RUN_QEMU_A64 ? qemu_a64 : qemu_x64;
    size_t n = 0, prefix_count = 0, arg_count = 0;
    while (prefix[prefix_count] != nullptr) ++prefix_count;
    while (argv[arg_count] != nullptr) ++arg_count;
    const char **command = malloc((4 + prefix_count + arg_count + 1) * sizeof(*command));
    REQUIRE(command != nullptr);
    char seconds[32];
    if (runner == TEST_RUN_WINE) {
        if (options.seconds == 0) options.seconds = WINE_SECONDS;
        /* Let timeout signal the entire Wine process group. */
        snprintf(seconds, sizeof seconds, "%u", options.seconds);
        command[n++] = "timeout";
        command[n++] = "-k";
        command[n++] = "5";
        command[n++] = seconds;
        options.seconds = 0;
    }
    memcpy(command + n, prefix, prefix_count * sizeof(*command));
    memcpy(command + n + prefix_count, argv, (arg_count + 1) * sizeof(*command));
    const int lock = runner == TEST_RUN_WINE ? lock_wine_prefix() : -1;
    Result result = run_command_options(command, options);
    if (lock >= 0) REQUIRE(close(lock) == 0);
    free(command);
    if (runner == TEST_RUN_WINE) report_wine_diagnostics(&result, argv[0]);
    normalize_qemu_trap(runner, &result);
    return result;
}

int target_trap_status(TestRunner runner) {
    if (runner == TEST_RUN_WINE) return 29;
    return runner == TEST_RUN_QEMU_A64 || runner == TEST_RUN_FILC ? -SIGTRAP : -SIGILL;
}

const char *target_trap_message(TestRunner runner) {
    switch (runner) {
        case TEST_RUN_WINE: return "Unhandled illegal instruction";
        case TEST_RUN_QEMU_A64: return "uncaught target signal 5";
        case TEST_RUN_QEMU_X64_MAX: return "uncaught target signal 4";
        case TEST_RUN_FILC: return "filc safety error: llvm trap intrinsic";
        case TEST_RUN_DIRECT: return nullptr;
    }
    return nullptr;
}

int run_command_inherit(const char *const argv[], int stdout_fd) {
    fflush(nullptr);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        if (stdout_fd >= 0 && dup2(stdout_fd, STDOUT_FILENO) < 0) _exit(126);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    int status;
    pid_t waited;
    do waited = waitpid(pid, &status, 0);
    while (waited < 0 && errno == EINTR);
    REQUIRE(waited == pid && (WIFEXITED(status) || WIFSIGNALED(status)));
    return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
}

void free_result(Result result) {
    free(result.out.data);
    free(result.err.data);
    free(result.raw_err.data);
}

Blob command_output(const char *const argv[]) {
    Result result = run_command(argv);
    if (result.status != 0 || result.err.size != 0) {
        for (size_t i = 0; argv[i] != nullptr; ++i) fprintf(stderr, "%s ", argv[i]);
        fprintf(stderr, "\nexit %d\n%s%s", result.status, result.out.data, result.err.data);
        REQUIRE(false);
    }
    free(result.err.data);
    return result.out;
}

TestDir make_test_dir(const char *name) {
    TestDir dir = {};
    int length = snprintf(dir.path, sizeof dir.path, "build/tests/%s.XXXXXX", name);
    REQUIRE(length > 0 && (size_t)length < sizeof dir.path && mkdtemp(dir.path) != nullptr);
    return dir;
}

TestPath test_path(const TestDir *dir, const char *file) {
    TestPath path = {};
    int length = snprintf(path.text, sizeof path.text, "%s/%s", dir->path, file);
    REQUIRE(length > 0 && (size_t)length < sizeof path.text);
    return path;
}

void remove_test_dir(const TestDir *dir) {
    DIR *entries = opendir(dir->path);
    REQUIRE(entries != nullptr);
    for (const struct dirent *entry = readdir(entries); entry != nullptr; entry = readdir(entries)) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        TestPath path = test_path(dir, entry->d_name);
        REQUIRE(unlink(path.text) == 0);
    }
    REQUIRE(closedir(entries) == 0 && rmdir(dir->path) == 0);
}

void compile_program(const char *compiler, const char *out, const char *const args[]) {
    size_t count = 0;
    while (args[count] != nullptr) ++count;
    const char *const head[] = { compiler, "build", "--no-review", "-o", out };
    static constexpr size_t fixed = sizeof head / sizeof head[0];
    const char **argv = malloc((fixed + count + 1) * sizeof *argv);
    REQUIRE(argv != nullptr);
    memcpy(argv, head, sizeof head);
    memcpy(argv + fixed, args, (count + 1) * sizeof *argv);
    Result result = run_command_timeout(argv, 120);
    if (result.status != 0) {
        fprintf(stderr, "FAIL [test harness] exit %d:", result.status);
        for (size_t i = 0; argv[i] != nullptr; ++i) fprintf(stderr, " %s", argv[i]);
        fprintf(stderr, "\n%s%s", result.out.data, result.err.data);
        exit(1);
    }
    free(argv);
    free_result(result);
}

const char *const test_build_names[TEST_BUILDS] = { "filcc", "native", "native --retain-bounds-checks" };

TestBuilds compile_each_way(const char *compiler, const TestDir *dir, const char *name, const char *text) {
    static const char *const flags[TEST_BUILDS][2] = {
        { "--backend=filcc" }, { "--backend=native" }, { "--backend=native", "--retain-bounds-checks" },
    };
    char file[128];
    int length = snprintf(file, sizeof file, "%s.sc", name);
    REQUIRE(length > 0 && (size_t)length < sizeof file);
    TestPath source = test_path(dir, file);
    write_file(source.text, text);
    TestBuilds builds = {};
    for (size_t i = 0; i < TEST_BUILDS; ++i) {
        snprintf(file, sizeof file, "%s_%zu", name, i);
        builds.path[i] = test_path(dir, file);
        compile_program(compiler, builds.path[i].text, (const char *const[]){ source.text, flags[i][0], flags[i][1], nullptr });
    }
    return builds;
}

void expect_output(const char *compiler, const TestDir *dir, const char *name, const char *text, const char *out) {
    TestBuilds builds = compile_each_way(compiler, dir, name, text);
    for (size_t i = 0; i < TEST_BUILDS; ++i) {
        Result r = run_command_timeout((const char *const[]){ builds.path[i].text, nullptr }, 60);
        if (r.status != 0 || strcmp(r.out.data, out) != 0 || r.err.size != 0) {
            fprintf(stderr, "FAIL [test harness] %s on %s: exit %d, expected 0\nexpected: %s\nprinted: %s\n%s\n", name,
                    test_build_names[i], r.status, out, r.out.data, r.err.data);
            exit(1);
        }
        free_result(r);
    }
}

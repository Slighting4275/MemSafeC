#define _POSIX_C_SOURCE 200809L

#include "m13c/harness.h"

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

[[noreturn]] void fail_at(const char *file, int line, const char *check) {
    fprintf(stderr, "FAIL [test harness] %s:%d: %s\n", file, line, check);
    exit(1);
}

static Blob read_stream(FILE *file) {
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

static Result run_command_impl(const char *const argv[], unsigned seconds, int stdout_fd) {
    FILE *out = tmpfile(), *err = tmpfile();
    REQUIRE(out != nullptr && err != nullptr);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        int sink = stdout_fd < 0 ? fileno(out) : stdout_fd;
        if (dup2(sink, STDOUT_FILENO) < 0 || dup2(fileno(err), STDERR_FILENO) < 0) _exit(126);
        fclose(out);
        fclose(err);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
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
    Result result = { read_stream(out), read_stream(err),
                      timed_out ? 124 : WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status) };
    REQUIRE(fclose(out) == 0 && fclose(err) == 0);
    return result;
}

Result run_command_timeout(const char *const argv[], unsigned seconds) {
    return run_command_impl(argv, seconds, -1);
}

Result run_command(const char *const argv[]) {
    return run_command_timeout(argv, 0);
}

Result run_command_with_stdout(const char *const argv[], int stdout_fd) {
    return run_command_impl(argv, 90, stdout_fd);
}

void free_result(Result result) {
    free(result.out.data);
    free(result.err.data);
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

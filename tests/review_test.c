#define _XOPEN_SOURCE 700

#include "test_process.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void write_source(const char *path, const char *source) {
    FILE *file = fopen(path, "w");
    REQUIRE(file != nullptr);
    REQUIRE(fputs(source, file) >= 0);
    REQUIRE(fclose(file) == 0);
}

static void expect_source(const char *path, const char *expected) {
    FILE *file = fopen(path, "r");
    REQUIRE(file != nullptr);
    char contents[512];
    size_t size = fread(contents, 1, sizeof contents, file);
    REQUIRE(!ferror(file));
    REQUIRE(fclose(file) == 0);
    REQUIRE(size == strlen(expected));
    REQUIRE(memcmp(contents, expected, size) == 0);
}

typedef struct Terminal {
    int master;
    pid_t child;
    size_t length;
    char transcript[16384];
} Terminal;

static void start_build(Terminal *terminal, const char *compiler, const char *mode, const char *option,
                        const char *source, const char *output) {
    *terminal = (Terminal){ .master = posix_openpt(O_RDWR | O_NOCTTY) };
    REQUIRE(terminal->master >= 0);
    REQUIRE(grantpt(terminal->master) == 0);
    REQUIRE(unlockpt(terminal->master) == 0);
    char *slave_name = ptsname(terminal->master);
    REQUIRE(slave_name != nullptr);
    int slave = open(slave_name, O_RDWR | O_NOCTTY);
    REQUIRE(slave >= 0);
    terminal->child = fork();
    REQUIRE(terminal->child >= 0);
    if (terminal->child == 0) {
        close(terminal->master);
        if (dup2(slave, STDIN_FILENO) < 0 || dup2(slave, STDOUT_FILENO) < 0 || dup2(slave, STDERR_FILENO) < 0 ||
            setenv("TERM", "xterm", 1) != 0) _exit(126);
        close(slave);
        if (option == nullptr) execl(compiler, compiler, mode, "-o", output, source, (char *)nullptr);
        else execl(compiler, compiler, mode, option, "-o", output, source, (char *)nullptr);
        _exit(127);
    }
    close(slave);
}

static bool read_terminal(Terminal *terminal) {
    struct pollfd input = { .fd = terminal->master, .events = POLLIN };
    int ready;
    do { ready = poll(&input, 1, 15000); } while (ready < 0 && errno == EINTR);
    if (ready <= 0 || terminal->length + 1 >= sizeof terminal->transcript) {
        kill(terminal->child, SIGKILL);
        fputs(terminal->transcript, stderr);
        REQUIRE(ready > 0 && terminal->length + 1 < sizeof terminal->transcript);
    }
    ssize_t size = read(terminal->master, terminal->transcript + terminal->length,
                        sizeof terminal->transcript - terminal->length - 1);
    if (size == 0 || (size < 0 && errno == EIO)) return false;
    if (size < 0 && errno == EINTR) return true;
    REQUIRE(size > 0);
    terminal->length += (size_t)size;
    terminal->transcript[terminal->length] = '\0';
    return true;
}

static void wait_for_menu(Terminal *terminal) {
    while (strstr(terminal->transcript, "Reject suggestions") == nullptr) {
        if (!read_terminal(terminal)) {
            fputs(terminal->transcript, stderr);
            REQUIRE(false);
        }
    }
}

static void send_keys(Terminal *terminal, const char *keys) {
    size_t length = strlen(keys);
    while (length > 0) {
        ssize_t written = write(terminal->master, keys, length);
        if (written < 0 && errno == EINTR) continue;
        REQUIRE(written > 0);
        keys += written;
        length -= (size_t)written;
    }
}

static void finish_build(Terminal *terminal, int expected_status) {
    while (read_terminal(terminal)) {}
    REQUIRE(close(terminal->master) == 0);
    int status;
    REQUIRE(waitpid(terminal->child, &status, 0) == terminal->child);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != expected_status) fputs(terminal->transcript, stderr);
    REQUIRE(WIFEXITED(status) && WEXITSTATUS(status) == expected_status);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    const char *compiler = argv[1];
    static const char legacy[] = "int main(void) { __unsafe { return 0; } }\n";
    static const char checked[] = "int main(void) {  { return 0; } }\n";
    static const char raw_index[] = "int main(void) { int a = 7; int *p = &a; return p[0] == 7 ? 0 : 1; }\n";
    static const char dereference[] = "int main(void) { int a = 7; int *p = &a; return (*p) == 7 ? 0 : 1; }\n";
    static const char nullable[] = "int main(void) { int *_Nullable p = nullptr; return p[0]; }\n";
    static const char changed[] = "int main(void) { return 1; }\n";
    char directory[] = "build/review-test.XXXXXX";
    REQUIRE(mkdtemp(directory) != nullptr);
    char source[128], output[128], generated[128];
    snprintf(source, sizeof source, "%s/program.sc", directory);
    snprintf(output, sizeof output, "%s/program", directory);
    snprintf(generated, sizeof generated, "%s/program.c", directory);
    Terminal terminal;

    write_source(source, legacy);
    start_build(&terminal, compiler, "build", "--backend=native", source, output);
    wait_for_menu(&terminal);
    REQUIRE(strstr(terminal.transcript, "Remove the retired __unsafe keyword") != nullptr);
    send_keys(&terminal, "\033[B\r");
    finish_build(&terminal, 1);
    REQUIRE(strstr(terminal.transcript, "Suggestions rejected") != nullptr);
    expect_source(source, legacy);
    REQUIRE(access(output, F_OK) != 0);

    write_source(source, raw_index);
    start_build(&terminal, compiler, "build", "--backend=native", source, output);
    wait_for_menu(&terminal);
    if (strstr(terminal.transcript, "Use a checked dereference for index zero") == nullptr) {
        fputs(terminal.transcript, stderr);
        send_keys(&terminal, "\r");
        finish_build(&terminal, 1);
        REQUIRE(false);
    }
    send_keys(&terminal, "\033[B\033[A\r");
    finish_build(&terminal, 0);
    REQUIRE(strstr(terminal.transcript, "Suggestion applied") != nullptr);
    expect_source(source, dereference);
    REQUIRE(access(generated, F_OK) != 0);
    Result program = run_command_timeout((const char *const[]){ output, nullptr }, 10);
    REQUIRE(program.status == 0);
    free_result(program);
    REQUIRE(unlink(output) == 0);

    write_source(source, legacy);
    start_build(&terminal, compiler, "verify-filc", nullptr, source, output);
    wait_for_menu(&terminal);
    send_keys(&terminal, "\r");
    finish_build(&terminal, 0);
    expect_source(source, checked);
    program = run_command_timeout((const char *const[]){ output, nullptr }, 10);
    REQUIRE(program.status == 0);
    free_result(program);
    REQUIRE(unlink(output) == 0);
    REQUIRE(access(generated, F_OK) != 0);

    write_source(source, nullable);
    start_build(&terminal, compiler, "build", "--backend=native", source, output);
    wait_for_menu(&terminal);
    REQUIRE(strstr(terminal.transcript, "No source edit passed the safety checks") != nullptr);
    send_keys(&terminal, "\r");
    finish_build(&terminal, 1);
    expect_source(source, nullable);
    REQUIRE(access(output, F_OK) != 0);

    write_source(source, legacy);
    start_build(&terminal, compiler, "build", "--backend=native", source, output);
    wait_for_menu(&terminal);
    write_source(source, changed);
    send_keys(&terminal, "\r");
    finish_build(&terminal, 1);
    REQUIRE(strstr(terminal.transcript, "Suggestion could not be applied") != nullptr);
    expect_source(source, changed);
    REQUIRE(access(output, F_OK) != 0);

    write_source(source, legacy);
    start_build(&terminal, compiler, "build", "--no-review", source, output);
    finish_build(&terminal, 1);
    REQUIRE(strstr(terminal.transcript, "SC0241") != nullptr);
    REQUIRE(strstr(terminal.transcript, "Reject suggestions") == nullptr);
    Result noninteractive = run_command_timeout(
        (const char *const[]){ compiler, "build", "-o", output, source, nullptr }, 10);
    REQUIRE(noninteractive.status == 1);
    REQUIRE(strstr(noninteractive.err.data, "SC0241") != nullptr);
    REQUIRE(strstr(noninteractive.err.data, "Reject suggestions") == nullptr);
    free_result(noninteractive);
    expect_source(source, legacy);
    REQUIRE(access(output, F_OK) != 0);
    REQUIRE(access(generated, F_OK) != 0);

    REQUIRE(unlink(source) == 0);
    REQUIRE(rmdir(directory) == 0);
    puts("PASS terminal safety review applies and resumes on both backends, rejects, and protects changed sources");
    return 0;
}

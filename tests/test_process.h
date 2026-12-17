#ifndef SC_TEST_PROCESS_H
#define SC_TEST_PROCESS_H

/* Child processes for the Fil-C test runners: run a command, capture its
 * stdout and stderr in temporary files (no pipe deadlock on large output),
 * and report its exit status, or minus the signal that ended it. */

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct Blob {
    char *data; /* NUL-terminated */
    size_t size;
} Blob;

typedef struct Result {
    Blob out, err;
    int status; /* exit code; -signal; 124 on timeout; 127 exec failed; 126 setup failed */
    Blob raw_err; /* Original stderr if recognized launcher diagnostics were separated. */
} Result;

typedef struct RunOptions {
    const char *cwd;             /* run in this directory when non-null */
    unsigned seconds;            /* kill after this many seconds; 0 waits forever */
    unsigned long address_limit; /* legacy launcher RLIMIT_AS, or 0 to leave unchanged */
    bool null_stdin;             /* read stdin from /dev/null instead of inheriting it */
    bool stdout_to_fd;           /* send stdout to stdout_fd instead of capturing it */
    int stdout_fd;
} RunOptions;

typedef enum TestRunner {
    TEST_RUN_DIRECT,
    TEST_RUN_QEMU_A64,
    TEST_RUN_QEMU_X64_MAX,
    TEST_RUN_WINE,
    TEST_RUN_FILC,
} TestRunner;

[[noreturn]] void fail_at(const char *file, int line, const char *check);
#define REQUIRE(check) do { if (!(check)) fail_at(__FILE__, __LINE__, #check); } while (0)

Result run_command_options(const char *const argv[], RunOptions options);
Result run_command(const char *const argv[]);
Result run_command_timeout(const char *const argv[], unsigned seconds);
Result run_command_with_stdout(const char *const argv[], int stdout_fd);
Result run_target(TestRunner runner, const char *const argv[], RunOptions options);
int target_trap_status(TestRunner runner);
const char *target_trap_message(TestRunner runner);
void free_result(Result result);
Blob read_file(const char *path);
void write_file(const char *path, const char *text);
/* Output of a command that must exit 0 with empty stderr; fails the test otherwise. */
Blob command_output(const char *const argv[]);
/* Runs a command with this process's stdin and stderr; returns its status. */
int run_command_inherit(const char *const argv[], int stdout_fd); /* stdout_fd < 0 inherits stdout */

#endif

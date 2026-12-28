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
    unsigned seconds;            /* kill after this many seconds; 0 waits forever, but not for Wine */
    unsigned long address_limit; /* legacy launcher RLIMIT_AS, or 0 to leave unchanged */
    unsigned long file_limit;    /* RLIMIT_FSIZE with SIGXFSZ ignored, or 0; also limits captured output */
    bool null_stdin;             /* read stdin from /dev/null instead of inheriting it */
    const char *stdin_path;      /* read stdin from this file */
    bool stdout_to_fd;           /* send stdout to stdout_fd instead of capturing it */
    int stdout_fd;
    const char *stdout_path;     /* write stdout or stderr to this file instead of capturing it */
    const char *stderr_path;
    bool close_stdio;            /* start with descriptors 0, 1 and 2 closed; nothing is captured */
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
/* Everything written to file so far, from its start. */
Blob read_stream(FILE *file);
Blob read_file(const char *path);
void write_file(const char *path, const char *text);
/* Output of a command that must exit 0 with empty stderr; fails the test otherwise. */
Blob command_output(const char *const argv[]);
/* Runs a command with this process's stdin and stderr; returns its status. */
int run_command_inherit(const char *const argv[], int stdout_fd); /* stdout_fd < 0 inherits stdout */

/* A new private directory under build/tests, for example "build/tests/name.a1B2c3". */
typedef struct TestDir { char path[128]; } TestDir;
typedef struct TestPath { char text[256]; } TestPath;
TestDir make_test_dir(const char *name);
TestPath test_path(const TestDir *dir, const char *file);
/* Deletes the directory and the files in it; the test fails if it holds a directory. */
void remove_test_dir(const TestDir *dir);

/* Runs `compiler build --no-review -o out args...`; args are flags and sources, null-terminated.
 * A failed build fails the test with the compiler's messages. */
void compile_program(const char *compiler, const char *out, const char *const args[]);

/* The ways to compile a program for this machine: filcc, native, and native with every bounds
 * check. They must all give one result. */
static constexpr size_t TEST_BUILDS = 3;
typedef struct TestBuilds { TestPath path[TEST_BUILDS]; } TestBuilds;
extern const char *const test_build_names[TEST_BUILDS];

/* Writes text to <name>.sc in dir and compiles it in each way. */
TestBuilds compile_each_way(const char *compiler, const TestDir *dir, const char *name, const char *text);

/* Compiles text in each way, runs it, and fails the test unless each run ends with status 0, prints
 * out and leaves stderr empty. */
void expect_output(const char *compiler, const TestDir *dir, const char *name, const char *text, const char *out);

#endif

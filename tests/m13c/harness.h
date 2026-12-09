#ifndef SC_M13_HARNESS_H
#define SC_M13_HARNESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define FP_WORK "build/m13c"
#define FP_OPT_IN "--fp-reassociate"
#define FP_PATH_SIZE 256

typedef struct Blob {
    char *data;
    size_t size;
} Blob;

typedef struct Result {
    Blob out, err;
    int status;
} Result;

typedef struct NativeTarget {
    const char *name, *target, *cpu;
    bool arm, avx;
} NativeTarget;

extern const NativeTarget targets[4];
extern const char *compiler;

[[noreturn]] void fail_at(const char *file, int line, const char *check);
#define REQUIRE(check) do { if (!(check)) fail_at(__FILE__, __LINE__, #check); } while (0)

Blob read_file(const char *path);
void write_file(const char *path, const char *text);
Result run_command(const char *const argv[]);
Result run_command_timeout(const char *const argv[], unsigned seconds);
Result run_command_with_stdout(const char *const argv[], int stdout_fd);
void free_result(Result result);
Blob command_output(const char *const argv[]);
void native_build(const char *output, const char *source, const NativeTarget *target,
                  bool reassociate, bool debug);
void check_encodings(void);
void check_avx_boundaries(const char *binary);
void check_fp_debug(void);
void check_integer_baseline(const char *baseline);
void check_narrow_wav(void);

#endif

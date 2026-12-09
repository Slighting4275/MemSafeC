#ifndef SC_M13_HARNESS_H
#define SC_M13_HARNESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define FP_WORK "build/m13c"
#define FP_OPT_IN "--fp-reassociate"
#define FP_PATH_SIZE 256

#include "../test_process.h"

typedef struct NativeTarget {
    const char *name, *target, *cpu;
    bool arm, avx;
} NativeTarget;

extern const NativeTarget targets[4];
extern const char *compiler;


Blob read_file(const char *path);
void write_file(const char *path, const char *text);
void native_build(const char *output, const char *source, const NativeTarget *target,
                  bool reassociate, bool debug);
void check_encodings(void);
void check_avx_boundaries(const char *binary);
void check_fp_debug(void);
void check_integer_baseline(const char *baseline);
void check_narrow_wav(void);

#endif

#ifndef SC_DRIVER_OPTIONS_H
#define SC_DRIVER_OPTIONS_H

/*
 * The command line: parsing, the usage text and every cross-option rule.
 * main.c receives a validated ScDriverOptions and never inspects argv.
 */

#include "common/target.h"

#include <stdint.h>
#include <stdio.h>

typedef enum ScCommand : uint8_t {
    SC_CMD_NONE = 0,
    SC_CMD_CHECK,
    SC_CMD_BUILD,
    SC_CMD_EMIT_C,
    SC_CMD_EMIT_LL,
    SC_CMD_BINDGEN,
    SC_CMD_VERIFY_FILC,
} ScCommand;

/* --backend=: filcc (default), native, or any other value names the C compiler
 * Backend A runs (cc, clang, gcc ...). */
typedef enum ScBackend : uint8_t { SC_BACKEND_FILCC, SC_BACKEND_NATIVE, SC_BACKEND_CC } ScBackend;

static constexpr size_t SC_MAX_INPUTS = 64;
static constexpr size_t SC_MAX_INCLUDE_DIRS = 32;
static constexpr size_t SC_MAX_LINK_OBJS = 16;

typedef struct ScDriverOptions {
    ScCommand command;
    const char *command_name;
    const char *inputs[SC_MAX_INPUTS];
    size_t input_count;
    const char *output_path; /* Null when -o is absent. */
    ScBackend backend;
    const char *c_compiler; /* The C compiler for SC_BACKEND_CC. */
    ScTargetInfo target;    /* With --cpu-features applied. */
    const char *include_dirs[SC_MAX_INCLUDE_DIRS];
    size_t include_dir_count;
    const char *link_objs[SC_MAX_LINK_OBJS];
    size_t link_obj_count;
    bool trap_overflow;
    bool fp_reassociate;
    bool debug_info;
    bool werror;
    bool dump_layouts;
    uint32_t recursion_limit;
} ScDriverOptions;

/* Parses argv. Returns -1 when compilation should proceed with *options;
 * otherwise the process exit status, after writing help or the version to out
 * or an error (with an SC00xx code) to err. */
int sc_driver_parse(int argc, char *const argv[], ScDriverOptions *options, FILE *out, FILE *err);

#endif /* SC_DRIVER_OPTIONS_H */

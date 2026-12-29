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
    SC_CMD_PKG,
} ScCommand;

typedef enum ScPkgSubcmd : uint8_t {
    SC_PKG_NONE = 0,
    SC_PKG_INIT,
    SC_PKG_FETCH,
    SC_PKG_VERIFY,
    SC_PKG_CHECK,
    SC_PKG_BUILD,
    SC_PKG_PACK,
    SC_PKG_TREE,
    SC_PKG_AUDIT,
    SC_PKG_ADD,
    SC_PKG_UPDATE,
    SC_PKG_REGISTRY_INIT,
    SC_PKG_REGISTRY_ADD,
    SC_PKG_REGISTRY_YANK,
    SC_PKG_REGISTRY_VERIFY,
    SC_PKG_REGISTRY_SITE,
} ScPkgSubcmd;

/* --backend=: filcc (default), native, or any other value names the C compiler
 * Backend A runs (cc, clang, gcc ...). */
typedef enum ScBackend : uint8_t { SC_BACKEND_FILCC, SC_BACKEND_NATIVE, SC_BACKEND_CC } ScBackend;

static constexpr size_t SC_MAX_INPUTS = 4096;
static constexpr size_t SC_MAX_INCLUDE_DIRS = 4096;
static constexpr size_t SC_MAX_LINK_OBJS = 16;

typedef struct ScDriverOptions {
    ScCommand command;
    const char *command_name;
    ScPkgSubcmd pkg_subcmd;
    bool pkg_init_lib;
    bool pkg_locked;
    bool pkg_allow_file_url;
    bool pkg_yank_undo;
    const char *pkg_name;
    const char *pkg_bin;
    const char *pkg_dir;
    const char *pkg_registry;
    const char *pkg_version;
    const char *pkg_dep_path;
    const char *pkg_dl_template;
    const char *pkg_tarballs_dir;
    bool backend_explicit;
    bool trap_overflow_explicit;
    bool werror_explicit;
    const char **inputs;
    size_t input_count;
    size_t input_cap;
    const char *output_path; /* Null when -o is absent. */
    bool emit_library;       /* emit-c --lib: a unit to link into another C program, without main. */
    const char *library_header_path; /* emit-c --lib-header=: null when absent. */
    const char *library_root_dir;     /* Borrowed --lib-root=DIR, or null for legacy TU names. */
    const char *library_exports_path; /* Borrowed --lib-exports=FILE, or null for all definitions. */
    const char *library_split_dir;    /* Borrowed --lib-split=DIR, or null for a single unit. */
    ScBackend backend;
    const char *c_compiler; /* The C compiler for SC_BACKEND_CC. */
    ScTargetInfo target;    /* With --cpu-features applied. */
    const char **include_dirs;
    size_t include_dir_count;
    size_t include_dir_cap;
    bool trap_overflow;
    bool fp_reassociate;
    bool retain_bounds_checks;
    bool debug_info;
    bool werror;
    bool dump_layouts;
    bool no_review;
    uint32_t recursion_limit;
} ScDriverOptions;

/* Parses argv. Returns -1 when compilation should proceed with *options (caller
 * must release dynamic arrays with sc_driver_options_destroy); otherwise the
 * process exit status (with any temporary allocations already released), after
 * writing help or the version to out or an error (with an SC00xx code) to err. */
int sc_driver_parse(int argc, char *const argv[], ScDriverOptions *options, FILE *out, FILE *err);

/* Releases heap-allocated input and include-directory arrays inside *options. */
void sc_driver_options_destroy(ScDriverOptions *options);

#endif /* SC_DRIVER_OPTIONS_H */

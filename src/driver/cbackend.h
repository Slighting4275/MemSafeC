#ifndef SC_DRIVER_CBACKEND_H
#define SC_DRIVER_CBACKEND_H

/*
 * Backend A: emit C23 for a checked program and build it with a C compiler.
 * sc_cbackend_command is pure, so the compiler command can be tested without
 * running anything.
 */

#include "codegen/emit_c23.h"
#include "driver/frontend.h"
#include "driver/options.h"

static constexpr size_t SC_MAX_FILC_BRIDGE_UNITS = 256;
static constexpr size_t SC_MAX_FILC_BRIDGE_INCLUDES = 64;
static constexpr size_t SC_MAX_FILC_SYS_LIBS = 16;

/* Internal-only description of one [filc_c] C source compiled by /opt/fil/bin/filcc
 * with strictly package-private include directories. Never exposed on the CLI. */
typedef struct ScFilcBridgeUnit {
    const char *c_source;
    const char *const *c_include_dirs;
    size_t c_include_dir_count; /* At most SC_MAX_FILC_BRIDGE_INCLUDES. */
    uint32_t package;           /* The package whose ABI header applies, as in ScFilcBridgeAbi.tu_packages. */
} ScFilcBridgeUnit;

typedef struct ScCBackendOptions {
    const char *compiler;     /* Run through PATH unless it holds a slash. */
    bool filc;                /* filcc: always warns as errors. */
    bool warnings_as_errors;  /* Pass -Wall -Wextra -Werror (SC_BACKEND_WERROR=1). */
    bool trap_overflow;
    bool debug_info;
    const char *output_path;
    const char *const *include_dirs;
    size_t include_dir_count; /* At most SC_MAX_INCLUDE_DIRS. */
    const char *const *link_objs;
    size_t link_obj_count;    /* At most SC_MAX_LINK_OBJS. */
    /* Internal-only [filc_c] bridge compilation units and allowlisted system libs. */
    const ScFilcBridgeAbi *filc_bridge_abi; /* Required when there are bridge units. */
    const ScFilcBridgeUnit *filc_bridge_units;
    size_t filc_bridge_unit_count; /* At most SC_MAX_FILC_BRIDGE_UNITS. */
    const char *const *filc_sys_libs;
    size_t filc_sys_lib_count;     /* At most SC_MAX_FILC_SYS_LIBS. */
} ScCBackendOptions;

/* The compiler and 8 flags (-std, -O2, -fwrapv, -g, -Wall, -Wextra, -Werror,
 * -Wno-unused-function),
 * 2 runtime -I, the user -I, then -o, the output and the C file, then link objects. */
static constexpr size_t SC_CC_MAX_ARGS = 9 + 2 + SC_MAX_INCLUDE_DIRS + 3 + SC_MAX_LINK_OBJS;
static constexpr size_t SC_CC_INCLUDE_ARG_MAX = 4200;

typedef struct ScCCommand {
    char **argv;            /* Null-terminated, heap-allocated. */
    size_t argc;
    size_t arg_cap;
    char **include_args;    /* Owned "-I..." strings, heap-allocated. */
    size_t include_arg_count;
    char **lib_args;        /* Owned "-l..." strings, heap-allocated. */
    size_t lib_arg_count;
} ScCCommand;

/* Strict static allowlist for [filc_c].filc_sys_libs ("m", "z", "pthread"). */
bool sc_cbackend_valid_sys_lib(const char *lib);

/* Fills *command with the compiler invocation for c_path, using the runtime
 * headers under runtime_root. Caller must release *command with
 * sc_ccommand_destroy when done (on failure *command is already clean).
 * Returns false if an argument does not fit. */
[[nodiscard]] bool sc_cbackend_command(const ScCBackendOptions *options, const char *runtime_root,
                                       const char *c_path, ScCCommand *command);

/* Releases heap-allocated buffers owned by *command. */
void sc_ccommand_destroy(ScCCommand *command);

/* Locates include/safec23.h and stdlib/: $SAFEC23_HOME, else the directory
 * holding the compiler binary or up to two parents (or their share/safec23),
 * else the current directory. */
void sc_cbackend_runtime_root(char *out, size_t size);

/* Compiles each [filc_c] bridge .c source independently with /opt/fil/bin/filcc
 * into a private mkdtemp directory (cleaned up unconditionally) during
 * `pkg check`. Each source is force-included with its package's generated
 * sc_filc_bridge.h, so a definition that disagrees with its
 * [[sc::filc_extern]] prototype fails to compile. */
[[nodiscard]] bool sc_cbackend_check_filc_bridges(ScDiagEngine *diag,
                                                  const ScFilcBridgeAbi *abi,
                                                  const ScFilcBridgeUnit *units,
                                                  size_t unit_count,
                                                  const char *const *sys_libs,
                                                  size_t sys_lib_count);

/* Writes the C to a private mkdtemp directory under $TMPDIR (or /tmp), runs the C
 * compiler on it and removes the directory on every path, so nothing but the
 * program is left. Reports SC0006 or SC0801 through fe's diagnostics. fe must
 * have reached SC_STAGE_CHECKED. */
[[nodiscard]] bool sc_cbackend_build(ScFrontend *fe, const ScCBackendOptions *options);

#endif /* SC_DRIVER_CBACKEND_H */

#ifndef SC_DRIVER_CBACKEND_H
#define SC_DRIVER_CBACKEND_H

/*
 * Backend A: emit C23 for a checked program and build it with a C compiler.
 * sc_cbackend_command is pure, so the compiler command can be tested without
 * running anything.
 */

#include "driver/frontend.h"
#include "driver/options.h"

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
} ScCBackendOptions;

/* The compiler and 8 flags (-std, -O2, -fwrapv, -g, -Wall, -Wextra, -Werror,
 * -Wno-unused-function),
 * 2 runtime -I, the user -I, then -o, the output and the C file, then link objects. */
static constexpr size_t SC_CC_MAX_ARGS = 9 + 2 + SC_MAX_INCLUDE_DIRS + 3 + SC_MAX_LINK_OBJS;

typedef struct ScCCommand {
    char *argv[SC_CC_MAX_ARGS + 1]; /* Null-terminated. */
    size_t argc;
    char include_args[SC_MAX_INCLUDE_DIRS + 2][4200];
} ScCCommand;

/* Fills *command with the compiler invocation for c_path, using the runtime
 * headers under runtime_root. Returns false if an argument does not fit. */
[[nodiscard]] bool sc_cbackend_command(const ScCBackendOptions *options, const char *runtime_root,
                                       const char *c_path, ScCCommand *command);

/* Locates include/safec23.h and stdlib/: $SAFEC23_HOME, else the directory
 * holding the compiler binary or up to two parents (or their share/safec23),
 * else the current directory. */
void sc_cbackend_runtime_root(char *out, size_t size);

/* Writes <output>.c and runs the C compiler on it. Reports SC0006 or SC0801
 * through fe's diagnostics. fe must have reached SC_STAGE_CHECKED. */
[[nodiscard]] bool sc_cbackend_build(ScFrontend *fe, const ScCBackendOptions *options);

#endif /* SC_DRIVER_CBACKEND_H */

#define _POSIX_C_SOURCE 200809L

#include "driver/cbackend.h"

#include "codegen/emit_c23.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static bool sc_dir_has_runtime(const char *root) {
    char probe[4096];
    struct stat st;
    snprintf(probe, sizeof probe, "%s/include/safec23.h", root);
    return stat(probe, &st) == 0;
}

void sc_cbackend_runtime_root(char *out, size_t n) {
    const char *env = getenv("SAFEC23_HOME");
    if (env != nullptr && env[0] != '\0' && sc_dir_has_runtime(env)) {
        snprintf(out, n, "%s", env);
        return;
    }
    char exe[4096] = {};
    ssize_t len = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (len > 0) {
        exe[len] = '\0';
        for (int up = 0; up < 3; ++up) {
            char *slash = strrchr(exe, '/');
            if (slash == nullptr) break;
            *slash = '\0';
            if (exe[0] != '\0' && sc_dir_has_runtime(exe)) {
                snprintf(out, n, "%s", exe);
                return;
            }
            char share[4096];
            snprintf(share, sizeof share, "%s/share/safec23", exe);
            if (sc_dir_has_runtime(share)) {
                snprintf(out, n, "%s", share);
                return;
            }
        }
    }
    snprintf(out, n, ".");
}

void sc_ccommand_destroy(ScCCommand *command) {
    if (command == nullptr) return;
    if (command->include_args != nullptr) {
        for (size_t i = 0; i < command->include_arg_count; ++i) {
            free(command->include_args[i]);
        }
        free(command->include_args);
    }
    free(command->argv);
    *command = (ScCCommand){};
}

static bool sc_command_push(ScCCommand *command, const char *arg) {
    if (command->argc >= command->arg_cap) return false;
    command->argv[command->argc++] = (char *)arg;
    command->argv[command->argc] = nullptr;
    return true;
}

static bool sc_command_include(ScCCommand *command, size_t slot, const char *dir, const char *suffix) {
    int n = snprintf(nullptr, 0, "-I%s%s", dir, suffix);
    if (n < 0 || (size_t)n >= SC_CC_INCLUDE_ARG_MAX) return false;
    char *buf = malloc((size_t)n + 1);
    if (buf == nullptr) abort();
    snprintf(buf, (size_t)n + 1, "-I%s%s", dir, suffix);
    command->include_args[slot] = buf;
    if (slot >= command->include_arg_count) command->include_arg_count = slot + 1;
    return sc_command_push(command, buf);
}

bool sc_cbackend_command(const ScCBackendOptions *o, const char *runtime_root, const char *c_path,
                         ScCCommand *command) {
    *command = (ScCCommand){};
    if (o->include_dir_count > SC_MAX_INCLUDE_DIRS || o->link_obj_count > SC_MAX_LINK_OBJS) return false;
    size_t cap = 9 + 2 + o->include_dir_count + 3 + o->link_obj_count;
    command->argv = calloc(cap + 1, sizeof(*command->argv));
    command->include_args = calloc(o->include_dir_count + 2, sizeof(*command->include_args));
    if (command->argv == nullptr || command->include_args == nullptr) abort();
    command->arg_cap = cap;
    /* M5c: --trap-overflow checks are explicit SC_OVF_* calls in the emitted C
     * (GCC's -ftrapv misses some multiplications), so wrap semantics are
     * always requested for everything else. */
    bool ok = sc_command_push(command, o->compiler) && sc_command_push(command, "-std=c23") &&
              sc_command_push(command, "-O2") && sc_command_push(command, "-fwrapv");
    if (ok && o->debug_info) ok = sc_command_push(command, "-g");
    if (ok && (o->filc || o->warnings_as_errors)) {
        ok = sc_command_push(command, "-Wall") && sc_command_push(command, "-Wextra") &&
             sc_command_push(command, "-Werror") &&
             /* A static function nothing calls is valid Safe C23. */
             sc_command_push(command, "-Wno-unused-function");
    }
    ok = ok && sc_command_include(command, 0, runtime_root, "/include") &&
         sc_command_include(command, 1, runtime_root, "/stdlib");
    for (size_t i = 0; ok && i < o->include_dir_count; ++i) {
        ok = sc_command_include(command, 2 + i, o->include_dirs[i], "");
    }
    ok = ok && sc_command_push(command, "-o") && sc_command_push(command, o->output_path) &&
         sc_command_push(command, c_path);
    for (size_t i = 0; ok && i < o->link_obj_count; ++i) ok = sc_command_push(command, o->link_objs[i]);
    if (!ok) sc_ccommand_destroy(command);
    return ok;
}

/* M5c: run a program with an argv vector (no shell), returning its exit status. */
static int sc_run_argv(char *const argv[]) {
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "error[SC0801]: cannot execute '%s'\n", argv[0]);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -1;
}

bool sc_cbackend_build(ScFrontend *fe, const ScCBackendOptions *o) {
    if (!o->filc || !o->compiler || strcmp(o->compiler, "/opt/fil/bin/filcc")) {
        sc_diag_error(&fe->diag, "SC0801", sc_span_make(SC_FILE_NONE, 0, 0),
                      "Fil-C policy requires --backend=filcc or --backend=native");
        return false;
    }
    const ScSpan nowhere = sc_span_make(SC_FILE_NONE, 0, 0);
    char c_path[512] = {};
    snprintf(c_path, sizeof(c_path), "%s.c", o->output_path);
    FILE *cfp = fopen(c_path, "wb");
    if (cfp == nullptr) {
        sc_diag_error(&fe->diag, "SC0006", nowhere, "failed to write intermediate C23 file");
        return false;
    }
    const ScEmitOptions emit = { .trap_overflow = o->trap_overflow };
    (void)sc_emit_c23(&fe->intern, &fe->sema, &fe->tu, &emit, cfp);
    fclose(cfp);

    char root[4096] = {};
    sc_cbackend_runtime_root(root, sizeof root);
    ScCCommand command = {};
    bool ok = sc_cbackend_command(o, root, c_path, &command);
    if (!ok) {
        sc_diag_error(&fe->diag, "SC0801", nowhere, "backend C23 compiler command does not fit its limits");
    } else if (sc_run_argv(command.argv) != 0) {
        sc_diag_error(&fe->diag, "SC0801", nowhere, "backend C23 compiler failed");
        ok = false;
    }
    sc_ccommand_destroy(&command);
    return ok;
}

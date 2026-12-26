#define _XOPEN_SOURCE 700

#include "driver/cbackend.h"

#include "codegen/emit_c23.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static constexpr char SC_FILCC_PATH[] = "/opt/fil/bin/filcc";

bool sc_cbackend_valid_sys_lib(const char *lib) {
    if (lib == nullptr) return false;
    return strcmp(lib, "m") == 0 ||
           strcmp(lib, "z") == 0 ||
           strcmp(lib, "pthread") == 0;
}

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
    if (command->lib_args != nullptr) {
        for (size_t i = 0; i < command->lib_arg_count; ++i) {
            free(command->lib_args[i]);
        }
        free(command->lib_args);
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

static bool sc_command_lib(ScCCommand *command, size_t slot, const char *lib) {
    if (!sc_cbackend_valid_sys_lib(lib)) return false;
    int n = snprintf(nullptr, 0, "-l%s", lib);
    if (n < 0 || (size_t)n >= 64) return false;
    char *buf = malloc((size_t)n + 1);
    if (buf == nullptr) abort();
    snprintf(buf, (size_t)n + 1, "-l%s", lib);
    command->lib_args[slot] = buf;
    if (slot >= command->lib_arg_count) command->lib_arg_count = slot + 1;
    return sc_command_push(command, buf);
}

static bool sc_cbackend_command_impl(const ScCBackendOptions *o, const char *runtime_root, const char *c_path,
                                     const char *debug_prefix_map,
                                     const char *const *bridge_objs, size_t bridge_obj_count,
                                     ScCCommand *command) {
    *command = (ScCCommand){};
    if (o->include_dir_count > SC_MAX_INCLUDE_DIRS ||
        o->link_obj_count > SC_MAX_LINK_OBJS ||
        bridge_obj_count > SC_MAX_FILC_BRIDGE_UNITS ||
        o->filc_sys_lib_count > SC_MAX_FILC_SYS_LIBS) {
        return false;
    }
    size_t cap = 10 + 2 + o->include_dir_count + 3 + o->link_obj_count + bridge_obj_count + o->filc_sys_lib_count;
    command->argv = calloc(cap + 1, sizeof(*command->argv));
    command->include_args = calloc(o->include_dir_count + 2, sizeof(*command->include_args));
    if (o->filc_sys_lib_count > 0) {
        command->lib_args = calloc(o->filc_sys_lib_count, sizeof(*command->lib_args));
        if (command->lib_args == nullptr) abort();
    }
    if (command->argv == nullptr || command->include_args == nullptr) abort();
    command->arg_cap = cap;
    /* M5c: --trap-overflow checks are explicit SC_OVF_* calls in the emitted C
     * (GCC's -ftrapv misses some multiplications), so wrap semantics are
     * always requested for everything else. */
    bool ok = sc_command_push(command, o->compiler) && sc_command_push(command, "-std=c23") &&
              sc_command_push(command, "-O2") && sc_command_push(command, "-fwrapv");
    if (ok && o->debug_info) ok = sc_command_push(command, "-g");
    if (ok && debug_prefix_map != nullptr) ok = sc_command_push(command, debug_prefix_map);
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
    for (size_t i = 0; ok && i < bridge_obj_count; ++i) ok = sc_command_push(command, bridge_objs[i]);
    for (size_t i = 0; ok && i < o->filc_sys_lib_count; ++i) {
        ok = sc_command_lib(command, i, o->filc_sys_libs[i]);
    }
    if (!ok) sc_ccommand_destroy(command);
    return ok;
}

bool sc_cbackend_command(const ScCBackendOptions *o, const char *runtime_root, const char *c_path,
                         ScCCommand *command) {
    return sc_cbackend_command_impl(o, runtime_root, c_path, nullptr, nullptr, 0, command);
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
    pid_t wp;
    do wp = waitpid(pid, &status, 0); while (wp < 0 && errno == EINTR);
    if (wp < 0) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -1;
}

/* A build's intermediates, the program's C23 and any bridge objects, live in
 * one private directory that sc_cleanup_build_tmp removes on every path. */
static bool sc_build_tmp_create(ScDiagEngine *diag, char tmp_dir[PATH_MAX]) {
    const char *base = getenv("TMPDIR");
    if (base == nullptr || base[0] != '/') base = "/tmp";
    int n = snprintf(tmp_dir, PATH_MAX, "%s/safec23-build-XXXXXX", base);
    if (n > 0 && n < PATH_MAX && mkdtemp(tmp_dir) != nullptr) return true;
    sc_diag_error(diag, "SC0801", sc_span_make(SC_FILE_NONE, 0, 0),
                  "failed to create a private temporary directory; check TMPDIR");
    return false;
}

static void sc_free_bridge_objs(char **obj_paths, size_t count) {
    if (obj_paths == nullptr) return;
    for (size_t i = 0; i < count; ++i) {
        if (obj_paths[i] == nullptr) continue;
        (void)unlink(obj_paths[i]);
        free(obj_paths[i]);
    }
    free(obj_paths);
}

static void sc_cleanup_build_tmp(const char *tmp_dir, char **obj_paths, size_t count) {
    sc_free_bridge_objs(obj_paths, count);
    (void)rmdir(tmp_dir);
}

/* One package's generated ABI header. Only the package being compiled has its
 * directory on disk, so no bridge can reach another package's header. */
typedef struct ScBridgeHeader {
    char dir[PATH_MAX];
    char path[PATH_MAX];
} ScBridgeHeader;

static void sc_bridge_header_remove(ScBridgeHeader *header) {
    if (header->path[0] != '\0') (void)unlink(header->path);
    if (header->dir[0] != '\0') (void)rmdir(header->dir);
    *header = (ScBridgeHeader){};
}

/* Writes <tmp_dir>/abi_<package>/sc_filc_bridge.h, sealed read-only. */
static bool sc_bridge_header_create(const ScFilcBridgeAbi *abi, uint32_t package, const char *tmp_dir,
                                    ScBridgeHeader *header) {
    *header = (ScBridgeHeader){};
    char dir[PATH_MAX], path[PATH_MAX];
    int dn = snprintf(dir, sizeof dir, "%s/abi_%u", tmp_dir, (unsigned)package);
    if (dn <= 0 || (size_t)dn >= sizeof dir) return false;
    int pn = snprintf(path, sizeof path, "%s/sc_filc_bridge.h", dir);
    if (pn <= 0 || (size_t)pn >= sizeof path) return false;
    if (mkdir(dir, 0700) != 0) return false;
    memcpy(header->dir, dir, (size_t)dn + 1);
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    memcpy(header->path, path, (size_t)pn + 1);
    FILE *fp = fdopen(fd, "wb");
    if (fp == nullptr) {
        (void)close(fd);
        return false;
    }
    bool ok = sc_emit_filc_bridge_header(abi, package, fp) && fflush(fp) == 0 && fchmod(fd, 0444) == 0;
    return fclose(fp) == 0 && ok;
}

/* /opt/fil/bin/filcc -std=c23 -O2 -Wall -Wextra -Werror=incompatible-pointer-types [-g] -c <c_source>
 * -include <header> -I<header dir> -I<dirs...> -o <obj>
 * The generated header comes first either way, so a source that never
 * includes it is still checked against its package's prototypes. */
static bool sc_compile_bridge_unit(const ScFilcBridgeUnit *u, const char *canon_src, const ScBridgeHeader *header,
                                   bool debug_info, const char *obj_path) {
    size_t argv_cap = 14 + u->c_include_dir_count;
    char **argv = calloc(argv_cap + 1, sizeof(*argv));
    char **inc_args = calloc(u->c_include_dir_count + 1, sizeof(*inc_args));
    if (argv == nullptr || inc_args == nullptr) abort();

    size_t argc = 0;
    argv[argc++] = (char *)SC_FILCC_PATH;
    argv[argc++] = (char *)"-std=c23";
    argv[argc++] = (char *)"-O2";
    argv[argc++] = (char *)"-Wall";
    argv[argc++] = (char *)"-Wextra";
    argv[argc++] = (char *)"-Werror=incompatible-pointer-types";
    if (debug_info) argv[argc++] = (char *)"-g";
    argv[argc++] = (char *)"-c";
    argv[argc++] = (char *)canon_src;
    argv[argc++] = (char *)"-include";
    argv[argc++] = (char *)header->path;

    bool args_ok = true;
    for (size_t j = 0; j <= u->c_include_dir_count; ++j) {
        const char *dir = j == 0 ? header->dir : u->c_include_dirs[j - 1];
        if (dir == nullptr || dir[0] == '\0' || dir[0] == '-' || dir[0] == '@') {
            args_ok = false;
            break;
        }
        char canon_dir[PATH_MAX];
        const char *resolved_dir = realpath(dir, canon_dir) != nullptr ? canon_dir : dir;
        if (resolved_dir[0] != '/') {
            args_ok = false;
            break;
        }
        int in = snprintf(nullptr, 0, "-I%s", resolved_dir);
        if (in < 0 || (size_t)in >= SC_CC_INCLUDE_ARG_MAX) {
            args_ok = false;
            break;
        }
        inc_args[j] = malloc((size_t)in + 1);
        if (inc_args[j] == nullptr) abort();
        snprintf(inc_args[j], (size_t)in + 1, "-I%s", resolved_dir);
        argv[argc++] = inc_args[j];
    }
    argv[argc++] = (char *)"-o";
    argv[argc++] = (char *)obj_path;
    argv[argc] = nullptr;

    int rc = args_ok ? sc_run_argv(argv) : -1;
    for (size_t j = 0; j <= u->c_include_dir_count; ++j) free(inc_args[j]);
    free(inc_args);
    free(argv);
    return rc == 0;
}

/* Compiles each [filc_c] bridge .c source independently using pinned
 * /opt/fil/bin/filcc with ONLY its own package-private c_include_dirs and
 * generated ABI header into ephemeral object files inside a private mkdtemp
 * directory. */
static bool sc_compile_filc_bridges(ScDiagEngine *diag,
                                    const ScFilcBridgeAbi *abi,
                                    const ScFilcBridgeUnit *units,
                                    size_t unit_count,
                                    bool debug_info,
                                    const char *tmp_dir,
                                    char ***out_obj_paths) {
    const ScSpan nowhere = sc_span_make(SC_FILE_NONE, 0, 0);
    *out_obj_paths = nullptr;
    if (unit_count == 0) return true;
    if (unit_count > SC_MAX_FILC_BRIDGE_UNITS) {
        sc_diag_error(diag, "SC0801", nowhere, "[filc_c] bridge compilation unit limit exceeded");
        return false;
    }
    if (abi == nullptr) {
        sc_diag_error(diag, "SC0801", nowhere, "[filc_c] bridge compilation has no [[sc::filc_extern]] ABI to check");
        return false;
    }

    char **objs = calloc(unit_count, sizeof(*objs));
    if (objs == nullptr) abort();

    ScBridgeHeader header = {};
    const char *failure = nullptr;
    for (size_t i = 0; failure == nullptr && i < unit_count; ++i) {
        const ScFilcBridgeUnit *u = &units[i];
        char canon_src[PATH_MAX];
        if (u->c_source == nullptr || u->c_source[0] == '\0' || u->c_source[0] == '-' ||
            u->c_source[0] == '@' ||
            u->c_include_dir_count > SC_MAX_FILC_BRIDGE_INCLUDES ||
            realpath(u->c_source, canon_src) == nullptr || canon_src[0] != '/') {
            failure = "invalid [filc_c] bridge compilation unit";
            break;
        }
        char obj_buf[PATH_MAX];
        int on = snprintf(obj_buf, sizeof(obj_buf), "%s/bridge_%zu.o", tmp_dir, i);
        if (on <= 0 || (size_t)on >= sizeof(obj_buf)) {
            failure = "[filc_c] bridge object path too long";
            break;
        }
        objs[i] = malloc((size_t)on + 1);
        if (objs[i] == nullptr) abort();
        memcpy(objs[i], obj_buf, (size_t)on + 1);

        if (i == 0 || units[i - 1].package != u->package) {
            sc_bridge_header_remove(&header);
            if (!sc_bridge_header_create(abi, u->package, tmp_dir, &header)) {
                failure = "failed to write generated [filc_c] bridge header";
                break;
            }
        }
        if (!sc_compile_bridge_unit(u, canon_src, &header, debug_info, objs[i])) {
            failure = "[filc_c] C-bridge compilation failed under /opt/fil/bin/filcc";
        }
    }
    sc_bridge_header_remove(&header);
    if (failure != nullptr) {
        sc_diag_error(diag, "SC0801", nowhere, failure);
        sc_free_bridge_objs(objs, unit_count);
        return false;
    }

    *out_obj_paths = objs;
    return true;
}

bool sc_cbackend_check_filc_bridges(ScDiagEngine *diag,
                                    const ScFilcBridgeAbi *abi,
                                    const ScFilcBridgeUnit *units,
                                    size_t unit_count,
                                    const char *const *sys_libs,
                                    size_t sys_lib_count) {
    const ScSpan nowhere = sc_span_make(SC_FILE_NONE, 0, 0);
    if (sys_lib_count > SC_MAX_FILC_SYS_LIBS) {
        sc_diag_error(diag, "SC0801", nowhere, "[filc_c].filc_sys_libs count exceeds limit");
        return false;
    }
    for (size_t i = 0; i < sys_lib_count; ++i) {
        if (!sc_cbackend_valid_sys_lib(sys_libs[i])) {
            sc_diag_error(diag, "SC0801", nowhere, "disallowed [filc_c].filc_sys_libs entry");
            return false;
        }
    }
    if (unit_count == 0) return true;
    char tmp_dir[PATH_MAX];
    if (!sc_build_tmp_create(diag, tmp_dir)) return false;
    char **objs = nullptr;
    bool ok = sc_compile_filc_bridges(diag, abi, units, unit_count, false, tmp_dir, &objs);
    sc_cleanup_build_tmp(tmp_dir, objs, unit_count);
    return ok;
}

/* Writes the program's C23 to <tmp_dir>/program.c. c_path is empty if no file was made. */
static bool sc_write_unit(ScFrontend *fe, const ScCBackendOptions *o, const char *tmp_dir, char c_path[PATH_MAX]) {
    const ScSpan nowhere = sc_span_make(SC_FILE_NONE, 0, 0);
    int n = snprintf(c_path, PATH_MAX, "%s/program.c", tmp_dir);
    int fd = n > 0 && n < PATH_MAX ? open(c_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600) : -1;
    FILE *out = fd >= 0 ? fdopen(fd, "wb") : nullptr;
    bool ok = out != nullptr;
    if (ok) {
        const ScEmitOptions emit = { .trap_overflow = o->trap_overflow };
        (void)sc_emit_c23(&fe->intern, &fe->sema, &fe->tu, &emit, out);
        ok = fflush(out) == 0 && ferror(out) == 0;
        ok = fclose(out) == 0 && ok;
    } else if (fd >= 0) {
        (void)close(fd);
    } else {
        c_path[0] = '\0';
    }
    if (!ok) sc_diag_error(&fe->diag, "SC0006", nowhere, "failed to write intermediate C23 file");
    return ok;
}

bool sc_cbackend_build(ScFrontend *fe, const ScCBackendOptions *o) {
    const ScSpan nowhere = sc_span_make(SC_FILE_NONE, 0, 0);
    if (!o->filc || !o->compiler || strcmp(o->compiler, SC_FILCC_PATH)) {
        sc_diag_error(&fe->diag, "SC0801", nowhere,
                      "Fil-C policy requires --backend=filcc or --backend=native");
        return false;
    }
    if (o->filc_sys_lib_count > SC_MAX_FILC_SYS_LIBS) {
        sc_diag_error(&fe->diag, "SC0801", nowhere, "[filc_c].filc_sys_libs count exceeds limit");
        return false;
    }
    for (size_t i = 0; i < o->filc_sys_lib_count; ++i) {
        if (!sc_cbackend_valid_sys_lib(o->filc_sys_libs[i])) {
            sc_diag_error(&fe->diag, "SC0801", nowhere, "disallowed [filc_c].filc_sys_libs entry");
            return false;
        }
    }
    char tmp_dir[PATH_MAX];
    if (!sc_build_tmp_create(&fe->diag, tmp_dir)) return false;
    char c_path[PATH_MAX];
    char **bridge_objs = nullptr;
    bool ok = sc_write_unit(fe, o, tmp_dir, c_path) &&
              (o->filc_bridge_unit_count == 0 ||
               sc_compile_filc_bridges(&fe->diag, o->filc_bridge_abi, o->filc_bridge_units,
                                       o->filc_bridge_unit_count, o->debug_info, tmp_dir, &bridge_objs));
    if (ok) {
        char root[4096] = {};
        sc_cbackend_runtime_root(root, sizeof root);
        /* Debug information names the unit "program.c", not its random directory. */
        char map[PATH_MAX + 32];
        int map_length = snprintf(map, sizeof map, "-fdebug-prefix-map=%s/=", tmp_dir);
        ScCCommand command = {};
        ok = map_length > 0 && (size_t)map_length < sizeof map &&
             sc_cbackend_command_impl(o, root, c_path, o->debug_info ? map : nullptr, (const char *const *)bridge_objs,
                                      o->filc_bridge_unit_count, &command);
        if (!ok) {
            sc_diag_error(&fe->diag, "SC0801", nowhere, "backend C23 compiler command does not fit its limits");
        } else if (sc_run_argv(command.argv) != 0) {
            sc_diag_error(&fe->diag, "SC0801", nowhere, "backend C23 compiler failed");
            ok = false;
        }
        sc_ccommand_destroy(&command);
    }
    if (c_path[0] != '\0') (void)unlink(c_path);
    sc_cleanup_build_tmp(tmp_dir, bridge_objs, o->filc_bridge_unit_count);
    return ok;
}

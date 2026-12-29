/*
 * In-process tests for the driver: its option rules (driver/options.c), the
 * Backend A compiler command (driver/cbackend.c) and builds that fail (driver/build.c).
 */

#define _XOPEN_SOURCE 700

#include "driver/build.h"
#include "driver/library.h"
#include "driver/options.h"

#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            fprintf(stderr, "FAIL [driver] %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

typedef struct Parsed {
    int status;
    ScDriverOptions options;
    char out[256];
    char err[256];
} Parsed;

static void read_stream(FILE *stream, char *buf, size_t size) {
    rewind(stream);
    size_t n = fread(buf, 1, size - 1, stream);
    buf[n] = '\0';
    fclose(stream);
}

/* args: space-separated, after the program name. */
static Parsed parse(const char *args) {
    Parsed p = {};
    char copy[2048];
    snprintf(copy, sizeof copy, "%s", args);
    char *argv[128] = { (char *)"safec23" };
    int argc = 1;
    for (char *tok = strtok(copy, " "); tok != nullptr && argc < 127; tok = strtok(nullptr, " ")) argv[argc++] = tok;
    FILE *out = tmpfile(), *err = tmpfile();
    if (out == nullptr || err == nullptr) abort();
    p.status = sc_driver_parse(argc, argv, &p.options, out, err);
    read_stream(out, p.out, sizeof p.out);
    read_stream(err, p.err, sizeof p.err);
    return p;
}

static void test_options(void) {
    Parsed p = parse("build --backend=native --cpu-features=avx2 a.sc b.sc -o out");
    CHECK(p.status == -1);
    CHECK(p.options.command == SC_CMD_BUILD && p.options.backend == SC_BACKEND_NATIVE);
    CHECK(p.options.target.x86_avx2 && p.options.input_count == 2 && strcmp(p.options.output_path, "out") == 0);
    sc_driver_options_destroy(&p.options);

    p = parse("build --backend=clang a.sc");
    CHECK(p.status == -1 && p.options.backend == SC_BACKEND_CC && strcmp(p.options.c_compiler, "clang") == 0);
    sc_driver_options_destroy(&p.options);

    p = parse("check a.sc");
    CHECK(p.status == -1 && p.options.backend == SC_BACKEND_FILCC && p.options.output_path == nullptr);
    CHECK(p.options.recursion_limit == SC_DEFAULT_RECURSION_LIMIT);
    sc_driver_options_destroy(&p.options);

    p = parse("--version");
    CHECK(p.status == 0 && strncmp(p.out, "safec23 ", 8) == 0 && p.err[0] == '\0');
    p = parse("");
    CHECK(p.status == 2 && strstr(p.err, "Usage:") != nullptr);
    p = parse("frob a.sc");
    CHECK(p.status == 2 && strstr(p.err, "SC0001") != nullptr);
    p = parse("check");
    CHECK(p.status == 2 && strstr(p.err, "SC0004") != nullptr);
    p = parse("emit-ll a.sc");
    CHECK(p.status == 1 && strstr(p.err, "SC0010") != nullptr);
    p = parse("check --cpu-features=avx2 a.sc");
    CHECK(p.status == 2 && strstr(p.err, "SC0012") != nullptr);
    p = parse("build --backend=native --target=aarch64-linux-gnu --cpu-features=avx2 a.sc");
    CHECK(p.status == 2 && strstr(p.err, "SC0012") != nullptr);
    p = parse("build --backend=native --target=x86_64-windows-msvc -g a.sc");
    CHECK(p.status == 2 && strstr(p.err, "SC0013") != nullptr);
    p = parse("build -g a.sc");
    CHECK(p.status == -1 && p.options.debug_info);
    sc_driver_options_destroy(&p.options);
    p = parse("build --fp-reassociate a.sc");
    CHECK(p.status == 2 && strstr(p.err, "SC0014") != nullptr);
    p = parse("build --backend=native --retain-bounds-checks a.sc");
    CHECK(p.status == -1 && p.options.retain_bounds_checks);
    sc_driver_options_destroy(&p.options);
    p = parse("build --backend=filcc --retain-bounds-checks a.sc");
    CHECK(p.status == 2 && strstr(p.err, "SC0015") != nullptr);
    p = parse("check --recursion-limit=0 a.sc");
    CHECK(p.status == 2 && strstr(p.err, "SC0002") != nullptr);
    p = parse("check -I");
    CHECK(p.status == 2 && strstr(p.err, "unknown option '-I'") != nullptr);

    p = parse("emit-c --lib --lib-header=a.h -o a.c a.sc");
    CHECK(p.status == -1 && p.options.command == SC_CMD_EMIT_C && p.options.emit_library);
    CHECK(p.options.library_header_path != nullptr && strcmp(p.options.library_header_path, "a.h") == 0);
    sc_driver_options_destroy(&p.options);
    p = parse("emit-c a.sc");
    CHECK(p.status == -1 && !p.options.emit_library && p.options.library_header_path == nullptr);
    sc_driver_options_destroy(&p.options);
    p = parse("emit-c --lib-header=a.h a.sc");
    CHECK(p.status == 2 && strstr(p.err, "SC0016") != nullptr);
    p = parse("emit-c --lib --lib-header= a.sc");
    CHECK(p.status == 2 && strstr(p.err, "SC0016") != nullptr);
    p = parse("build --lib a.sc");
    CHECK(p.status == 2 && strstr(p.err, "unknown option '--lib'") != nullptr);

    /* Exceeding the lifted SC_MAX_INCLUDE_DIRS cap still fails cleanly with SC0003. */
    size_t many_argc = 2 + 2 * (SC_MAX_INCLUDE_DIRS + 1) + 1;
    char **many_argv = calloc(many_argc + 1, sizeof(*many_argv));
    if (many_argv == nullptr) abort();
    size_t idx = 0;
    many_argv[idx++] = (char *)"safec23";
    many_argv[idx++] = (char *)"check";
    for (size_t i = 0; i <= SC_MAX_INCLUDE_DIRS; ++i) {
        many_argv[idx++] = (char *)"-I";
        many_argv[idx++] = (char *)"d";
    }
    many_argv[idx++] = (char *)"a.sc";
    FILE *out = tmpfile(), *err = tmpfile();
    if (out == nullptr || err == nullptr) abort();
    ScDriverOptions over = {};
    int over_status = sc_driver_parse((int)idx, many_argv, &over, out, err);
    char err_buf[256] = {};
    read_stream(out, p.out, sizeof p.out);
    read_stream(err, err_buf, sizeof err_buf);
    CHECK(over_status == 2 && strstr(err_buf, "SC0003") != nullptr && strstr(err_buf, "include") != nullptr);
    free(many_argv);

    /* Exceeding SC_MAX_INPUTS fails cleanly with SC0003. */
    size_t in_argc = 2 + SC_MAX_INPUTS + 1;
    char **in_argv = calloc(in_argc + 1, sizeof(*in_argv));
    if (in_argv == nullptr) abort();
    idx = 0;
    in_argv[idx++] = (char *)"safec23";
    in_argv[idx++] = (char *)"check";
    for (size_t i = 0; i <= SC_MAX_INPUTS; ++i) in_argv[idx++] = (char *)"a.sc";
    out = tmpfile();
    err = tmpfile();
    if (out == nullptr || err == nullptr) abort();
    over = (ScDriverOptions){};
    over_status = sc_driver_parse((int)idx, in_argv, &over, out, err);
    read_stream(out, p.out, sizeof p.out);
    read_stream(err, err_buf, sizeof err_buf);
    CHECK(over_status == 2 && strstr(err_buf, "SC0003") != nullptr && strstr(err_buf, "input") != nullptr);
    free(in_argv);
}

static bool argv_is(const ScCCommand *c, const char *const *expected) {
    size_t i = 0;
    for (; expected[i] != nullptr; ++i) {
        if (i >= c->argc || strcmp(c->argv[i], expected[i]) != 0) {
            fprintf(stderr, "  arg %zu: got '%s', expected '%s'\n", i, i < c->argc ? c->argv[i] : "(end)", expected[i]);
            return false;
        }
    }
    return i == c->argc && c->argv[i] == nullptr;
}

static void test_command(void) {
    ScCCommand command = {};
    const char *dirs[] = { "inc" };
    const char *objs[] = { "x.o", "y.c" };
    ScCBackendOptions o = { .compiler = "/opt/fil/bin/filcc", .filc = true, .debug_info = true, .output_path = "out",
                            .include_dirs = dirs, .include_dir_count = 1, .link_objs = objs, .link_obj_count = 2 };
    CHECK(sc_cbackend_command(&o, "/rt", "out.c", &command));
    const char *const filc[] = { "/opt/fil/bin/filcc", "-std=c23", "-O2", "-fwrapv", "-g", "-Wall", "-Wextra",
                                 "-Werror", "-Wno-unused-function", "-I/rt/include", "-I/rt/stdlib", "-Iinc", "-o", "out", "out.c",
                                 "x.o", "y.c", nullptr };
    CHECK(argv_is(&command, filc));
    sc_ccommand_destroy(&command);

    o = (ScCBackendOptions){ .compiler = "cc", .output_path = "a" };
    CHECK(sc_cbackend_command(&o, ".", "a.c", &command));
    const char *const plain[] = { "cc", "-std=c23", "-O2", "-fwrapv", "-I./include", "-I./stdlib", "-o", "a", "a.c",
                                  nullptr };
    CHECK(argv_is(&command, plain));
    sc_ccommand_destroy(&command);

    o.warnings_as_errors = true;
    CHECK(sc_cbackend_command(&o, ".", "a.c", &command) && strcmp(command.argv[4], "-Wall") == 0);
    sc_ccommand_destroy(&command);

    /* Every slot full still fits the argument array. */
    const char **full_dirs = calloc(SC_MAX_INCLUDE_DIRS, sizeof(*full_dirs));
    const char *full_objs[SC_MAX_LINK_OBJS];
    if (full_dirs == nullptr) abort();
    for (size_t i = 0; i < SC_MAX_INCLUDE_DIRS; ++i) full_dirs[i] = "d";
    for (size_t i = 0; i < SC_MAX_LINK_OBJS; ++i) full_objs[i] = "o";
    o = (ScCBackendOptions){ .compiler = "cc", .filc = true, .debug_info = true, .output_path = "a",
                             .include_dirs = full_dirs, .include_dir_count = SC_MAX_INCLUDE_DIRS,
                             .link_objs = full_objs, .link_obj_count = SC_MAX_LINK_OBJS };
    CHECK(sc_cbackend_command(&o, ".", "a.c", &command) && command.argc == SC_CC_MAX_ARGS);
    sc_ccommand_destroy(&command);

    /* Too many, or an include path longer than its slot, is refused, not truncated. */
    o.include_dir_count = SC_MAX_INCLUDE_DIRS + 1;
    CHECK(!sc_cbackend_command(&o, ".", "a.c", &command));
    free(full_dirs);

    static char long_dir[5000];
    memset(long_dir, 'x', sizeof long_dir - 1);
    const char *long_dirs[] = { long_dir };
    o = (ScCBackendOptions){ .compiler = "cc", .output_path = "a", .include_dirs = long_dirs, .include_dir_count = 1 };
    CHECK(!sc_cbackend_command(&o, ".", "a.c", &command));

    /* Allowlisted filc_sys_libs emit -l<lib>; non-allowlisted or flag-injection entries fail closed. */
    CHECK(sc_cbackend_valid_sys_lib("m"));
    CHECK(sc_cbackend_valid_sys_lib("z"));
    CHECK(sc_cbackend_valid_sys_lib("pthread"));
    CHECK(!sc_cbackend_valid_sys_lib("foo"));
    CHECK(!sc_cbackend_valid_sys_lib("-Wl,--evil"));
    CHECK(!sc_cbackend_valid_sys_lib("/usr/lib/libm.so"));
    CHECK(!sc_cbackend_valid_sys_lib(""));
    CHECK(!sc_cbackend_valid_sys_lib(nullptr));

    const char *ok_libs[] = { "m", "z", "pthread" };
    o = (ScCBackendOptions){ .compiler = "/opt/fil/bin/filcc", .filc = true, .output_path = "out",
                             .bridges = { .sys_libs = ok_libs, .sys_lib_count = 3 } };
    CHECK(sc_cbackend_command(&o, "/rt", "out.c", &command));
    CHECK(command.argc >= 3 &&
          strcmp(command.argv[command.argc - 3], "-lm") == 0 &&
          strcmp(command.argv[command.argc - 2], "-lz") == 0 &&
          strcmp(command.argv[command.argc - 1], "-lpthread") == 0);
    sc_ccommand_destroy(&command);

    const char *bad_lib1[] = { "foo" };
    o = (ScCBackendOptions){ .compiler = "/opt/fil/bin/filcc", .filc = true, .output_path = "out",
                             .bridges = { .sys_libs = bad_lib1, .sys_lib_count = 1 } };
    CHECK(!sc_cbackend_command(&o, "/rt", "out.c", &command));

    const char *bad_lib2[] = { "-Wl,--evil" };
    o = (ScCBackendOptions){ .compiler = "/opt/fil/bin/filcc", .filc = true, .output_path = "out",
                             .bridges = { .sys_libs = bad_lib2, .sys_lib_count = 1 } };
    CHECK(!sc_cbackend_command(&o, "/rt", "out.c", &command));
}

static size_t count_entries(const char *dir_path) {
    DIR *d = opendir(dir_path);
    if (d == nullptr) return SIZE_MAX;
    size_t n = 0;
    for (struct dirent *e = readdir(d); e != nullptr; e = readdir(d)) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        ++n;
    }
    closedir(d);
    return n;
}

static bool check_bridges(ScDiagEngine *diag, const ScFilcBridgeAbi *abi, const ScFilcBridgeUnit *units, size_t count) {
    return sc_cbackend_check_filc_bridges(diag, &(ScFilcBridges){ .abi = abi, .units = units, .unit_count = count });
}

static void test_bridge_path_safety_and_cleanup(void) {
    char probe_tmp[] = "/tmp/sc_drv_bridge_tmp_XXXXXX";
    CHECK(mkdtemp(probe_tmp) != nullptr);
    char src_dir[] = "/tmp/sc_drv_bridge_src_XXXXXX";
    CHECK(mkdtemp(src_dir) != nullptr);

    char good_c[PATH_MAX], bad_c[PATH_MAX];
    snprintf(good_c, sizeof good_c, "%s/good.c", src_dir);
    snprintf(bad_c, sizeof bad_c, "%s/bad.c", src_dir);
    FILE *fp = fopen(good_c, "wb");
    CHECK(fp != nullptr);
    if (fp != nullptr) { fputs("int drv_bridge_ok(int x) { return x + 1; }\n", fp); fclose(fp); }
    fp = fopen(bad_c, "wb");
    CHECK(fp != nullptr);
    if (fp != nullptr) { fputs("int drv_bridge_bad(void) { return missing_sym; }\n", fp); fclose(fp); }

    const char *prev_tmp = getenv("TMPDIR");
    char saved_tmp[PATH_MAX] = {};
    if (prev_tmp != nullptr) snprintf(saved_tmp, sizeof saved_tmp, "%s", prev_tmp);
    CHECK(setenv("TMPDIR", probe_tmp, 1) == 0);

    FILE *diag_fp = tmpfile();
    CHECK(diag_fp != nullptr);
    ScSourceManager sm = {};
    sc_srcmgr_init(&sm);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &sm, diag_fp);

    /* A program with no [[sc::filc_extern]] functions: its generated header is empty. */
    ScArena abi_arena = {};
    sc_arena_init(&abi_arena, 1024);
    ScInterner abi_intern = {};
    sc_intern_init(&abi_intern, &abi_arena, 16);
    const ScSemaContext abi_sema = {};
    const ScTranslationUnit abi_tu = {};
    const ScFilcBridgeAbi abi = { .intern = &abi_intern, .sema = &abi_sema, .tu = &abi_tu };

    /* Reject flag-like and response-file c_source and c_include_dirs, leaving zero temp dirs. */
    const ScFilcBridgeUnit flag_src = { .c_source = "-x" };
    CHECK(!check_bridges(&diag, &abi, &flag_src, 1));
    CHECK(count_entries(probe_tmp) == 0);

    const ScFilcBridgeUnit rsp_src = { .c_source = "@evil.rsp" };
    CHECK(!check_bridges(&diag, &abi, &rsp_src, 1));
    CHECK(count_entries(probe_tmp) == 0);

    const ScFilcBridgeUnit missing_rel_src = { .c_source = "relative_nonexistent.c" };
    CHECK(!check_bridges(&diag, &abi, &missing_rel_src, 1));
    CHECK(count_entries(probe_tmp) == 0);

    const char *bad_inc1[] = { "-I/etc" };
    const ScFilcBridgeUnit flag_inc = { .c_source = good_c, .c_include_dirs = bad_inc1, .c_include_dir_count = 1 };
    CHECK(!check_bridges(&diag, &abi, &flag_inc, 1));
    CHECK(count_entries(probe_tmp) == 0);

    const char *bad_inc2[] = { "@inc.rsp" };
    const ScFilcBridgeUnit rsp_inc = { .c_source = good_c, .c_include_dirs = bad_inc2, .c_include_dir_count = 1 };
    CHECK(!check_bridges(&diag, &abi, &rsp_inc, 1));
    CHECK(count_entries(probe_tmp) == 0);

    const char *bad_inc3[] = { "relative/missing/inc" };
    const ScFilcBridgeUnit rel_inc = { .c_source = good_c, .c_include_dirs = bad_inc3, .c_include_dir_count = 1 };
    CHECK(!check_bridges(&diag, &abi, &rel_inc, 1));
    CHECK(count_entries(probe_tmp) == 0);

    /* Successful bridge compilation cleans up its temp directory completely. */
    const char *ok_inc[] = { src_dir };
    const ScFilcBridgeUnit ok_unit = { .c_source = good_c, .c_include_dirs = ok_inc, .c_include_dir_count = 1 };
    CHECK(check_bridges(&diag, &abi, &ok_unit, 1));
    CHECK(count_entries(probe_tmp) == 0);

    /* Multi-unit partial failure (unit 0 succeeds, unit 1 fails) still removes all .o files and temp dir. */
    const ScFilcBridgeUnit partial_units[2] = {
        { .c_source = good_c, .c_include_dirs = ok_inc, .c_include_dir_count = 1 },
        { .c_source = bad_c,  .c_include_dirs = ok_inc, .c_include_dir_count = 1 },
    };
    CHECK(!check_bridges(&diag, &abi, partial_units, 2));
    CHECK(count_entries(probe_tmp) == 0);

    sc_srcmgr_destroy(&sm);
    sc_intern_destroy(&abi_intern);
    sc_arena_destroy(&abi_arena);
    if (diag_fp != nullptr) fclose(diag_fp);
    if (prev_tmp != nullptr) setenv("TMPDIR", saved_tmp, 1);
    else unsetenv("TMPDIR");
    (void)unlink(good_c);
    (void)unlink(bad_c);
    (void)rmdir(src_dir);
    (void)rmdir(probe_tmp);
}

/* Checks `text` and returns the front end, whose messages go to *messages. */
static void check_source(ScFrontend *fe, const char *text, FILE **messages, bool library) {
    static ScTargetInfo target;
    target = sc_target_default();
    *messages = tmpfile();
    if (*messages == nullptr) abort();
    static ScFrontendSource source;
    source = (ScFrontendSource){ .path = "<driver>", .text = text, .length = strlen(text) };
    sc_frontend_init(fe, &(ScFrontendOptions){ .sources = &source, .source_count = 1, .target = &target,
                                               .diagnostics = *messages, .emit_library = library });
    if (!sc_frontend_complete(fe)) abort();
}

static void check_program(ScFrontend *fe, const char *text, FILE **messages) {
    check_source(fe, text, messages, false);
}

/* Ends the program check_program made. True if its messages are nothing but one `code`, or
 * nothing at all when code is null. */
static bool reported(ScFrontend *fe, FILE *messages, const char *code) {
    char text[1024];
    sc_frontend_destroy(fe);
    read_stream(messages, text, sizeof text);
    if (code == nullptr) return text[0] == '\0';
    char prefix[32];
    snprintf(prefix, sizeof prefix, "error[%s]: ", code);
    return strncmp(text, prefix, strlen(prefix)) == 0 && strstr(text + 1, "error[") == nullptr;
}

static void test_output_failures(void) {
    static constexpr char program[] = "int main(void) { return 0; }\n";
    static constexpr char library[] = "int one(void) { return 1; }\n";
    static constexpr char missing[] = "/dev/null/no/such/file";
    ScFrontend fe = {};
    FILE *messages = nullptr;

    check_program(&fe, program, &messages);
    CHECK(sc_build_c_source(&fe, "/dev/null", false));
    CHECK(reported(&fe, messages, nullptr));
    check_program(&fe, program, &messages);
    CHECK(!sc_build_c_source(&fe, "/dev/full", false));
    CHECK(reported(&fe, messages, "SC0006"));
    check_program(&fe, program, &messages);
    CHECK(!sc_build_c_source(&fe, missing, false));
    CHECK(reported(&fe, messages, "SC0006"));

    /* The same for stdout, which stays open. */
    fflush(stdout);
    int saved = dup(STDOUT_FILENO), full = open("/dev/full", O_WRONLY | O_CLOEXEC);
    CHECK(saved >= 0 && full >= 0 && dup2(full, STDOUT_FILENO) == STDOUT_FILENO);
    check_program(&fe, program, &messages);
    CHECK(!sc_build_c_source(&fe, nullptr, false));
    CHECK(dup2(saved, STDOUT_FILENO) == STDOUT_FILENO && close(saved) == 0 && close(full) == 0);
    clearerr(stdout);
    CHECK(reported(&fe, messages, "SC0006"));

    ScDriverOptions unit = { .output_path = "/dev/full" };
    /* A check-only fragment has not established its C export contracts. */
    check_program(&fe, library, &messages);
    CHECK(!sc_library_emit(&fe, &unit));
    CHECK(reported(&fe, messages, "SC0016"));
    check_source(&fe, library, &messages, true);
    CHECK(!sc_library_emit(&fe, &unit));
    CHECK(reported(&fe, messages, "SC0006"));
    unit = (ScDriverOptions){ .output_path = "/dev/null", .library_header_path = "/dev/full" };
    check_source(&fe, library, &messages, true);
    CHECK(!sc_library_emit(&fe, &unit));
    CHECK(reported(&fe, messages, "SC0006"));

    ScBuildOptions native = sc_build_options(&(ScDriverOptions){ .backend = SC_BACKEND_NATIVE });
    CHECK(strcmp(native.output_path, "build/a.out") == 0);
    native.output_path = missing;
    check_program(&fe, program, &messages);
    CHECK(!sc_build_program(&fe, &native));
    CHECK(reported(&fe, messages, "SC0803"));

    /* The policy allows filcc and native code; a named C compiler is refused before it runs. */
    ScBuildOptions other = sc_build_options(&(ScDriverOptions){ .backend = SC_BACKEND_CC, .c_compiler = "cc" });
    check_program(&fe, program, &messages);
    CHECK(!sc_build_program(&fe, &other));
    CHECK(reported(&fe, messages, "SC0801"));
}

/* Each way native compilation can stop has its own code; lowering reports by itself. */
static void test_native_status(void) {
    static const struct { ScNativeStatus status; const char *code; } rows[] = {
        { SC_NATIVE_OK, nullptr },
        { SC_NATIVE_LOWERING_FAILED, nullptr },
        { SC_NATIVE_ENCODING_FAILED, "SC0802" },
        { SC_NATIVE_FOREIGN_OBJECT_FAILED, "SC0804" },
        { SC_NATIVE_RESOLUTION_FAILED, "SC0805" },
    };
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
        ScFrontend fe = {};
        FILE *messages = nullptr;
        check_program(&fe, "int main(void) { return 0; }\n", &messages);
        CHECK(sc_build_native_ok(&fe.diag, rows[i].status, "reason") == (rows[i].status == SC_NATIVE_OK));
        CHECK(reported(&fe, messages, rows[i].code));
    }
}

int main(void) {
    test_options();
    test_command();
    test_bridge_path_safety_and_cleanup();
    test_output_failures();
    test_native_status();
    if (failures != 0) return 1;
    printf("PASS [driver] option rules, the Backend A command and every failure to write a result\n");
    return 0;
}

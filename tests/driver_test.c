/*
 * In-process tests for the driver's option rules (driver/options.c) and the
 * Backend A compiler command (driver/cbackend.c).
 */

#define _POSIX_C_SOURCE 200809L

#include "driver/cbackend.h"
#include "driver/options.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
}

int main(void) {
    test_options();
    test_command();
    if (failures != 0) return 1;
    printf("PASS [driver] option rules and Backend A compiler command\n");
    return 0;
}

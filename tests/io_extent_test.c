#define _POSIX_C_SOURCE 200809L

#include "backend/native.h"
#include "driver/cbackend.h"
#include "test_process.h"

#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

static const char SOURCE[] =
    "#include <stdint.h>\n"
    "static unsigned mark(unsigned n) { sc_print_u64(n); return n; }\n"
    "static int32_t read_fd(int32_t fd) { sc_print(\"F\"); return fd; }\n"
    "int main(int argc, char **argv) {\n"
    "    uint8_t bytes[5] = {'X', 'A', 'B', 'C', 'Y'};\n"
    "    int64_t n;\n"
    "    if (argc == 2) {\n"
    "        int32_t fd = sc_open_read(argv[1]);\n"
    "        if (fd < 0) return 2;\n"
    "        uint8_t[_Slice] view = bytes[1..3];\n"
    "        n = sc_read_fd(read_fd(fd), &view[(mark(1) & 0u) + 1u], (mark(2) & 0u) + COUNT);\n"
    "        if (sc_close_fd(fd) != 0) return 3;\n"
    "        sc_print(\":\"); sc_print_i64(n); sc_print(\":\"); sc_print_u64(view[1]);\n"
    "    } else {\n"
    "        const uint8_t[_Slice] view = bytes[1..3];\n"
    "        n = sc_write_stdout(&view[(mark(1) & 0u) + 1u], (mark(2) & 0u) + COUNT);\n"
    "        sc_print(\":\"); sc_print_i64(n);\n"
    "    }\n"
    "    sc_print(\"\\n\");\n"
    "    return 0;\n"
    "}\n";

static const char MEMORY_SOURCE[] =
    "#include <stdint.h>\n"
    "static unsigned mark(unsigned n) { sc_print_u64(n); return n; }\n"
    "int main(void) {\n"
    "    uint8_t to[5] = {'x', 'a', 'b', 'c', 'y'};\n"
    "#if DST_END\n"
    "    uint8_t[_Slice] dst = to[1..DST_END];\n"
    "#define DST &dst[(mark(1) & 0u) + 1u]\n"
    "#else\n"
    "#define DST &to[(mark(1) & 0u) + 2u]\n"
    "#endif\n"
    "#if defined(FILL)\n"
    "    sc_memset(DST, (mark(2) & 0u) + 'Z', (mark(3) & 0u) + COUNT);\n"
    "#else\n"
    "    uint8_t from[5] = {'X', 'D', 'E', 'F', 'Y'};\n"
    "#if SRC_END\n"
    "    const uint8_t[_Slice] src = from[1..SRC_END];\n"
    "#define SRC &src[(mark(2) & 0u) + 1u]\n"
    "#else\n"
    "#define SRC &from[(mark(2) & 0u) + 2u]\n"
    "#endif\n"
    "#if defined(COMPARE)\n"
    "    int32_t order = sc_memcmp(DST, SRC, (mark(3) & 0u) + COUNT);\n"
    "    sc_print(\":\"); sc_print_i64((order > 0) - (order < 0));\n"
    "#else\n"
    "    sc_memcpy(DST, SRC, (mark(3) & 0u) + COUNT);\n"
    "#endif\n"
    "#endif\n"
    "    sc_print(\":\"); sc_print_u64(to[2]); sc_print(\":\"); sc_print_u64(to[3]); sc_print(\"\\n\");\n"
    "    return 0;\n"
    "}\n";

typedef enum IoCase { EXACT, ZERO, ONE_PAST_VIEW, OUTSIDE_INDEX } IoCase;

typedef struct IoSource {
    char text[sizeof SOURCE + 32];
    ScFrontendSource source;
} IoSource;

static ScFrontendStage check_source(ScFrontend *fe, ScFrontendSource *source, const ScTargetInfo *target,
                                    FILE *diagnostics) {
    sc_frontend_init(fe, &(ScFrontendOptions){ .sources = source, .source_count = 1,
                                               .target = target, .diagnostics = diagnostics });
    return sc_frontend_run(fe, SC_STAGE_CHECKED);
}

static ScFrontendStage check_io_source(ScFrontend *fe, IoSource *fixture, const ScTargetInfo *target,
                                       FILE *diagnostics, unsigned count) {
    int length = snprintf(fixture->text, sizeof fixture->text, "#define COUNT %uu\n%s", count, SOURCE);
    REQUIRE(length > 0 && (size_t)length < sizeof fixture->text);
    fixture->source = (ScFrontendSource){ .path = "io_extent.sc", .text = fixture->text, .length = (size_t)length };
    return check_source(fe, &fixture->source, target, diagnostics);
}

static void increase_literal(ScExpr *value) {
    REQUIRE(value->kind == SC_EXPR_BINARY && value->binary.op == SC_TOK_PLUS);
    ScExpr *literal = value->binary.rhs;
    REQUIRE(literal->kind == SC_EXPR_INT && literal->int_lit.val == 1);
    literal->int_lit.val = 2;
}

/* Exercise the runtime checks independently of the static proofs. The slice
 * has one byte left, but the first byte outside it is still in the array. */
static void change_checked_literal(ScFrontend *fe, IoCase kind) {
    unsigned calls = 0;
    for (ScExtentCheck *check = fe->sema.extent_checks; check != nullptr; check = check->next) {
        REQUIRE(check->seen && check->proven);
        ScExpr *value = check->call->call.args[check->length_arg];
        if (kind == OUTSIDE_INDEX) {
            const ScExpr *arg = check->call->call.args[check->buffers[0].arg];
            REQUIRE(arg->kind == SC_EXPR_UNARY && arg->unary.op == SC_TOK_AMP);
            const ScExpr *subscript = arg->unary.operand;
            REQUIRE(subscript->kind == SC_EXPR_INDEX);
            value = subscript->index.index;
        }
        increase_literal(value);
        ++calls;
    }
    REQUIRE(calls == 2);
}

static void expect_run(const char *program, const char *input, const char *label,
                       const char *expected, int status, bool filc) {
    Result result = run_command_timeout((const char *const[]){ program, input, nullptr }, 5);
    if (result.status != status || result.out.size != strlen(expected) ||
        memcmp(result.out.data, expected, result.out.size) != 0 ||
        (status < 0 && filc ? strstr(result.err.data, "llvm trap intrinsic") == nullptr : result.err.size != 0)) {
        fprintf(stderr, "FAIL %s (%s): status %d (expected %d), stdout <%s>, stderr <%s>\n",
                program, label, result.status, status, result.out.data, result.err.data);
        exit(1);
    }
    free_result(result);
}

static void check_run(const char *program, const char *input, IoCase kind, int trap, bool filc) {
    static const char *const write_output[] = { "12B:1\n", "12:0\n", "12", "1" };
    static const char *const read_output[] = { "F12:1:81\n", "F12:0:66\n", "F12", "F1" };
    bool traps = kind == ONE_PAST_VIEW || kind == OUTSIDE_INDEX;
    expect_run(program, input, input == nullptr ? "write" : "read",
               input == nullptr ? write_output[kind] : read_output[kind], traps ? -trap : 0, filc);
}

static void build_native(ScFrontend *fe, const ScTargetInfo *target, const char *output, bool retain) {
    const ScNativeOptions options = { .retain_bounds_checks = retain };
    ScNativeImage image;
    char error[192];
    ScNativeStatus status = sc_native_compile(&fe->arena, &fe->intern, &fe->diag, &fe->sema,
                                              &fe->tu, &options, &image, error, sizeof error);
    if (status != SC_NATIVE_OK) fprintf(stderr, "%s\n", error);
    REQUIRE(status == SC_NATIVE_OK);
    REQUIRE(sc_native_write_executable(&image, target, &fe->intern, &fe->sources, false, output));
    sc_native_image_destroy(&image);
}

static void expect_memory_diagnostic(ScFrontendSource *source, const ScTargetInfo *target, const char *code) {
    FILE *diagnostics = tmpfile();
    ScFrontend fe;
    REQUIRE(diagnostics != nullptr && check_source(&fe, source, target, diagnostics) < SC_STAGE_CHECKED);
    REQUIRE(fe.diag.error_count != 0);
    rewind(diagnostics);
    char errors[4096] = {};
    REQUIRE(fread(errors, 1, sizeof errors - 1, diagnostics) > 0);
    REQUIRE(strstr(errors, code) != nullptr);
    sc_frontend_destroy(&fe);
    REQUIRE(fclose(diagnostics) == 0);
}

static void check_memory_intrinsics(const ScTargetInfo *target, const char *filc, const char *emitted,
                                    const char *native, int native_trap) {
    static const struct {
        const char *label;
        const char *operation;
        unsigned dst_end, src_end, count;
        bool traps;
        const char *output;
    } cases[] = {
        { "copy short destination",       "COPY", 3, 4, 1, true,  "123" },
        { "copy short source",            "COPY", 4, 3, 1, true,  "123" },
        { "copy short destination only",  "COPY", 3, 0, 1, true,  "123" },
        { "copy short source only",       "COPY", 0, 3, 1, true,  "123" },
        { "copy exact fit",               "COPY", 3, 3, 1, false, "123:69:99\n" },
        { "copy zero bytes",              "COPY", 3, 3, 0, false, "123:98:99\n" },
        { "fill short destination",       "FILL", 3, 0, 1, true,  "123" },
        { "fill exact fit",               "FILL", 3, 0, 1, false, "123:90:99\n" },
        { "fill zero bytes",              "FILL", 3, 0, 0, false, "123:98:99\n" },
        /* The first bytes differ, so the comparison could otherwise return early. */
        { "compare short left",           "COMPARE", 3, 4, 1, true,  "123" },
        { "compare short right",          "COMPARE", 4, 3, 1, true,  "123" },
        { "compare short left only",      "COMPARE", 3, 0, 1, true,  "123" },
        { "compare short right only",     "COMPARE", 0, 3, 1, true,  "123" },
        { "compare exact fit",            "COMPARE", 3, 3, 1, false, "123:1:98:99\n" },
        { "compare zero bytes",           "COMPARE", 3, 3, 0, false, "123:0:98:99\n" },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char text[sizeof MEMORY_SOURCE + 96];
        int length = snprintf(text, sizeof text, "#define %s 1\n#define DST_END %u\n#define SRC_END %u\n#define COUNT ",
                              cases[i].operation, cases[i].dst_end, cases[i].src_end);
        REQUIRE(length > 0 && (size_t)length < sizeof text);
        char *count = text + length;
        int written = snprintf(count, sizeof text - (size_t)length, "%uu\n%s", cases[i].count, MEMORY_SOURCE);
        REQUIRE(written > 0 && (size_t)written < sizeof text - (size_t)length);
        length += written;
        REQUIRE(length > 0 && (size_t)length < sizeof text);
        ScFrontendSource source = { .path = "memory_extent.sc", .text = text, .length = (size_t)length };
        ScFrontend fe;
        REQUIRE(check_source(&fe, &source, target, stderr) == SC_STAGE_CHECKED);
        if (cases[i].traps) {
            *count = '2';
            expect_memory_diagnostic(&source, target, "error[SC0225]");
            *count = '1';
            /* Exercise the runtime guard independently of the static proof.
             * Two bytes still fit in both backing arrays. */
            ScExtentCheck *check = fe.sema.extent_checks;
            REQUIRE(check != nullptr && check->next == nullptr && check->seen && check->proven);
            increase_literal(check->call->call.args[check->length_arg]);
        }

        const ScCBackendOptions c = { .compiler = "/opt/fil/bin/filcc", .filc = true, .output_path = filc };
        REQUIRE(sc_cbackend_build(&fe, &c));
        expect_run(filc, nullptr, cases[i].label, cases[i].output, cases[i].traps ? -SIGTRAP : 0, true);
        REQUIRE(unlink(filc) == 0 && access(emitted, F_OK) != 0);
        for (unsigned retain = 0; retain <= 1; ++retain) {
            build_native(&fe, target, native, retain != 0);
            expect_run(native, nullptr, cases[i].label, cases[i].output,
                       cases[i].traps ? -native_trap : 0, false);
            REQUIRE(unlink(native) == 0);
        }
        sc_frontend_destroy(&fe);
    }
    static const char OVERLAP[] =
        "#include <stdint.h>\n"
        "int main(void) {\n"
        "    uint8_t bytes[4] = {};\n"
        "    uint8_t[_Slice] view = bytes[0..4];\n"
        "    sc_memcpy(&view[1], &view[0], 2);\n"
        "    return 0;\n"
        "}\n";
    ScFrontendSource overlap = { .path = "memcpy_overlap.sc", .text = OVERLAP, .length = sizeof OVERLAP - 1 };
    expect_memory_diagnostic(&overlap, target, "error[SC0401]");
    puts("PASS byte-slice copies, fills, and comparisons check extents, zero and exact fit, argument order, and static contracts");
}

int main(void) {
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    const ScTargetInfo target = sc_target_default();
    char work[] = "build/io-extent.XXXXXX";
    REQUIRE(mkdtemp(work) != nullptr);
    char input[128], blocked[128], emitted[128], filc[128], native[128];
    snprintf(input, sizeof input, "%s/input", work);
    snprintf(blocked, sizeof blocked, "%s/blocked", work);
    snprintf(filc, sizeof filc, "%s/filc", work);
    snprintf(emitted, sizeof emitted, "%s/filc.c", work);
    snprintf(native, sizeof native, "%s/native", work);
    FILE *file = fopen(input, "wb");
    REQUIRE(file != nullptr && fputs("QR", file) >= 0 && fclose(file) == 0);
    /* Opening this FIFO succeeds, but an actual read waits for input. This
     * distinguishes trapping before the read from trapping after it. */
    REQUIRE(mkfifo(blocked, 0600) == 0);
    int reader = open(blocked, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    REQUIRE(reader >= 0);
    int writer = open(blocked, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    REQUIRE(writer >= 0 && close(reader) == 0);

    ScFrontend fe;
    IoSource fixture;
    FILE *diagnostics = tmpfile();
    REQUIRE(diagnostics != nullptr && check_io_source(&fe, &fixture, &target, diagnostics, 2) < SC_STAGE_CHECKED);
    REQUIRE(fe.diag.error_count == 2);
    rewind(diagnostics);
    char errors[4096] = {};
    REQUIRE(fread(errors, 1, sizeof errors - 1, diagnostics) > 0);
    const char *first = strstr(errors, "error[SC0225]");
    REQUIRE(first != nullptr && strstr(first + 1, "error[SC0225]") != nullptr);
    sc_frontend_destroy(&fe);
    REQUIRE(fclose(diagnostics) == 0);

    int native_trap = target.arch == SC_ARCH_AARCH64 ? SIGTRAP : SIGILL;
    for (IoCase kind = EXACT; kind <= OUTSIDE_INDEX; ++kind) {
        bool zero = kind == ZERO || kind == OUTSIDE_INDEX;
        REQUIRE(check_io_source(&fe, &fixture, &target, stderr, zero ? 0 : 1) == SC_STAGE_CHECKED);
        if (kind == ONE_PAST_VIEW || kind == OUTSIDE_INDEX) change_checked_literal(&fe, kind);
        const char *read_path = kind == ONE_PAST_VIEW ? blocked : input;
        const ScCBackendOptions c = { .compiler = "/opt/fil/bin/filcc", .filc = true, .output_path = filc };
        REQUIRE(sc_cbackend_build(&fe, &c));
        check_run(filc, nullptr, kind, SIGTRAP, true);
        check_run(filc, read_path, kind, SIGTRAP, true);
        REQUIRE(unlink(filc) == 0 && access(emitted, F_OK) != 0);

        for (unsigned retain = 0; retain <= 1; ++retain) {
            build_native(&fe, &target, native, retain != 0);
            check_run(native, nullptr, kind, native_trap, false);
            check_run(native, read_path, kind, native_trap, false);
            REQUIRE(unlink(native) == 0);
        }
        sc_frontend_destroy(&fe);
    }

    puts("PASS byte-slice I/O checks zero and exact fit, traps before I/O beyond the view, and evaluates arguments in order");
    check_memory_intrinsics(&target, filc, emitted, native, native_trap);
    REQUIRE(close(writer) == 0 && unlink(blocked) == 0 && unlink(input) == 0 && rmdir(work) == 0);
    return 0;
}

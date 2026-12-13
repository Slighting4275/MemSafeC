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

typedef enum IoCase { EXACT, ZERO, ONE_PAST_VIEW, OUTSIDE_INDEX } IoCase;

typedef struct IoSource {
    char text[sizeof SOURCE + 32];
    ScFrontendSource source;
} IoSource;

static ScFrontendStage check_source(ScFrontend *fe, IoSource *fixture, const ScTargetInfo *target,
                                    FILE *diagnostics, unsigned count) {
    int length = snprintf(fixture->text, sizeof fixture->text, "#define COUNT %uu\n%s", count, SOURCE);
    REQUIRE(length > 0 && (size_t)length < sizeof fixture->text);
    fixture->source = (ScFrontendSource){ .path = "io_extent.sc", .text = fixture->text, .length = (size_t)length };
    sc_frontend_init(fe, &(ScFrontendOptions){ .sources = &fixture->source, .source_count = 1,
                                               .target = target, .diagnostics = diagnostics });
    return sc_frontend_run(fe, SC_STAGE_CHECKED);
}

/* Exercise the runtime checks independently of the static proofs. The slice
 * has one byte left, but the first byte outside it is still in the array. */
static void change_checked_literal(ScFrontend *fe, IoCase kind) {
    unsigned calls = 0;
    for (ScExtentCheck *check = fe->sema.extent_checks; check != nullptr; check = check->next) {
        REQUIRE(check->seen && check->proven);
        ScExpr *value = check->call->call.args[check->length_arg];
        if (kind == OUTSIDE_INDEX) {
            const ScExpr *arg = check->call->call.args[check->pointer_args[0]];
            REQUIRE(arg->kind == SC_EXPR_UNARY && arg->unary.op == SC_TOK_AMP);
            const ScExpr *subscript = arg->unary.operand;
            REQUIRE(subscript->kind == SC_EXPR_INDEX);
            value = subscript->index.index;
        }
        REQUIRE(value->kind == SC_EXPR_BINARY && value->binary.op == SC_TOK_PLUS);
        ScExpr *literal = value->binary.rhs;
        REQUIRE(literal->kind == SC_EXPR_INT && literal->int_lit.val == 1);
        literal->int_lit.val = 2;
        ++calls;
    }
    REQUIRE(calls == 2);
}

static void check_run(const char *program, const char *input, IoCase kind, int trap, bool filc) {
    static const char *const write_output[] = { "12B:1\n", "12:0\n", "12", "1" };
    static const char *const read_output[] = { "F12:1:81\n", "F12:0:66\n", "F12", "F1" };
    const char *expected = input == nullptr ? write_output[kind] : read_output[kind];
    bool traps = kind == ONE_PAST_VIEW || kind == OUTSIDE_INDEX;
    Result result = run_command_timeout((const char *const[]){ program, input, nullptr }, 5);
    if (result.status != (traps ? -trap : 0) || result.out.size != strlen(expected) ||
        memcmp(result.out.data, expected, result.out.size) != 0 ||
        (traps && filc ? strstr(result.err.data, "llvm trap intrinsic") == nullptr : result.err.size != 0)) {
        fprintf(stderr, "FAIL %s case %u (%s): status %d, stdout <%s>, stderr <%s>\n",
                program, (unsigned)kind, input == nullptr ? "write" : "read", result.status,
                result.out.data, result.err.data);
        exit(1);
    }
    free_result(result);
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
    REQUIRE(diagnostics != nullptr && check_source(&fe, &fixture, &target, diagnostics, 2) < SC_STAGE_CHECKED);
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
        REQUIRE(check_source(&fe, &fixture, &target, stderr, zero ? 0 : 1) == SC_STAGE_CHECKED);
        if (kind == ONE_PAST_VIEW || kind == OUTSIDE_INDEX) change_checked_literal(&fe, kind);
        const char *read_path = kind == ONE_PAST_VIEW ? blocked : input;
        const ScCBackendOptions c = { .compiler = "/opt/fil/bin/filcc", .filc = true, .output_path = filc };
        REQUIRE(sc_cbackend_build(&fe, &c));
        check_run(filc, nullptr, kind, SIGTRAP, true);
        check_run(filc, read_path, kind, SIGTRAP, true);
        REQUIRE(unlink(filc) == 0 && unlink(emitted) == 0);

        for (unsigned retain = 0; retain <= 1; ++retain) {
            const ScNativeOptions options = { .retain_bounds_checks = retain != 0 };
            ScNativeImage image;
            char error[192];
            ScNativeStatus status = sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema,
                                                       &fe.tu, &options, &image, error, sizeof error);
            if (status != SC_NATIVE_OK) fprintf(stderr, "%s\n", error);
            REQUIRE(status == SC_NATIVE_OK);
            REQUIRE(sc_native_write_executable(&image, &target, &fe.intern, &fe.sources, false, native));
            sc_native_image_destroy(&image);
            check_run(native, nullptr, kind, native_trap, false);
            check_run(native, read_path, kind, native_trap, false);
            REQUIRE(unlink(native) == 0);
        }
        sc_frontend_destroy(&fe);
    }

    REQUIRE(close(writer) == 0 && unlink(blocked) == 0 && unlink(input) == 0 && rmdir(work) == 0);
    puts("PASS byte-slice I/O checks zero and exact fit, traps before I/O beyond the view, and evaluates arguments in order");
    return 0;
}

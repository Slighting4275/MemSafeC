#define _POSIX_C_SOURCE 200809L

#include "backend/native.h"
#include "driver/frontend.h"
#include "test_process.h"

#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

static unsigned selected_vector_blocks(const ScLirProgram *program) {
    unsigned count = 0;
    for (size_t i = 0; i < program->func_count; ++i) {
        const ScLirFunc *function = &program->funcs[i];
        for (uint32_t j = 0; j < function->block_count; ++j) {
            const ScLirBlock *block = &function->blocks[j];
            if (!block->simd_body) continue;
            bool vector_op = false;
            for (size_t k = 0; k < block->inst_count; ++k) {
                const ScLirInst *inst = &block->insts[k];
                if (!inst->is_dead && (sc_lir_op_is(inst->op, SC_OP_SIMD_ONE) ||
                                       sc_lir_op_is(inst->op, SC_OP_SIMD_LANES))) {
                    vector_op = true;
                    break;
                }
            }
            REQUIRE(vector_op);
            ++count;
        }
    }
    return count;
}

static void check(const char *triple, bool avx2, bool scalar, TestRunner runner) {
    ScTargetInfo target;
    REQUIRE(sc_target_parse(triple, &target));
    target.x86_avx2 = avx2;
    const ScFrontendSource source = { .path = "tests/m10c/boundaries.sc" };
    const ScFrontendOptions frontend = {
        .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr,
    };
    ScFrontend fe;
    sc_frontend_init(&fe, &frontend);
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    const ScNativeOptions options = { .retain_bounds_checks = scalar };
    ScNativeImage image;
    char error[256];
    ScNativeStatus status = sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema, &fe.tu,
                                               &options, &image, error, sizeof error);
    if (status != SC_NATIVE_OK) fprintf(stderr, "Native SIMD probe: %s\n", error);
    REQUIRE(status == SC_NATIVE_OK);
    const unsigned vectors = selected_vector_blocks(&image.lir);
    REQUIRE(scalar ? vectors == 0 : vectors > 0);

    char dir[] = "build/vector-validation.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    char binary[128];
    int length = snprintf(binary, sizeof binary, "%s/probe", dir);
    REQUIRE(length > 0 && (size_t)length < sizeof binary);
    REQUIRE(sc_native_write_executable(&image, &target, &fe.intern, &fe.sources, false, binary));
    sc_native_image_destroy(&image);
    sc_frontend_destroy(&fe);

    unsigned sum = 0;
    for (unsigned i = 1; i <= 17; ++i) sum += i;
    const int expected = (int)(sum / 2 + 6);
    Result result = run_target(runner, (const char *const[]){ binary, nullptr },
                               (RunOptions){ .seconds = 30, .null_stdin = true });
    REQUIRE(result.status == expected && result.out.size == 0 && result.err.size == 0);
    free_result(result);
    const char *isa = scalar ? "retained-check scalar" : avx2 ? "AVX2"
                    : target.arch == SC_ARCH_AARCH64 ? "NEON" : "SSE2";
    printf("PASS %s %s (%s, %u vector blocks in allocated LIR, exit %d)\n", triple, isa,
           runner == TEST_RUN_DIRECT ? "native execution" : "QEMU execution", vectors, expected);
}

int main(int argc, char **argv) {
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    if (argc == 1) {
        check("x86_64-linux-gnu", false, true, TEST_RUN_DIRECT);
        check("x86_64-linux-gnu", false, false, TEST_RUN_DIRECT);
    } else if (argc == 2 && strcmp(argv[1], "--extended") == 0) {
        check("x86_64-linux-gnu", true, false, TEST_RUN_QEMU_X64_MAX);
        check("aarch64-linux-gnu", false, false, TEST_RUN_QEMU_A64);
    } else if (argc == 2 && strcmp(argv[1], "--avx2-native") == 0) {
        check("x86_64-linux-gnu", true, false, TEST_RUN_DIRECT);
    } else {
        fputs("usage: simd_validation [--extended|--avx2-native]\n", stderr);
        return EXIT_FAILURE;
    }
}

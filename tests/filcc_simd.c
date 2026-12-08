#define _POSIX_C_SOURCE 200809L
#include "filcc_workflows.h"

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { LENGTHS = 34, OFFSETS = 8, WINDOW = 42 };

static void word(FILE *file, uint64_t value) {
    fprintf(file, "0x%016" PRIx64 " ", value);
}

static void m9c_output(FILE *file) {
    static const uint64_t patterns[4][8] = {
        { INT32_MAX, (uint64_t)INT32_MIN, UINT64_MAX, 0, 1, INT32_MAX, 7, (uint64_t)-9 },
        { UINT32_MAX, 0, UINT64_C(1)<<31, 1, INT32_MAX, UINT32_MAX - 1, 5, 9 },
        { INT64_MAX, (uint64_t)INT64_MIN, UINT64_MAX, 0, 1, INT64_MAX, UINT64_C(0x100000001), (uint64_t)-9 },
        { UINT64_MAX, 0, UINT64_C(1)<<63, 1, INT64_MAX, UINT64_MAX - 1, UINT64_C(0x100000001), 9 },
    };
    for (size_t n = 0; n < LENGTHS; ++n) {
        for (size_t off = 0; off < OFFSETS; ++off) {
            word(file, n);
            word(file, off);
            for (size_t type = 0; type < 4; ++type) {
                uint64_t sum = 0;
                for (size_t i = off; i < off + n; ++i) sum += patterns[type][i % 8];
                if (type == 0) {
                    word(file, INT64_MAX + 3 * sum + n);
                    word(file, (uint32_t)(INT32_MAX + sum));
                } else if (type == 1) {
                    word(file, UINT64_MAX + sum);
                    word(file, (uint32_t)(UINT32_MAX + sum));
                } else word(file, (type == 2 ? UINT64_C(1)<<63 : UINT64_MAX) + sum);
                for (size_t i = 0; i < WINDOW; ++i) {
                    uint64_t x = patterns[type][i % 8];
                    if (i >= off && i < off + n) {
                        switch (type) {
                        case 0: ++x; break;
                        case 1: x = (x ^ 3) + 5; break;
                        case 2: --x; break;
                        default: x += UINT64_C(0x100000001); break;
                        }
                    }
                    word(file, type < 2 ? (uint32_t)x : x);
                }
            }
            fputc('\n', file);
        }
    }
    fputs("overlap ", file);
    uint32_t shared[] = { 97, 17, 6, 2, 8, 9, 5, 14, 12, 3, 100 };
    for (size_t i = 1; i <= 9; ++i) shared[i] = shared[1] + 1;
    for (size_t i = 0; i < sizeof shared / sizeof shared[0]; ++i) word(file, shared[i]);
    fputc('\n', file);
}

static void m10b_output(FILE *file) {
    static const uint32_t a32[] = { UINT32_C(1)<<31, INT32_MAX, UINT32_MAX, 0, 1, 3, UINT32_C(0x80000001), 7 };
    static const uint32_t b32[] = { UINT32_MAX, 2, UINT32_C(1)<<31, INT32_MAX, 0, UINT32_C(0x80000002), 5, 11 };
    static const uint64_t a64[] = { UINT64_C(1)<<63, INT64_MAX, UINT64_MAX, 0, 1, 3, UINT64_C(0x8000000000000001), 7 };
    static const uint64_t b64[] = { UINT64_MAX, 2, UINT64_C(1)<<63, INT64_MAX, 0, UINT64_C(0x8000000200000001), 5, 11 };
    for (size_t n = 0; n < LENGTHS; ++n) {
        for (size_t off = 0; off < OFFSETS; ++off) {
            uint64_t hashes[6] = {};
            uint64_t narrow_dot = 0, signed_dot = 0, unsigned_dot = 0;
            for (size_t i = 0; i < WINDOW; ++i) {
                uint64_t values[6] = { 170, 170, 170, 170, 170, 170 };
                if (i >= off && i < off + n) {
                    size_t k = i - off, a = (off + 1 + k) % 8, b = (off + 2 + k) % 8;
                    uint32_t x = a32[a], y = b32[b];
                    uint64_t wide = (uint64_t)x * y;
                    values[0] = x + y;
                    values[1] = x ^ y;
                    values[2] = (uint32_t)wide;
                    values[3] = a64[a] - b64[b];
                    values[4] = a64[a] * b64[b];
                    values[5] = (uint64_t)(int64_t)(int32_t)x + b64[b];
                    narrow_dot += wide;
                    signed_dot += (uint64_t)((int64_t)(int32_t)x * (int64_t)(int32_t)y);
                    unsigned_dot += wide;
                }
                for (size_t j = 0; j < 6; ++j) hashes[j] = (hashes[j] ^ values[j]) * UINT64_C(1099511628211);
            }
            word(file, n);
            word(file, off);
            for (size_t j = 0; j < 6; ++j) word(file, hashes[j]);
            word(file, (uint32_t)narrow_dot);
            word(file, signed_dot);
            word(file, unsigned_dot);
            fputc('\n', file);
        }
    }
    for (size_t alias = 0; alias < 2; ++alias) {
        fputs(alias == 0 ? "overlap-a " : "overlap-b ", file);
        for (unsigned i = 0; i < 20; ++i) word(file, i <= 17 ? 7 + i * (i + 1) / 2 : 7 + i);
        fputc('\n', file);
    }
    fputs("adjacent ", file);
    for (unsigned i = 0; i < 20; ++i) word(file, i >= 8 && i < 16 ? 2 * (7 + i - 8) : 7 + i);
    fputc('\n', file);
}

typedef struct Probe {
    const char *name, *arg;
    uint64_t numeric;
    bool overflow, traps;
} Probe;

static void matrix(bool multi) {
    const char *work = multi ? "build/m10b" : "build/m9c";
    const char *edge = multi ? "tests/m10b/edges.sc" : "tests/m9c/vector_edges.sc";
    const char *trip = multi ? edge : "tests/m9c/vector_traps.sc";
    static const Probe i_probes[] = {
        { "i32-reduction", "i", 0x80000000, true, false }, { "i64-reduction", "l", INT64_MAX, true, false },
        { "widened-reduction", "w", UINT64_C(1)<<63, true, false }, { "i32-update", "u", 0x80000000, true, false },
        { "checked-control", "s", INT64_MAX, false, false }, { "unsigned-control", "c", 1, false, false },
        { "bounds-control", "v", 15, false, false }, { "unproven-bounds", "b", 0, false, true },
    };
    static const Probe m_probes[] = {
        { "m", "m", UINT32_MAX-1, true, false }, { "d", "d", 132, true, false },
        { "w", "w", UINT64_C(0x8000000000000086), true, false }, { "b", "b", 0, false, true },
        { "u", "u", UINT64_C(0xfffffffc00000002), false, false },
    };
    const Probe *probes = multi ? m_probes : i_probes;
    size_t count = multi ? sizeof m_probes / sizeof m_probes[0] : sizeof i_probes / sizeof i_probes[0];
    make_dir(work);
    Path path, image;
    path_format(path, "%s/expected.stdout", work);
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr);
    if (multi) m10b_output(file);
    else m9c_output(file);
    REQUIRE(fclose(file) == 0);
    Blob expected = read_file(path);
    path_format(path, "%s/results.tsv", work);
    FILE *log = fopen(path, "w");
    REQUIRE(log != nullptr);
    fputs(multi ? "configuration\tmode\tcase\texit\n" : "configuration\tcase\tmode\texit\n", log);
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        if (!backend_available(b)) { puts("SKIP AVX2 execution: no host support or emulator"); continue; }
        const char *name = backend_names[b];
        if (!multi) {
            path_format(image, "%s/%s-matrix.exe", work, name);
            build_test(b, image, (const char *const[]){ edge, nullptr }, nullptr);
        }
        for (unsigned checked = 0; checked <= 1; ++checked) {
            const char *mode = checked ? (multi ? "checked" : "trap-overflow") : "wrap";
            if (multi || checked) {
                path_format(image, "%s/%s-%s.exe", work, name, mode);
                build_test(b, image, (const char *const[]){ trip, nullptr },
                    (const char *const[]){ checked ? "--trap-overflow" : nullptr, nullptr });
            }
            if (!checked) {
                Result r = run_test(b, image, nullptr);
                path_format(path, "%s/%s.stdout", work, name);
                put_blob(path, r.out);
                if (r.status != 0 || r.err.size != 0 || !blob_equal(r.out, expected)) {
                    fprintf(stderr, "FAIL [%s] %s matrix exited %d, stdout saved to %s\n%s",
                            multi ? "M10b" : "M9c", name, r.status, path, r.err.data);
                    exit(1);
                }
                free_result(r);
                fprintf(log, "%s\t%s\t%s\t0\n", name, multi ? mode : "matrix", multi ? "matrix" : mode);
                if (!multi) {
                    path_format(image, "%s/%s-%s.exe", work, name, mode);
                    build_test(b, image, (const char *const[]){ trip, nullptr }, nullptr);
                }
            }
            for (size_t i = 0; i < count; ++i) {
                const Probe *p = &probes[i];
                Result r = run_test(b, image, (const char *const[]){ p->arg, nullptr });
                fprintf(log, "%s\t%s\t%s\t%d\n", name, multi ? mode : p->name, multi ? p->name : mode, r.status);
                if (p->traps || (checked && p->overflow))
                    require_result(p->name, r, trap_status(b), "entered\n", trap_message(b));
                else {
                    Path out;
                    path_format(out, "entered\n0x%016" PRIx64 "%s", p->numeric, multi ? " done\n" : "\ncompleted\n");
                    require_result(p->name, r, 0, out, nullptr);
                }
            }
        }
        printf("PASS [%s] %s length/offset matrix, overlap and trap checks\n", multi ? "M10b" : "M9c", name);
    }
    free(expected.data);
    REQUIRE(fclose(log) == 0);
}

static void inline_runtime(void) {
    make_dir("build/m10a");
    const TestBackend backends[] = { BACKEND_SSE2, BACKEND_NEON, BACKEND_WIN64 };
    const char *const args[] = { nullptr, "s", "b", "o", "d" };
    const char *const expected[] = { "", "ABODF\n", "AB", "ABO", "ABOD" };
    for (size_t i = 0; i < sizeof backends / sizeof backends[0]; ++i) {
        TestBackend b = backends[i];
        Path image;
        path_format(image, "build/m10a/%s.exe", backend_names[b]);
        build_test(b, image, (const char *const[]){ "tests/m10a/inlining.sc", nullptr },
                   (const char *const[]){ "--trap-overflow", nullptr });
        for (size_t j = 0; j < sizeof args / sizeof args[0]; ++j) {
            require_result(backend_names[b], run_test(b, image, (const char *const[]){ args[j], nullptr }),
                           j < 2 ? (int)(j * 3) : trap_status(b), expected[j], j < 2 ? nullptr : trap_message(b));
        }
        printf("PASS [M10a] %s: 2 normal runs and 3 ordered traps\n", backend_names[b]);
    }
}

static void cpu_features(void) {
    const char *source = "tests/m10c/boundaries.sc";
    const char *rejected = "build/m10c/rejected-output";
    make_dir("build/m10c");
    REQUIRE(unlink(rejected) == 0 || errno == ENOENT);
    static const char *const options[][5] = {
        { "build", "--backend=native", "--cpu-features=avx512" },
        { "build", "--backend=native", "--cpu-features=sse2,avx2" },
        { "build", "--backend=native", "--cpu-features=" },
        { "build", "--backend=native", "--cpu-features" },
        { "build", "--backend=native", "--cpu-features=sse2", "--cpu-features=avx2" },
        { "build", "--backend=native", "--cpu-features=avx2", "--target=aarch64-linux-gnu" },
        { "build", "--backend=native", "--target=aarch64-macos", "--cpu-features=sse2" },
        { "build", "--cpu-features=avx2" }, { "build", "--backend=filcc", "--cpu-features=avx2" },
        { "check", "--cpu-features=avx2" }, { "emit-c", "--cpu-features=avx2" },
        { "verify-filc", "--cpu-features=avx2" },
    };
    for (size_t i = 0; i < sizeof options / sizeof options[0]; ++i) {
        Args a = {};
        add_arg(&a, compiler);
        append_args(&a, options[i]);
        append_args(&a, (const char *const[]){ "-o", rejected, source, nullptr });
        require_result("CPU feature selection", run_command(a.items), 2, "", "error[SC0012]");
        REQUIRE(access(rejected, F_OK) != 0);
    }
    const char *plain = "build/m10c/boundaries-default", *explicit = "build/m10c/boundaries-sse2";
    const char *avx2 = "build/m10c/boundaries-avx2";
    const char *const inputs[] = { source, nullptr };
    build_test(BACKEND_SSE2, plain, inputs, nullptr);
    build_test(BACKEND_SSE2, explicit, inputs, (const char *const[]){ "--cpu-features=sse2", nullptr });
    Blob a = read_file(plain), b = read_file(explicit);
    REQUIRE(blob_equal(a, b));
    free(a.data);
    free(b.data);
    Blob dis = command_output((const char *const[]){ "llvm-objdump", "-d", "--no-show-raw-insn", plain, nullptr });
    REQUIRE(strstr(dis.data, "%ymm") == nullptr && strstr(dis.data, "vzeroupper") == nullptr);
    free(dis.data);
    build_test(BACKEND_AVX2, avx2, inputs, nullptr);
    dis = command_output((const char *const[]){ "llvm-objdump", "-d", "--no-show-raw-insn", avx2, nullptr });
    char *state;
    unsigned prologues = 0, calls = 0, returns = 0;
    bool clean = false, reduction = false, exit_clear = false;
    for (char *line = strtok_r(dis.data, "\n", &state); line != nullptr; line = strtok_r(nullptr, "\n", &state)) {
        char op[24], args[144] = {};
        uint64_t address;
        if (sscanf(line, " %" SCNx64 ": %23s %143[^\n]", &address, op, args) < 2) continue;
        if (strcmp(op, "pushq") == 0 && strcmp(args, "%rbp") == 0 && ++prologues == 2) break;
        if (prologues != 1) continue;
        if (strcmp(op, "vextracti128") == 0) reduction = true;
        if (strcmp(op, "vzeroupper") == 0) {
            clean = true;
            if (reduction && calls == 0) exit_clear = true;
        } else if (strstr(args, "%ymm") != nullptr) clean = false;
        else if (strcmp(op, "callq") == 0) {
            REQUIRE(clean && (args[0] == '*') == (calls == 0));
            ++calls;
            clean = false;
        } else if (strcmp(op, "retq") == 0) {
            REQUIRE(clean);
            ++returns;
            clean = false;
        } else if (reduction && calls == 0 && (strcmp(op, "jmp") == 0 || strcmp(op, "jmpq") == 0))
            REQUIRE(exit_clear);
    }
    free(dis.data);
    REQUIRE(prologues == 2 && calls == 2 && returns == 1 && exit_clear);
    if (backend_available(BACKEND_AVX2))
        require_result("AVX2 boundary execution", run_test(BACKEND_AVX2, avx2, nullptr), 82, "", nullptr);
    puts("PASS [M10c] CPU feature diagnostics, portable SSE2 and AVX2 upper-lane cleanup");
}

void simd_workflow(const char *mode) {
    if (strcmp(mode, "m9c") == 0) matrix(false);
    else if (strcmp(mode, "m10b") == 0) matrix(true);
    else if (strcmp(mode, "m10a") == 0) inline_runtime();
    else if (strcmp(mode, "m10c") == 0) cpu_features();
    else REQUIRE(false);
}

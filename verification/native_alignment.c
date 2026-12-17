#define _POSIX_C_SOURCE 200809L

#include "backend/native.h"
#include "backend/native_storage.h"
#include "backend/sha256.h"
#include "driver/frontend.h"
#include "test_process.h"
#include "arena.h"

#include <inttypes.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static const char fixture[] = "verification/native_alignment.sc";

typedef struct Target {
    const char *triple, *file;
    TestRunner runner;
} Target;

static const Target targets[] = {
    { "x86_64-linux-gnu", "linux-x86_64", TEST_RUN_DIRECT },
    { "aarch64-linux-gnu", "linux-aarch64", TEST_RUN_QEMU_A64 },
    { "x86_64-windows-msvc", "windows-x86_64.exe", TEST_RUN_WINE },
    { "x86_64-macos", "macos-intel", TEST_RUN_DIRECT },
    { "aarch64-macos", "macos-arm64", TEST_RUN_DIRECT },
};

static uint32_t word_at(const uint8_t *bytes) {
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static const ScFuncSpan *span_for(const ScNativeImage *image, const ScInterner *intern, const char *name) {
    for (size_t i = 0; i < image->obj.func_count; ++i) {
        const ScFuncSpan *span = &image->obj.funcs[i];
        if (strcmp(sc_intern_str(intern, span->name), name) == 0) {
            REQUIRE(span->start_off < span->end_off && span->end_off <= image->obj.code_len);
            return span;
        }
    }
    return nullptr;
}

/* Decode only the prologues used by this fixture. The compiler supplies the
 * function boundaries, while sizes and saved-register displacements come
 * from the instruction bytes. */
static uint32_t x86_frame(const uint8_t *bytes, size_t size, bool win, unsigned *saves) {
    REQUIRE(size >= 11 && word_at(bytes) == UINT32_C(0xe5894855));
    uint32_t frame = 0;
    size_t pos = 4;
    if (memcmp(bytes + pos, (const uint8_t[]){ 0x48, 0x81, 0xec }, 3) == 0) {
        frame = word_at(bytes + pos + 3);
        pos += 7;
    } else if (win && bytes[pos] == 0x49 && bytes[pos + 1] == 0xbb) {
        static const uint8_t probe[] = {
            0x48, 0x81, 0xec, 0, 0x10, 0, 0, 0x84, 0x04, 0x24,
            0x49, 0x81, 0xeb, 0, 0x10, 0, 0, 0x49, 0x81, 0xfb, 0, 0x10, 0, 0,
            0x0f, 0x87, 0xe2, 0xff, 0xff, 0xff, 0x4c, 0x29, 0xdc, 0x84, 0x04, 0x24,
        };
        REQUIRE(size >= pos + 10 + sizeof probe);
        frame = word_at(bytes + pos + 2);
        REQUIRE(word_at(bytes + pos + 6) == 0 && frame > 4096);
        pos += 10;
        REQUIRE(memcmp(bytes + pos, probe, sizeof probe) == 0);
        pos += sizeof probe;
    }
    REQUIRE(frame % 16 == 0 && frame <= INT32_MAX);
    uint32_t used = 0, registers = 0;
    while (size - pos >= 7 && (bytes[pos] == 0x48 || bytes[pos] == 0x4c) &&
           bytes[pos + 1] == 0x89 && (bytes[pos + 2] & 0xc7) == 0x85) {
        unsigned reg = ((bytes[pos + 2] >> 3) & 7u) + (bytes[pos] == 0x4c ? 8u : 0u);
        if (reg != 3 && reg < 12) break;
        REQUIRE((registers & (1u << reg)) == 0);
        registers |= 1u << reg;
        used += 8;
        REQUIRE(used <= frame && word_at(bytes + pos + 3) == 0u - used);
        pos += 7;
        ++*saves;
    }
    return frame;
}

static uint32_t arm_frame(const uint8_t *bytes, size_t size, unsigned *saves) {
    REQUIRE(size >= 12 && word_at(bytes) == UINT32_C(0xa9bf7bfd) &&
            word_at(bytes + 4) == UINT32_C(0x910003fd));
    uint32_t frame = 0;
    size_t pos = 8;
    uint32_t op = word_at(bytes + pos);
    if ((op & UINT32_C(0xffc003ff)) == UINT32_C(0xd10003ff)) {
        frame = (op >> 10) & 4095;
        pos += 4;
    } else if ((op & UINT32_C(0xff80001f)) == UINT32_C(0xd2800010)) {
        uint64_t extended = (uint64_t)((op >> 5) & 65535u) << (16 * ((op >> 21) & 3u));
        pos += 4;
        while (size - pos >= 4) {
            op = word_at(bytes + pos);
            if ((op & UINT32_C(0xff80001f)) != UINT32_C(0xf2800010)) break;
            unsigned shift = 16 * ((op >> 21) & 3u);
            extended = (extended & ~(UINT64_C(65535) << shift)) | (uint64_t)((op >> 5) & 65535u) << shift;
            pos += 4;
        }
        REQUIRE(size - pos >= 4 && word_at(bytes + pos) == UINT32_C(0xcb3063ff));
        REQUIRE(extended >= 4096 && extended <= INT32_MAX);
        frame = (uint32_t)extended;
        pos += 4;
    }
    REQUIRE(frame % 16 == 0);
    uint32_t used = 0, registers = 0;
    while (size - pos >= 4) {
        op = word_at(bytes + pos);
        unsigned reg = op & 31u;
        if ((op & UINT32_C(0xffe00fe0)) != UINT32_C(0xf80003a0) || reg < 19 || reg > 28) break;
        REQUIRE((registers & (1u << reg)) == 0);
        registers |= 1u << reg;
        used += 8;
        REQUIRE(used <= frame && ((op >> 12) & 511u) == ((0u - used) & 511u));
        pos += 4;
        ++*saves;
    }
    return frame;
}

static void replace_entry(ScNativeImage *image, const ScInterner *intern, const char *name,
                          const uint8_t *bytes, size_t count) {
    const ScFuncSpan *span = span_for(image, intern, name);
    REQUIRE(span != nullptr && span->end_off - span->start_off >= count);
    memcpy(image->obj.code + span->start_off, bytes, count);
}

static void observe(ScNativeImage *image, const ScInterner *intern, const ScTargetInfo *target) {
    if (target->arch == SC_ARCH_X86_64) {
        bool win = target->os == SC_OS_WINDOWS;
        const uint8_t pointer[] = { 0x48, 0x89, win ? 0xc8 : 0xf8, 0xc3 }; /* rax = rcx/rdi; ret */
        const uint8_t stack[] = { 0x48, 0x89, 0xe0, 0xc3 }; /* rax = rsp; ret */
        const uint8_t sret[] = { 0x48, 0x89, win ? 0x09 : 0x3f, /* [rcx/rdi] = rcx/rdi */
                                0x48, 0xc7, win ? 0x41 : 0x47, 8, 22, 0, 0, 0,
                                0x48, 0xc7, win ? 0x41 : 0x47, 16, 23, 0, 0, 0,
                                0x48, 0x89, win ? 0xc8 : 0xf8, 0xc3 };
        replace_entry(image, intern, "observe_address", pointer, sizeof pointer);
        replace_entry(image, intern, "observe_call", stack, sizeof stack);
        if (win) replace_entry(image, intern, "observe_copy", pointer, sizeof pointer);
        replace_entry(image, intern, "make_large", sret, sizeof sret);
    } else {
        const uint8_t pointer[] = { 0xc0, 0x03, 0x5f, 0xd6 }; /* x0 unchanged; ret */
        const uint8_t stack[] = { 0xe0, 0x03, 0x00, 0x91, 0xc0, 0x03, 0x5f, 0xd6 }; /* x0 = sp; ret */
        const uint8_t sret[] = { 0x08, 0x01, 0x00, 0xf9, /* [x8] = x8 */
                                0xc9, 0x02, 0x80, 0xd2, 0x09, 0x05, 0x00, 0xf9,
                                0xe9, 0x02, 0x80, 0xd2, 0x09, 0x09, 0x00, 0xf9,
                                0xc0, 0x03, 0x5f, 0xd6 };
        replace_entry(image, intern, "observe_address", pointer, sizeof pointer);
        replace_entry(image, intern, "observe_call", stack, sizeof stack);
        replace_entry(image, intern, "observe_copy", pointer, sizeof pointer);
        replace_entry(image, intern, "make_large", sret, sizeof sret);
    }
}

static bool aligned(uint64_t address, uint64_t align) { return address != 0 && address % align == 0; }

static void check_output(FILE *input, const ScTargetInfo *target, bool instrumented) {
    uint64_t a[23];
    for (size_t i = 0; i < sizeof a / sizeof a[0]; ++i) {
        char line[24];
        REQUIRE(fgets(line, sizeof line, input) != nullptr && line[0] >= '0' && line[0] <= '9');
        errno = 0;
        char *end;
        uintmax_t value = strtoumax(line, &end, 10);
        REQUIRE(errno == 0 && value <= UINT64_MAX && end[0] == '\n' && end[1] == '\0');
        a[i] = (uint64_t)value;
    }
    REQUIRE(fgetc(input) == EOF && !ferror(input));
    if (!instrumented) {
        for (size_t i = 0; i < sizeof a / sizeof a[0]; ++i)
            REQUIRE(a[i] == (i == 10 || i == 12 ? 66 : i == 13 ? 21 : 0));
        return;
    }
    static const uint8_t requirements[] = { 1, 2, 4, 8, 1, 1, 8, 1, 8, 8 };
    for (size_t i = 0; i < sizeof requirements; ++i) REQUIRE(aligned(a[i], requirements[i]));
    REQUIRE(a[5] - a[4] == 9 && a[7] - a[6] == 1 && a[8] - a[6] == 16);
    REQUIRE(a[10] != 0 && a[10] % 16 == (target->arch == SC_ARCH_AARCH64 ? 0 : 8));
    REQUIRE(aligned(a[11], 8));
    if (target->os == SC_OS_WINDOWS) REQUIRE(aligned(a[12], 16));
    else if (target->arch == SC_ARCH_AARCH64) REQUIRE(aligned(a[12], 8));
    else REQUIRE(a[12] == 66);
    REQUIRE(aligned(a[13], target->os == SC_OS_WINDOWS ? 16 : 8));

    static const uint32_t extents[] = { 1, 2, 4, 8, 9, 24 };
    for (size_t i = 0; i < sizeof extents / sizeof extents[0]; ++i) {
        REQUIRE(aligned(a[14 + i], 8));
        if (i != 0) REQUIRE(a[14 + i] - a[13 + i] == ((extents[i - 1] + 7u) & ~7u));
    }
    REQUIRE(a[14] % target->page_size == 16 && a[20] % target->page_size == 16);
    REQUIRE(a[20] != a[14] && a[21] - a[20] == 8200u * 8u && a[22] % target->page_size == 16);
}

static void check_run(const char *path, const Target *t, const ScTargetInfo *target, bool instrumented) {
    Result run = run_target(t->runner, (const char *const[]){ path, nullptr },
                            (RunOptions){ .seconds = 35, .null_stdin = true });
    if (run.status != 0 || run.err.size != 0)
        fprintf(stderr, "%s exited %d\n%s%s", path, run.status, run.out.data, run.err.data);
    REQUIRE(run.status == 0 && run.err.size == 0 && run.out.size > 0);
    FILE *input = fmemopen(run.out.data, run.out.size, "r");
    REQUIRE(input != nullptr);
    check_output(input, target, instrumented);
    REQUIRE(fclose(input) == 0);
    free_result(run);
}

static void path_to(char path[160], const char *dir, const char *mode, const char *name) {
    int n = snprintf(path, 160, "%s/%s-%s", dir, mode, name);
    REQUIRE(n > 0 && n < 160);
}

static void digest(FILE *out, const char *path) {
    Blob contents = read_file(path);
    uint8_t hash[32];
    sc_sha256((const uint8_t *)contents.data, contents.size, hash);
    free(contents.data);
    for (size_t i = 0; i < sizeof hash; ++i) fprintf(out, "%02x", hash[i]);
}

static void check_target(const Target *t, const char *dir, bool scalar, bool execute, FILE *manifest) {
    ScTargetInfo target;
    REQUIRE(sc_target_parse(t->triple, &target));
    const ScFrontendSource source = { .path = fixture };
    const ScFrontendOptions options = {
        .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr,
    };
    ScFrontend frontend;
    sc_frontend_init(&frontend, &options);
    REQUIRE(sc_frontend_run(&frontend, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    ScNativeImage image;
    char error[256];
    ScNativeStatus status = sc_native_compile(&frontend.arena, &frontend.intern, &frontend.diag,
                                               &frontend.sema, &frontend.tu,
                                               &(ScNativeOptions){ .retain_bounds_checks = scalar },
                                               &image, error, sizeof error);
    if (status != SC_NATIVE_OK) fprintf(stderr, "%s: %s\n", t->triple, error);
    REQUIRE(status == SC_NATIVE_OK);
    unsigned frames = 0, saves = 0;
    for (size_t i = 0; i < image.obj.func_count; ++i) {
        const ScFuncSpan *span = &image.obj.funcs[i];
        /* Win64 also emits a nameless process entry thunk with its own ABI. */
        if (span->name == SC_SYM_NONE) continue;
        REQUIRE(span->start_off < span->end_off && span->end_off <= image.obj.code_len);
        const uint8_t *bytes = image.obj.code + span->start_off;
        size_t size = span->end_off - span->start_off;
        uint32_t frame = target.arch == SC_ARCH_X86_64 ? x86_frame(bytes, size, target.os == SC_OS_WINDOWS, &saves)
                                                       : arm_frame(bytes, size, &saves);
        if (strcmp(sc_intern_str(&frontend.intern, span->name), "large_frame") == 0) REQUIRE(frame >= 4160);
        ++frames;
    }
    REQUIRE(frames >= 6 && saves > 0);
    char plain[160], observed[160];
    path_to(plain, dir, scalar ? "scalar-plain" : "optimized-plain", t->file);
    path_to(observed, dir, scalar ? "scalar-observed" : "optimized-observed", t->file);
    REQUIRE(sc_native_write_executable(&image, &target, &frontend.intern, &frontend.sources, false, plain));
    observe(&image, &frontend.intern, &target);
    REQUIRE(sc_native_write_executable(&image, &target, &frontend.intern, &frontend.sources, false, observed));
    sc_native_image_destroy(&image);
    sc_frontend_destroy(&frontend);
    if (execute) {
        check_run(plain, t, &target, false);
        check_run(observed, t, &target, true);
    }
    const char *kind = !execute ? "encoding only" : t->runner == TEST_RUN_DIRECT ? "direct" :
                       t->runner == TEST_RUN_WINE ? "Wine" : "QEMU";
    printf("PASS %s %s: %u decoded frames, %u saved slots, %s%s\n", t->triple,
           scalar ? "retained-check scalar" : "optimized", frames, saves, kind,
           execute ? ", 23 runtime observations" : "");
    if (manifest != nullptr) {
        fprintf(manifest, "%s{\"target\":\"%s\",\"configuration\":\"%s\","
                          "\"execution\":\"missing\",\"decoded_frames\":%u,\"decoded_saves\":%u,"
                          "\"plain\":\"%s\",\"plain_sha256\":\"", scalar ? ",\n" : "",
                t->triple, scalar ? "retained-check scalar" : "optimized", frames, saves, strrchr(plain, '/') + 1);
        digest(manifest, plain);
        fprintf(manifest, "\",\"observed\":\"%s\",\"observed_sha256\":\"", strrchr(observed, '/') + 1);
        digest(manifest, observed);
        fputs("\"}", manifest);
    }
}

static void check_runtime_arena(void) {
    ScRtArena arena = sc_rt_arena_new(0);
    for (unsigned pass = 0; pass < 2; ++pass) {
        uint8_t *data[7][3];
        for (size_t i = 0; i < 7; ++i) {
            size_t alignment = (size_t)1 << i;
            for (size_t j = 0; j < 3; ++j) {
                size_t size = j == 1 ? 8203 : 13;
                data[i][j] = sc_rt_arena_alloc(&arena, size, alignment);
                REQUIRE(aligned((uintptr_t)data[i][j], alignment));
                REQUIRE(data[i][j][0] == 0 && data[i][j][size - 1] == 0);
                data[i][j][0] = (uint8_t)(1 + i * 3 + j);
            }
        }
        for (size_t i = 0; i < 7; ++i)
            for (size_t j = 0; j < 3; ++j)
                REQUIRE(data[i][j][0] == 1 + i * 3 + j);
        sc_rt_arena_free(&arena);
        REQUIRE(arena.head == nullptr);
    }
    puts("PASS Fil-C runtime arena: 42 addresses across alignments 1, 2, 4, 8, 16, 32, 64");
}

static void check_extent_implementation(void) {
    static const uint64_t alignments[] = { 1, 2, 4, 8, 16, 32, 64, 4096, 16384 };
    size_t residues = 0;
    for (size_t i = 0; i < sizeof alignments / sizeof alignments[0]; ++i) {
        uint64_t align = alignments[i];
        /* Exercise each residue once near zero and once near the machine limit.
         * The oracle uses division and remainder instead of masking. */
        uint64_t limit = UINT64_MAX - UINT64_MAX % align;
        for (uint64_t residue = 0; residue < align; ++residue) {
            uint64_t end = UINT64_MAX;
            REQUIRE(sc_native_aligned_extent(align, residue, align, UINT64_MAX, &end));
            REQUIRE(end == (residue == 0 ? align : 2 * align));
            uint64_t used = limit - align;
            REQUIRE(sc_native_aligned_extent(used, residue, align, limit, &end));
            REQUIRE(end == (residue == 0 ? used : limit));
            if (residue != 0) {
                end = UINT64_MAX;
                REQUIRE(!sc_native_aligned_extent(used, residue, align, limit - 1, &end));
                REQUIRE(end == UINT64_MAX);
            }
            ++residues;
        }
    }
    uint64_t ignored;
    REQUIRE(!sc_native_aligned_extent(0, 8, 0, UINT64_MAX, &ignored));
    REQUIRE(!sc_native_aligned_extent(0, 8, 3, UINT64_MAX, &ignored));
    REQUIRE(!sc_native_aligned_extent(UINT64_MAX, 1, 1, UINT64_MAX, &ignored));
    REQUIRE(!sc_native_aligned_extent(UINT64_MAX, 0, 1, INT32_MAX, &ignored));
    printf("PASS production extent helper: %zu residues at low and high addresses\n", residues);
}

static void check_arena_plan(void) {
    static const uint64_t sizes[] = { 0, 1, 7, 8, 9, 65520, 65521, 65600, INT32_MAX, INT64_MAX };
    static const uint64_t pages[] = { 4096, 16384 };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof pages / sizeof pages[0]; ++i) {
        for (size_t j = 0; j < sizeof sizes / sizeof sizes[0]; ++j) {
            for (uint64_t align = 1; align <= 8; align *= 2) {
                uint64_t bytes = sizes[j] > 0 ? sizes[j] : 8;
                uint64_t padded = ((bytes + 7) / 8) * 8;
                uint64_t rounded = ((16 + padded + pages[i] - 1) / pages[i]) * pages[i];
                uint64_t mapping = rounded < 65536 ? 65536 : rounded;
                ScNativeArenaPlan plan = { 1, 1 };
                bool fits = mapping <= INT64_MAX;
                REQUIRE(sc_native_plan_arena(sizes[j], align, pages[i], &plan) == fits);
                REQUIRE(plan.object_bytes == (fits ? padded : 1));
                REQUIRE(plan.mapping_bytes == (fits ? mapping : 1));
                ++checked;
            }
        }
    }
    ScNativeArenaPlan ignored;
    REQUIRE(!sc_native_plan_arena(8, 16, 4096, &ignored));
    REQUIRE(!sc_native_plan_arena(8, 8, 0, &ignored));
    REQUIRE(!sc_native_plan_arena(8, 8, 12000, &ignored));
    REQUIRE(!sc_native_plan_arena(8, 8, 131072, &ignored));
    printf("PASS native arena plan: %zu production size/alignment/page cases and four rejected preconditions\n", checked);
}

/* Keep the fixture generated as compiler input. AArch64 exercises the first
 * 64-bit outgoing store beyond the scaled immediate range. Win64 exercises
 * the outgoing guard-page probe as well as the fixed-frame probe. */
static void check_large_call(const Target *t, const char *dir, const char *compiler, unsigned parameters) {
    char source[160], path[160], target_flag[64];
    path_to(source, dir, "wide-call", "source.sc");
    path_to(path, dir, "wide-call", t->file);
    FILE *out = fopen(source, "w");
    REQUIRE(out != nullptr);
    REQUIRE(fputs("#include <stdint.h>\nstatic int select_arguments(", out) >= 0);
    for (unsigned i = 0; i < parameters; ++i) REQUIRE(fprintf(out, "%suint64_t p%u", i == 0 ? "" : ",", i) > 0);
    REQUIRE(fprintf(out, ") { return p8 == 11 && p%u == 23 && p%u == 31 ? 0 : 1; }\n"
                         "int main(void) { return select_arguments(", parameters - 2, parameters - 1) > 0);
    for (unsigned i = 0; i < parameters; ++i) {
        unsigned value = i == 8 ? 11 : i == parameters - 2 ? 23 : i == parameters - 1 ? 31 : 0;
        REQUIRE(fprintf(out, "%s%u", i == 0 ? "" : ",", value) > 0);
    }
    REQUIRE(fputs("); }\n", out) >= 0 && fclose(out) == 0);
    int length = snprintf(target_flag, sizeof target_flag, "--target=%s", t->triple);
    REQUIRE(length > 0 && (size_t)length < sizeof target_flag);
    Result build = run_command_timeout((const char *const[]){ compiler, "build", "--backend=native",
                                      "--no-review", target_flag, "-o", path, source, nullptr }, 60);
    if (build.status != 0) fprintf(stderr, "%s%s", build.out.data, build.err.data);
    REQUIRE(build.status == 0);
    free_result(build);
    Result run = run_target(t->runner, (const char *const[]){ path, nullptr },
                            (RunOptions){ .seconds = 35, .null_stdin = true });
    REQUIRE(run.status == 0 && run.out.size == 0 && run.err.size == 0);
    free_result(run);
    printf("PASS %s wide call: %u parameters\n", t->triple, parameters);
}

static void check_emitted(const char *dir, const char *compiler, const char *filcc) {
    char source[160], path[160];
    path_to(source, dir, "filc", "emitted.c");
    path_to(path, dir, "filc", "native-alignment");
    Result emit = run_command_timeout((const char *const[]){ compiler, "emit-c", "--no-review",
                                      "-o", source, fixture, nullptr }, 30);
    if (emit.status != 0) fprintf(stderr, "%s%s", emit.out.data, emit.err.data);
    REQUIRE(emit.status == 0);
    free_result(emit);
    Result build = run_command_timeout((const char *const[]){ filcc, "-std=c23", "-Wall", "-Wextra",
                                      "-Werror", "-O3", "-fwrapv", "-Iinclude", "-Istdlib",
                                      "-o", path, source, nullptr }, 45);
    if (build.status != 0) fprintf(stderr, "%s%s", build.out.data, build.err.data);
    REQUIRE(build.status == 0);
    free_result(build);
    ScTargetInfo target = sc_target_default();
    check_run(path, &(Target){ .runner = TEST_RUN_FILC }, &target, false);
    puts("PASS emitted C23 at Fil-C -O3: fixture observable values, arena growth and reset");
}

static void reject_unrepresentable_signature(const char *dir, const char *compiler) {
    char source[160], path[160];
    path_to(source, dir, "range", "source.sc");
    path_to(path, dir, "range", "rejected");
    write_file(source, "#include <stdint.h>\n"
                       "struct Huge { uint64_t words[268435455]; };\n"
                       "uint64_t by_value(struct Huge p) { return p.words[0u]; }\n"
                       "int main(void) { return 0; }\n");
    Result result = run_command_timeout((const char *const[]){ compiler, "build", "--backend=native",
                                        "--no-review", "--target=x86_64-linux-gnu", "-o", path, source, nullptr }, 20);
    REQUIRE(result.status == 1 && strstr(result.err.data, "SC0807") != nullptr &&
            strstr(result.err.data, "native parameters exceed the signed stack offset range") != nullptr);
    free_result(result);
    puts("PASS native by-value parameter outside the signed displacement range rejected");
}

int main(int argc, char **argv) {
    if (argc == 5 && strcmp(argv[1], "--check-output") == 0) {
        ScTargetInfo target;
        REQUIRE(sc_target_parse(argv[2], &target));
        bool observed = strcmp(argv[3], "observed") == 0;
        REQUIRE(observed || strcmp(argv[3], "plain") == 0);
        FILE *input = fopen(argv[4], "r");
        REQUIRE(input != nullptr);
        check_output(input, &target, observed);
        REQUIRE(fclose(input) == 0);
        printf("{\"target\":\"%s\",\"subject\":\"%s\",\"output_checks\":\"passed\"}\n", argv[2], argv[3]);
        return 0;
    }
    bool cross = argc == 3 && strcmp(argv[1], "--cross") == 0;
    bool prepare = argc == 5 && strcmp(argv[1], "--prepare") == 0;
    bool local = argc == 3 && !cross;
    REQUIRE(local || cross || prepare);
    char dir[] = "build/native-alignment.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    FILE *manifest = nullptr;
    if (prepare) {
        REQUIRE((strlen(argv[2]) == 40 || strlen(argv[2]) == 64) && strspn(argv[2], "0123456789abcdef") == strlen(argv[2]));
        char path[160];
        path_to(path, dir, "alignment", "manifest.json");
        manifest = fopen(path, "w");
        REQUIRE(manifest != nullptr);
        fprintf(manifest, "{\"schema\":1,\"source_commit\":\"%s\",\"compiler_sha256\":\"", argv[2]);
        digest(manifest, argv[3]);
        fputs("\",\"producer_sha256\":\"", manifest);
        digest(manifest, argv[0]);
        Result version = run_command_timeout((const char *const[]){ argv[4], "--version", nullptr }, 10);
        REQUIRE(version.status == 0 && version.out.size != 0 && version.err.size == 0);
        path_to(path, dir, "alignment", "filc-version.txt");
        write_file(path, version.out.data);
        free_result(version);
        fputs("\",\"filc_version_sha256\":\"", manifest);
        digest(manifest, path);
        fputs("\",\"fixture_sha256\":\"", manifest);
        digest(manifest, fixture);
        fputs("\",\"subjects\":[\n", manifest);
        path_to(path, dir, "alignment", "source.sc");
        Blob source = read_file(fixture);
        write_file(path, source.data);
        free(source.data);
    }
    if (local) {
        check_extent_implementation();
        check_arena_plan();
        check_runtime_arena();
        check_emitted(dir, argv[1], argv[2]);
        reject_unrepresentable_signature(dir, argv[1]);
    }
    size_t first = cross || prepare ? 1 : 0;
    size_t end = cross || prepare ? sizeof targets / sizeof targets[0] : 1;
    for (size_t i = first; i < end; ++i) {
        bool execute = !prepare && i < 3;
        if (manifest != nullptr && i != first) fputs(",\n", manifest);
        check_target(&targets[i], dir, false, execute, manifest);
        check_target(&targets[i], dir, true, execute, manifest);
    }
    if (cross) {
        check_large_call(&targets[1], dir, argv[2], 4106);
        check_large_call(&targets[2], dir, argv[2], 524);
    }
    if (manifest != nullptr) {
        fputs("\n]}\n", manifest);
        REQUIRE(fclose(manifest) == 0);
        printf("Prepared native alignment evidence for four targets in %s\n", dir);
    }
}

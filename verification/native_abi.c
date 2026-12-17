#define _POSIX_C_SOURCE 200809L

#include "backend/native.h"
#include "backend/sha256.h"
#include "driver/frontend.h"
#include "test_process.h"

#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

static const char fixture[] = "verification/native_abi.sc";
static const char expected[] = "arena live\nnative ABI ok\n";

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

static uint32_t word(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool named(const ScInterner *intern, ScSymId sym, const char *name) {
    return sym != SC_SYM_NONE && strcmp(sc_intern_str(intern, sym), name) == 0;
}

static const ScFuncSpan *find_span(const ScCodeObj *obj, const ScInterner *intern, const char *name) {
    for (size_t i = 0; i < obj->func_count; ++i) {
        const ScFuncSpan *span = &obj->funcs[i];
        if (!named(intern, span->name, name)) continue;
        REQUIRE(span->start_off < span->end_off && span->end_off <= obj->code_len);
        return span;
    }
    return nullptr;
}

static int64_t signed_field(uint32_t value, unsigned bits) {
    uint64_t range = UINT64_C(1) << bits;
    return value < range / 2 ? (int64_t)value : (int64_t)value - (int64_t)range;
}

static void check_direct_call(const ScCodeObj *obj, const ScReloc *r, const ScFuncSpan *callee) {
    REQUIRE(callee != nullptr && r->offset > 0 && r->offset <= obj->code_len && obj->code_len - r->offset >= 4);
    uint32_t bits = word(obj->code + r->offset);
    int64_t destination;
    if (r->kind == SC_RELOC_ARM64_BL26) {
        REQUIRE(r->offset % 4 == 0 && bits >> 26 == 37);
        destination = r->offset + 4 * signed_field(bits & UINT32_C(0x03ffffff), 26);
    } else {
        REQUIRE(r->kind == SC_RELOC_X64_CALL_REL32 && obj->code[r->offset - 1] == 0xe8);
        destination = (int64_t)r->offset + 4 + signed_field(bits, 32);
    }
    REQUIRE(destination == callee->start_off);
}

typedef struct Slot { uint32_t lo, hi; } Slot;

static int compare_slots(const void *a, const void *b) {
    const Slot *x = a, *y = b;
    return (x->lo > y->lo) - (x->lo < y->lo);
}

static void add_slot(Slot *slots, size_t *count, int32_t offset, uint64_t bytes,
                     uint32_t align, uint32_t frame) {
    REQUIRE(offset < 0 && offset > INT32_MIN && align != 0 && offset % (int32_t)align == 0);
    uint32_t extent = (uint32_t)-offset;
    REQUIRE(bytes > 0 && bytes <= extent && extent <= frame);
    slots[(*count)++] = (Slot){ .lo = extent - (uint32_t)bytes, .hi = extent };
}

static void check_slots(const ScLirFunc *fn, uint32_t shadow) {
    uint32_t registers = fn->ra.used_callee_regs;
    unsigned saves = 0;
    while (registers != 0) {
        ++saves;
        registers &= registers - 1;
    }
    REQUIRE(fn->ra.frame_size >= shadow && fn->ra.frame_size % 16 == 0);
    uint32_t limit = fn->ra.frame_size - shadow;
    REQUIRE(saves * 8 <= limit);
    Slot *slots = calloc((size_t)fn->vreg_count * 2 + 1, sizeof *slots);
    REQUIRE(slots != nullptr);
    size_t count = 0;
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        for (size_t i = 0; i < block->inst_count; ++i) {
            const ScLirInst *ins = &block->insts[i];
            if (ins->is_dead || ins->op != LIR_ALLOCA) continue;
            REQUIRE(ins->dst < fn->vreg_count);
            add_slot(slots, &count, fn->ra.alloca_slot[ins->dst], ins->imm > 0 ? (uint64_t)ins->imm : 8,
                     ins->stack_align < 8 ? 8 : ins->stack_align, limit);
        }
    }
    for (uint32_t v = 0; v < fn->vreg_count; ++v) {
        int32_t slot = fn->ra.vreg_to_slot[v];
        if (slot == 0) continue;
        REQUIRE(fn->ra.vreg_to_reg[v] < 0 &&
                (fn->ra.vreg_to_simd == nullptr || fn->ra.vreg_to_simd[v] < 0) &&
                (fn->ra.remat == nullptr || !fn->ra.remat[v].active));
        add_slot(slots, &count, slot, 8, 8, limit);
    }
    qsort(slots, count, sizeof *slots, compare_slots);
    uint32_t end = saves * 8;
    for (size_t i = 0; i < count; ++i) {
        REQUIRE(slots[i].lo >= end);
        end = slots[i].hi;
    }
    free(slots);
}

/* Recover the architectural register and byte displacement from the emitted
 * instruction. Debug moves locate candidate instructions and name the vreg.
 * They do not supply the address arithmetic or the memory width. */
static int64_t x86_spill(const uint8_t *code, uint32_t low, const ScDebugMove *m) {
    static const unsigned dwarf_gpr[] = { 0, 2, 1, 3, 7, 6, 4, 5, 8, 9, 10, 11, 12, 13, 14, 15 };
    REQUIRE(m->start >= low + (m->defines ? 0u : 7u));
    const uint8_t *p = code + m->start - (m->defines ? 0 : 7);
    REQUIRE((p[0] == 0x48 || p[0] == 0x4c) && p[1] == (m->defines ? 0x89 : 0x8b) &&
            (p[2] & 0xc7u) == 0x85u);
    unsigned reg = ((p[2] >> 3) & 7u) + (p[0] == 0x4c ? 8u : 0u);
    REQUIRE(dwarf_gpr[reg] == m->reg);
    return signed_field(word(p + 3), 32);
}

static int64_t arm_fp_address(const uint8_t *code, uint32_t pc, uint32_t low) {
    int64_t displacement = 0;
    /* The fixture reaches both immediate address forms, with at most two
     * add/sub operations. Larger constant-materialization forms are separate. */
    for (unsigned i = 0; i < 2; ++i) {
        REQUIRE(pc >= low + 4);
        pc -= 4;
        uint32_t op = word(code + pc);
        REQUIRE((op & UINT32_C(0xbf80001f)) == UINT32_C(0x91000010));
        uint32_t magnitude = ((op >> 10) & 4095u) << ((op & UINT32_C(0x00400000)) != 0 ? 12 : 0);
        displacement += (op & UINT32_C(0x40000000)) != 0 ? -(int64_t)magnitude : (int64_t)magnitude;
        unsigned base = (op >> 5) & 31u;
        if (base == 29) return displacement;
        REQUIRE(base == 16);
    }
    fail_at(__FILE__, __LINE__, "spill address reaches the frame pointer");
}

static int64_t arm_spill(const uint8_t *code, uint32_t low, const ScDebugMove *m, unsigned *materialized) {
    REQUIRE(m->start >= low + (m->defines ? 0u : 4u));
    uint32_t pc = (m->defines ? m->end : m->start) - 4;
    uint32_t op = word(code + pc);
    REQUIRE((op & 31u) == m->reg);
    uint32_t unscaled = m->defines ? UINT32_C(0xf80003a0) : UINT32_C(0xf84003a0);
    if ((op & UINT32_C(0xffe00fe0)) == unscaled) {
        return signed_field((op >> 12) & 511u, 9);
    }
    uint32_t indirect = m->defines ? UINT32_C(0xf9000200) : UINT32_C(0xf9400200);
    REQUIRE((op & ~UINT32_C(31)) == indirect);
    ++*materialized;
    return arm_fp_address(code, pc, low);
}

typedef struct SpillEvidence { unsigned stores, loads, across, materialized; } SpillEvidence;

static SpillEvidence inspect_spills(const ScNativeImage *image, const ScTargetInfo *target,
                                    const ScInterner *intern) {
    const ScCodeObj *obj = &image->obj;
    const ScFuncSpan *span = find_span(obj, intern, "spill_pressure");
    const ScFuncSpan *callee = find_span(obj, intern, "nested_call");
    REQUIRE(span != nullptr);
    uint32_t last_call = 0;
    for (size_t i = 0; i < obj->reloc_count; ++i) {
        const ScReloc *r = &obj->relocs[i];
        if (r->offset < span->start_off || r->offset >= span->end_off ||
            !named(intern, r->target_sym, "nested_call")) continue;
        check_direct_call(obj, r, callee);
        if (r->offset > last_call) last_call = r->offset;
    }
    REQUIRE(last_call != 0);
    const ScLirFunc *fn = nullptr;
    for (size_t i = 0; i < image->lir.func_count; ++i)
        if (image->lir.funcs[i].name == span->name) fn = &image->lir.funcs[i];
    REQUIRE(fn != nullptr);
    uint8_t *crosses = calloc(fn->vreg_count, 1);
    REQUIRE(crosses != nullptr);
    SpillEvidence result = {};
    for (size_t i = 0; i < obj->debug_move_count; ++i) {
        const ScDebugMove *m = &obj->debug_moves[i];
        if (m->start < span->start_off || m->start >= span->end_off) continue;
        REQUIRE(m->vreg < fn->vreg_count);
        int32_t slot = fn->ra.vreg_to_slot[m->vreg];
        /* FP argument capture records are register observations. The spill
         * itself has a separate GPR store record for its raw scalar bits. */
        if (slot == 0 || m->reg >= (target->arch == SC_ARCH_X86_64 ? 17 : 32)) continue;
        REQUIRE(m->end <= span->end_off && span->end_off - m->start >= 7);
        int64_t actual = target->arch == SC_ARCH_X86_64 ? x86_spill(obj->code, span->start_off, m)
                         : arm_spill(obj->code, span->start_off, m, &result.materialized);
        REQUIRE(actual == slot);
        if (m->defines) {
            ++result.stores;
            if (m->start < last_call) crosses[m->vreg] |= 1;
        } else {
            ++result.loads;
            if (m->start > last_call) crosses[m->vreg] |= 2;
        }
    }
    for (uint32_t v = 0; v < fn->vreg_count; ++v)
        if (crosses[v] == 3) ++result.across;
    free(crosses);
    REQUIRE(result.stores > 0 && result.loads > 0 && result.across > 0);
    if (target->arch == SC_ARCH_AARCH64) REQUIRE(result.materialized > 0);
    return result;
}

static void inspect_arm_arguments(const ScCodeObj *obj, const ScInterner *intern, bool apple) {
    static const uint8_t generic[][2] = { {0,8}, {8,8}, {16,8}, {24,8}, {32,8} };
    static const uint8_t darwin[][2] = { {0,4}, {4,4}, {8,4}, {12,4}, {16,4}, {24,8} };
    const uint8_t (*expected_stores)[2] = apple ? darwin : generic;
    size_t expected_count = apple ? sizeof darwin / sizeof darwin[0] : sizeof generic / sizeof generic[0];
    unsigned call_count = 0;
    for (size_t i = 0; i < obj->reloc_count; ++i) {
        const ScReloc *r = &obj->relocs[i];
        if (r->kind != SC_RELOC_ARM64_BL26 || !named(intern, r->target_sym, "hfa_fallback")) continue;
        check_direct_call(obj, r, find_span(obj, intern, "hfa_fallback"));
        ++call_count;
        const ScCodeLocation *call = nullptr;
        for (size_t j = 0; j < obj->location_count; ++j) {
            const ScCodeLocation *loc = &obj->locations[j];
            if (r->offset >= loc->start_off && r->offset < loc->end_off) call = loc;
        }
        REQUIRE(call != nullptr && call->start_off % 4 == 0 && r->offset + 4 <= obj->code_len);
        size_t stores = 0;
        for (uint32_t pc = call->start_off; pc < r->offset; pc += 4) {
            uint32_t op = word(obj->code + pc);
            uint32_t form = op & UINT32_C(0xffc003ff);
            if (form != UINT32_C(0xb90003e9) && form != UINT32_C(0xf90003e9)) continue;
            uint32_t width = form == UINT32_C(0xb90003e9) ? 4 : 8;
            uint32_t offset = ((op >> 10) & 4095u) * width;
            REQUIRE(stores < expected_count && expected_stores[stores][0] == offset &&
                    expected_stores[stores][1] == width);
            ++stores;
        }
        REQUIRE(stores == expected_count);
    }
    REQUIRE(call_count == 1);
}

static void replace(ScCodeObj *obj, const ScInterner *intern, const char *name,
                    const uint8_t *code, size_t size) {
    const ScFuncSpan *span = find_span(obj, intern, name);
    REQUIRE(span != nullptr && size <= span->end_off - span->start_off);
    memcpy(obj->code + span->start_off, code, size);
}

#define REPLACE(obj, intern, name, ...) do { \
    const uint8_t code[] = { __VA_ARGS__ }; \
    replace(obj, intern, name, code, sizeof code); \
} while (0)

/* These test-only leaves read ABI carriers directly and return their bits.
 * The separate return leaf supplies a mixed result through the published ABI.
 * The original program also executes every production body without edits. */
static void observe(ScCodeObj *o, const ScInterner *in, const ScTargetInfo *target) {
    if (target->arch == SC_ARCH_AARCH64) {
        /* x0 already contains the integer, x1 contains the double, s2 the third float. */
        REPLACE(o, in, "mixed_integer", 0xc0,0x03,0x5f,0xd6);
        REPLACE(o, in, "mixed_fp",      0xe0,0x03,0x01,0xaa, 0xc0,0x03,0x5f,0xd6);
        REPLACE(o, in, "hfa_bits",      0x40,0x00,0x26,0x1e, 0xc0,0x03,0x5f,0xd6);
        /* ldr w0,[sp,#12 (Darwin) or #16 (AAPCS64)] */
        REPLACE(o, in, "hfa_fallback",  0xe0,target->os == SC_OS_MACOS ? 0x0f : 0x13,0x40,0xb9, 0xc0,0x03,0x5f,0xd6);
        /* mov x0,#23; movz x1,#0x3ff8,lsl #48; ret */
        REPLACE(o, in, "return_mixed",  0xe0,0x02,0x80,0xd2, 0x01,0xff,0xe7,0xd2, 0xc0,0x03,0x5f,0xd6);
    } else if (target->os == SC_OS_WINDOWS) {
        REPLACE(o, in, "mixed_integer", 0x48,0x8b,0x01,0xc3);
        REPLACE(o, in, "mixed_fp",      0x48,0x8b,0x41,0x08,0xc3);
        REPLACE(o, in, "hfa_bits",      0x8b,0x41,0x08,0xc3);
        REPLACE(o, in, "hfa_fallback",  0x48,0x8b,0x44,0x24,0x50, 0x8b,0x40,0x08,0xc3);
        REPLACE(o, in, "return_mixed",  0x48,0x89,0xc8, 0x48,0xc7,0x01,23,0,0,0,
                0x48,0xba,0,0,0,0,0,0,0xf8,0x3f, 0x48,0x89,0x51,0x08,0xc3);
    } else {
        REPLACE(o, in, "mixed_integer", 0x48,0x89,0xf8,0xc3);
        REPLACE(o, in, "mixed_fp",      0x66,0x48,0x0f,0x7e,0xc0,0xc3);
        REPLACE(o, in, "hfa_bits",      0x66,0x0f,0x7e,0xc8,0xc3);
        REPLACE(o, in, "hfa_fallback",  0x8b,0x44,0x24,0x18,0xc3);
        REPLACE(o, in, "return_mixed",  0x48,0xba,0,0,0,0,0,0,0xf8,0x3f,
                0x66,0x48,0x0f,0x6e,0xc2, 0xb8,23,0,0,0,0xc3);
    }
}

static void reject_release(ScCodeObj *obj, const ScInterner *intern) {
    static const uint8_t syscall[] = { 0xb8, 11, 0, 0, 0, 0x0f, 0x05 };
    static const uint8_t error[] = { 0x48, 0xc7, 0xc0, 0xea, 0xff, 0xff, 0xff }; /* rax = -EINVAL */
    const ScFuncSpan *span = find_span(obj, intern, "release_arena");
    REQUIRE(span != nullptr);
    unsigned replacements = 0;
    for (uint32_t pc = span->start_off; pc <= span->end_off - sizeof syscall; ++pc) {
        if (memcmp(obj->code + pc, syscall, sizeof syscall) != 0) continue;
        memcpy(obj->code + pc, error, sizeof error);
        ++replacements;
    }
    REQUIRE(replacements >= 2);
}

static void artifact_path(char out[160], const char *dir, const char *mode, const char *name) {
    int n = snprintf(out, 160, "%s/%s-%s", dir, mode, name);
    REQUIRE(n > 0 && n < 160);
}

static void compare_execution(const char *file, TestRunner runner, bool release_failure) {
    Result run = run_target(runner, (const char *const[]){ file, nullptr },
                            (RunOptions){ .seconds = 35, .null_stdin = true });
    if (run.status != (release_failure ? target_trap_status(runner) : 0) || run.err.size != 0 ||
        strcmp(run.out.data, release_failure ? "arena live\n" : expected) != 0) {
        fprintf(stderr, "%s returned %d\nstdout: %sstderr: %s", file, run.status, run.out.data, run.err.data);
        exit(EXIT_FAILURE);
    }
    free_result(run);
}

static void digest(FILE *out, const char *path) {
    Blob contents = read_file(path);
    uint8_t hash[32];
    sc_sha256((const uint8_t *)contents.data, contents.size, hash);
    free(contents.data);
    for (size_t i = 0; i < sizeof hash; ++i) fprintf(out, "%02x", (unsigned)hash[i]);
}

static void compile(const Target *t, const char *dir, bool scalar, bool execute, FILE *manifest) {
    ScTargetInfo target;
    REQUIRE(sc_target_parse(t->triple, &target));
    const ScFrontendSource source = { .path = fixture };
    const ScFrontendOptions options = {
        .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr,
    };
    ScFrontend fe;
    sc_frontend_init(&fe, &options);
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    ScNativeImage image;
    char error[256];
    ScNativeStatus status = sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema, &fe.tu,
                                              &(ScNativeOptions){ .retain_bounds_checks = scalar, .debug_info = true },
                                              &image, error, sizeof error);
    if (status != SC_NATIVE_OK) fprintf(stderr, "%s: %s\n", t->triple, error);
    REQUIRE(status == SC_NATIVE_OK);
    for (size_t f = 0; f < image.lir.func_count; ++f) check_slots(&image.lir.funcs[f], target.shadow_space);
    SpillEvidence spills = inspect_spills(&image, &target, &fe.intern);
    if (target.arch == SC_ARCH_AARCH64) inspect_arm_arguments(&image.obj, &fe.intern, target.os == SC_OS_MACOS);
    char plain[160], observed[160];
    artifact_path(plain, dir, scalar ? "scalar-plain" : "optimized-plain", t->file);
    artifact_path(observed, dir, scalar ? "scalar-observed" : "optimized-observed", t->file);
    REQUIRE(sc_native_write_executable(&image, &target, &fe.intern, &fe.sources, false, plain));
    observe(&image.obj, &fe.intern, &target);
    REQUIRE(sc_native_write_executable(&image, &target, &fe.intern, &fe.sources, false, observed));
    if (execute) {
        compare_execution(plain, t->runner, false);
        compare_execution(observed, t->runner, false);
        if (target.os == SC_OS_LINUX && target.arch == SC_ARCH_X86_64) {
            char fault[160];
            artifact_path(fault, dir, scalar ? "scalar-release-fault" : "optimized-release-fault", t->file);
            reject_release(&image.obj, &fe.intern);
            REQUIRE(sc_native_write_executable(&image, &target, &fe.intern, &fe.sources, false, fault));
            compare_execution(fault, t->runner, true);
            puts("PASS native arena release failure traps before reset completes");
        }
    }
    const char *mode = !execute ? "encoding only" : t->runner == TEST_RUN_DIRECT ? "direct" :
                       t->runner == TEST_RUN_WINE ? "Wine" : "QEMU";
    printf("PASS native ABI %s %s: %u spill stores, %u reloads, %u homes across a call, %u materialized addresses (%s)\n",
           t->triple, scalar ? "scalar" : "optimized", spills.stores, spills.loads, spills.across, spills.materialized, mode);
    if (manifest != nullptr) {
        fprintf(manifest, "%s{\"target\":\"%s\",\"configuration\":\"%s\",\"execution\":\"missing\","
                          "\"spill_stores\":%u,\"spill_reloads\":%u,\"call_live_homes\":%u,"
                          "\"plain\":\"%s\",\"plain_sha256\":\"", scalar ? ",\n" : "", t->triple,
                scalar ? "retained-check scalar" : "optimized", spills.stores, spills.loads, spills.across, strrchr(plain, '/') + 1);
        digest(manifest, plain);
        fprintf(manifest, "\",\"observed\":\"%s\",\"observed_sha256\":\"", strrchr(observed, '/') + 1);
        digest(manifest, observed);
        fputs("\"}", manifest);
    }
    sc_native_image_destroy(&image);
    sc_frontend_destroy(&fe);
}

int main(int argc, char **argv) {
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){0, 0}) == 0);
    if (argc == 5 && strcmp(argv[1], "--check-output") == 0) {
        ScTargetInfo target;
        REQUIRE(sc_target_parse(argv[2], &target));
        REQUIRE(strcmp(argv[3], "plain") == 0 || strcmp(argv[3], "observed") == 0);
        Blob output = read_file(argv[4]);
        REQUIRE(output.size == sizeof expected - 1 && memcmp(output.data, expected, output.size) == 0);
        free(output.data);
        printf("{\"target\":\"%s\",\"subject\":\"%s\",\"output_checks\":\"passed\"}\n",
               target.triple, argv[3]);
        return 0;
    }
    bool cross = argc == 2 && strcmp(argv[1], "--cross") == 0;
    bool prepare = argc == 4 && strcmp(argv[1], "--prepare") == 0;
    REQUIRE(argc == 1 || cross || prepare);
    char dir[] = "build/native-abi.XXXXXX", path[160];
    REQUIRE(mkdtemp(dir) != nullptr);
    FILE *manifest = nullptr;
    if (prepare) {
        REQUIRE((strlen(argv[2]) == 40 || strlen(argv[2]) == 64) &&
                strspn(argv[2], "0123456789abcdef") == strlen(argv[2]));
        artifact_path(path, dir, "abi", "manifest.json");
        manifest = fopen(path, "w");
        REQUIRE(manifest != nullptr);
        fprintf(manifest, "{\"schema\":1,\"source_commit\":\"%s\",\"compiler_sha256\":\"", argv[2]);
        digest(manifest, argv[3]);
        fputs("\",\"producer_sha256\":\"", manifest);
        digest(manifest, argv[0]);
        fputs("\",\"fixture_sha256\":\"", manifest);
        digest(manifest, fixture);
        artifact_path(path, dir, "abi", "source.sc");
        Blob source = read_file(fixture);
        write_file(path, source.data);
        free(source.data);
        artifact_path(path, dir, "abi", "expected.stdout");
        write_file(path, expected);
        fputs("\",\"expected_stdout_sha256\":\"", manifest);
        digest(manifest, path);
        fputs("\",\"subjects\":[\n", manifest);
    }
    size_t first = cross || prepare ? 1 : 0;
    size_t end = cross || prepare ? sizeof targets / sizeof targets[0] : 1;
    for (size_t i = first; i < end; ++i) {
        if (manifest != nullptr && i != first) fputs(",\n", manifest);
        compile(&targets[i], dir, false, !prepare && i < 3, manifest);
        compile(&targets[i], dir, true, !prepare && i < 3, manifest);
    }
    if (manifest != nullptr) {
        fputs("\n]}\n", manifest);
        REQUIRE(fclose(manifest) == 0);
        printf("Prepared native ABI evidence for four targets in %s\n", dir);
    }
}

#define _POSIX_C_SOURCE 200809L

#include "backend/native.h"
#include "driver/frontend.h"
#include "evidence.h"
#include "test_process.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct Capture { const char *dir; const ScInterner *intern; } Capture;
static const char *const subjects[] = { "affine", "pressure", "counter", "relay" };
static const unsigned slots[] = {3, 12, 13, 14, 15, 8, 9, 10, 11};
static const unsigned sysv_args[] = {7, 6, 2, 1, 8, 9};

static void join(char dest[static EVIDENCE_PATH_CAPACITY], const char *dir, const char *name) {
    REQUIRE(evidence_path(dest, EVIDENCE_PATH_CAPACITY, dir, name));
}

static FILE *output(const char *dir, const char *name) {
    char path[EVIDENCE_PATH_CAPACITY];
    join(path, dir, name);
    FILE *f = fopen(path, "wb");
    REQUIRE(f != nullptr);
    return f;
}

static bool word_location(ScLirAbiLoc loc, unsigned reg) {
    return loc.file == SC_ABI_GPR && loc.reg == reg && loc.width == 8 && !loc.from_mem &&
           loc.mem_off == 0 && loc.stack_off == 0;
}

static const char *operation(const ScLirInst *i, uint64_t *extra) {
    *extra = 0;
    if (i->dst2 != SC_VREG_NONE || i->trap_ovf || i->is_f32 || i->vector_float || i->vector_lanes != 0 ||
        i->sel.reads_index || (i->size_bytes != 0 && i->size_bytes != 8)) return nullptr;
    switch (i->op) {
        case LIR_ARG:
            for (unsigned a = 0; a < sizeof sysv_args / sizeof sysv_args[0]; ++a) {
                if (!word_location(i->loc, sysv_args[a])) continue;
                *extra = a;
                return "ARG";
            }
            return nullptr;
        case LIR_CONST:
            *extra = (uint64_t)i->imm;
            return "CONST";
        case LIR_ALLOCA:
            if (i->imm <= 0 || i->imm % 8 != 0 || i->stack_align > 8) return nullptr;
            *extra = (uint64_t)i->imm;
            return "ALLOCA";
        case LIR_COPY: return "COPY";
        case LIR_ADD: return "ADD";
        case LIR_SUB: return "SUB";
        case LIR_MUL: return "MUL";
        case LIR_AND: return "AND";
        case LIR_OR: return "OR";
        case LIR_XOR: return "XOR";
        case LIR_SHL: return "SHL";
        case LIR_SHR: return "SHR";
        case LIR_LOAD: return i->size_bytes == 8 && i->imm == 0 ? "LOAD" : nullptr;
        case LIR_STORE: return i->size_bytes == 8 && i->imm == 0 ? "STORE" : nullptr;
        case LIR_CMP_EQ: case LIR_CMP_NE: case LIR_CMP_LT: case LIR_CMP_LE:
        case LIR_CMP_GT: case LIR_CMP_GE: case LIR_UCMP_LT: case LIR_UCMP_LE:
        case LIR_UCMP_GT: case LIR_UCMP_GE: return sc_lir_op_name(i->op);
        case LIR_CALL:
            if (i->ret_count != 1 || !word_location(i->rets[0], 0) || i->imm != 0 ||
                i->arg_count > sizeof sysv_args / sizeof sysv_args[0]) return nullptr;
            for (size_t a = 0; a < i->arg_count; ++a)
                if (!word_location(i->abi[a], sysv_args[a])) return nullptr;
            *extra = i->callee;
            return "CALL";
        default: return nullptr;
    }
}

static bool write_program(FILE *f, const ScLirFunc *fn) {
    if (fn->param_count > 6 || fn->vreg_count > 256 || fn->vreg_count == 0 ||
        fn->block_count == 0 || fn->block_count > 64 || sc_lir_has(fn, SC_LIR_VOLATILE_ACCESS)) return false;
    fprintf(f, "ra-sysv-v1 %u %u %u\n", fn->param_count, fn->vreg_count, fn->block_count);
    for (uint32_t b = 0; b < fn->block_count; ++b) {
        const ScLirBlock *block = &fn->blocks[b];
        size_t count = 0;
        for (size_t j = 0; j < block->inst_count; ++j) count += !block->insts[j].is_dead;
        fprintf(f, "%zu\n", count);
        for (size_t j = 0; j < block->inst_count; ++j) {
            const ScLirInst *i = &block->insts[j];
            if (i->is_dead) continue;
            uint64_t extra;
            const char *name = operation(i, &extra);
            if (name == nullptr) return false;
            size_t uses = sc_lir_use_count(i), inputs = 0;
            for (size_t a = 0; a < uses; ++a) inputs += sc_lir_use(i, a) != SC_VREG_NONE;
            fprintf(f, "%s %u %" PRIu64 " %zu", name, i->dst == SC_VREG_NONE ? 256 : i->dst, extra, inputs);
            for (size_t a = 0; a < uses; ++a) {
                uint32_t operand = sc_lir_use(i, a);
                if (operand != SC_VREG_NONE) fprintf(f, " %u", operand);
            }
            fputc('\n', f);
        }
        const ScLirTerm *end = &block->term;
        if (end->kind == LIR_TERM_JMP) fprintf(f, "JUMP 256 %u 0\n", end->target);
        else if (end->kind == LIR_TERM_JNZ) fprintf(f, "BRANCH 256 %u 1 %u\n", end->target * 64 + end->false_target, end->cond);
        else if (end->kind == LIR_TERM_RET && end->ret_val2 == SC_VREG_NONE &&
                 end->ret_loc_count == 1 && word_location(end->ret_locs[0], 0))
            fprintf(f, "RETURN 256 0 1 %u\n", end->ret_val);
        else if (end->kind == LIR_TERM_NONE && count == 0) fputs("UNREACHABLE 256 0 0\n", f);
        else return false;
    }
    return true;
}

static void write_homes(const char *dir, const ScLirFunc *fn) {
    FILE *f = output(dir, "allocation.homes");
    fprintf(f, "ra-homes-v1 %u %u\n", fn->ra.frame_size, fn->ra.used_callee_regs);
    for (uint32_t v = 0; v < fn->vreg_count; ++v) {
        int32_t object_depth = fn->ra.alloca_slot[v];
        if (fn->ra.vreg_to_reg[v] >= 0) {
            unsigned index = (unsigned)fn->ra.vreg_to_reg[v];
            REQUIRE(index < sizeof slots / sizeof slots[0]);
            fprintf(f, "REG %u %d\n", slots[index], -object_depth);
        } else if (fn->ra.remat != nullptr && fn->ra.remat[v].active) {
            fprintf(f, "REMAT %" PRIu64 " %d\n", (uint64_t)(int64_t)fn->ra.remat[v].value, -object_depth);
        } else {
            REQUIRE(fn->ra.vreg_to_simd == nullptr || fn->ra.vreg_to_simd[v] < 0);
            fprintf(f, "SPILL %d %d\n", -fn->ra.vreg_to_slot[v], -object_depth);
        }
    }
    REQUIRE(!ferror(f) && fclose(f) == 0);
}

static void capture(const ScLirProgram *prog, bool after, void *opaque) {
    const Capture *c = opaque;
    for (size_t fi = 0; fi < prog->func_count; ++fi) {
        const ScLirFunc *fn = &prog->funcs[fi];
        const char *name = sc_intern_str(c->intern, fn->name);
        size_t i = 0;
        while (i < sizeof subjects / sizeof subjects[0] && strcmp(name, subjects[i]) != 0) ++i;
        if (i == sizeof subjects / sizeof subjects[0]) continue;
        char dir[EVIDENCE_PATH_CAPACITY];
        join(dir, c->dir, name);
        const char *filename = after ? "after-allocation.lir" : "before-allocation.lir";
        FILE *f = output(dir, filename);
        bool supported = write_program(f, fn);
        REQUIRE(!ferror(f) && fclose(f) == 0);
        if (!supported) {
            f = output(dir, filename);
            REQUIRE(fputs("UNSUPPORTED\n", f) >= 0 && fclose(f) == 0);
        }
        if (after && supported) write_homes(dir, fn);
    }
}

static void expect(const char *const *cmd, int status) {
    Result result = run_command_timeout(cmd, 30);
    if (result.status != status) fprintf(stderr, "%s output for %s:\n%s%s", cmd[0], cmd[1], result.out.data, result.err.data);
    REQUIRE(result.status == status);
    if (result.out.size != 0) fputs(result.out.data, stdout);
    free_result(result);
}

static void mutate_homes(const char *checker, const char *dir, bool rematerialized) {
    char path[EVIDENCE_PATH_CAPACITY], saved[EVIDENCE_PATH_CAPACITY];
    join(path, dir, "allocation.homes");
    join(saved, dir, "original.homes");
    REQUIRE(rename(path, saved) == 0);
    FILE *from = fopen(saved, "rb"), *to = output(dir, "allocation.homes");
    REQUIRE(from != nullptr);
    char line[128];
    unsigned changed = 0;
    while (fgets(line, sizeof line, from) != nullptr) {
        int depth, object;
        uint64_t value;
        if (!rematerialized && sscanf(line, "SPILL %d %d", &depth, &object) == 2) {
            ++changed;
            REQUIRE(fprintf(to, "SPILL 0 %d\n", object) > 0);
        } else if (rematerialized && sscanf(line, "REMAT %" SCNu64 " %d", &value, &object) == 2) {
            ++changed;
            REQUIRE(fprintf(to, "REMAT %" PRIu64 " %d\n", value ^ UINT64_C(1), object) > 0);
        } else REQUIRE(fputs(line, to) >= 0);
    }
    REQUIRE(feof(from) && fclose(from) == 0 && fclose(to) == 0 && changed != 0);
    expect((const char *const[]){ checker, dir, nullptr }, 1);
    REQUIRE(rename(saved, path) == 0);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 4);
    static const char fixture[] = "verification/register_allocation.sc";
    char root[] = "build/register-allocation.XXXXXX";
    REQUIRE(mkdtemp(root) != nullptr);
    FILE *source_input = fopen(fixture, "rb"), *source_archive = output(root, "source.sc");
    REQUIRE(source_input != nullptr);
    int ch;
    while ((ch = fgetc(source_input)) != EOF) REQUIRE(fputc(ch, source_archive) != EOF);
    REQUIRE(!ferror(source_input) && fclose(source_input) == 0 && fclose(source_archive) == 0);
    for (size_t i = 0; i < sizeof subjects / sizeof subjects[0]; ++i) {
        char path[EVIDENCE_PATH_CAPACITY];
        join(path, root, subjects[i]);
        REQUIRE(mkdir(path, 0700) == 0);
    }
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu", &target));
    const ScFrontendSource source = { .path = fixture };
    ScFrontend fe;
    sc_frontend_init(&fe, &(ScFrontendOptions){
        .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr,
    });
    REQUIRE(sc_frontend_run(&fe, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    Capture context = {root, &fe.intern};
    ScNativeImage image;
    char error[256];
    ScNativeStatus status = sc_native_compile(&fe.arena, &fe.intern, &fe.diag, &fe.sema, &fe.tu,
                                              &(ScNativeOptions){.observe_allocation = capture, .observation_context = &context},
                                              &image, error, sizeof error);
    if (status != SC_NATIVE_OK) fputs(error, stderr);
    REQUIRE(status == SC_NATIVE_OK);
    char leaf[EVIDENCE_PATH_CAPACITY], producer[EVIDENCE_PATH_CAPACITY], driver[EVIDENCE_PATH_CAPACITY];
    join(leaf, root, "affine");
    join(producer, leaf, "native-image");
    join(driver, leaf, "driver-image");
    REQUIRE(sc_native_write_executable(&image, &target, &fe.intern, &fe.sources, false, producer));
    expect((const char *const[]){argv[2], "build", "--backend=native", "--no-review", "-o", driver, fixture, nullptr}, 0);
    REQUIRE(evidence_same_file(producer, driver));
    expect((const char *const[]){driver, nullptr}, 0);
    bool span_written = false;
    for (size_t i = 0; i < image.obj.func_count; ++i) {
        const ScFuncSpan *s = &image.obj.funcs[i];
        if (strcmp(sc_intern_str(&fe.intern, s->name), "affine") != 0) continue;
        FILE *f = output(leaf, "machine-span.txt");
        REQUIRE(fprintf(f, "x86-span-v1 %u %u\n", s->start_off, s->end_off - s->start_off) > 0 && fclose(f) == 0);
        span_written = true;
    }
    REQUIRE(span_written);
    for (size_t i = 0; i < sizeof subjects / sizeof subjects[0]; ++i) {
        char path[EVIDENCE_PATH_CAPACITY];
        join(path, root, subjects[i]);
        expect((const char *const[]){argv[1], path, nullptr}, i == 3 ? 2 : 0);
    }
    expect((const char *const[]){argv[1], leaf, "--machine", nullptr}, 0);
    char pressure[EVIDENCE_PATH_CAPACITY];
    join(pressure, root, "pressure");
    expect((const char *const[]){argv[1], pressure, "--machine", nullptr}, 2);
    mutate_homes(argv[1], pressure, false);
    mutate_homes(argv[1], leaf, true);
    REQUIRE(allocation_evidence(root, argv[2], argv[0], argv[3], true));
    if (strcmp(argv[3], "unbound") != 0)
        expect((const char *const[]){argv[1], "--bundle", root, argv[2], argv[0], argv[3], nullptr}, 0);
    sc_native_image_destroy(&image);
    sc_frontend_destroy(&fe);
    printf("PASS production register allocation summary: 3 accepted, 1 unsupported, 1 linked machine subject, 2 mutations rejected in %s\n", root);
}

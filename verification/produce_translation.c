#define _POSIX_C_SOURCE 200809L

#include "backend/native.h"
#include "driver/frontend.h"
#include "evidence.h"
#include "test_process.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct Case { const char *name; int expected; uint64_t changed_constant; } Case;
static const Case cases[] = {
    { "tv_mix", 0, 16 }, { "tv_wrap", 0, 1 }, { "tv_local", 0, 21 }, { "tv_array", 0, 9 },
    { "tv_convert", 0, 6 }, { "tv_constant", 0, 42 }, { "tv_nonlinear", 2, 0 }, { "tv_branch", 2, 0 },
};

typedef struct Capture { const char *root; const ScInterner *intern; } Capture;

static void path_in(char path[EVIDENCE_PATH_CAPACITY], const char *root, const char *file) {
    REQUIRE(evidence_path(path, EVIDENCE_PATH_CAPACITY, root, file));
}

static void copy_file(const char *from, const char *to) {
    Blob file = read_file(from);
    FILE *out = fopen(to, "wb");
    REQUIRE(out != nullptr && fwrite(file.data, 1, file.size, out) == file.size && fclose(out) == 0);
    free(file.data);
}

static bool export_instruction(FILE *out, const ScLirInst *ins, unsigned arguments) {
    if (ins->is_dead) return true;
    if (ins->trap_ovf || ins->mutable_def || ins->vector_lanes != 0 || ins->lane_bytes != 0 ||
        ins->vector_float || ins->is_f32 || ins->sel.form != 0 || ins->sel.flags_only ||
        ins->sel.reads_index || ins->arg_count != 0 || ins->ret_count != 0) return false;
    switch (ins->op) {
        case LIR_ARG: {
            static const unsigned sysv[] = { 7, 6, 2, 1 };
            if (arguments > sizeof sysv / sizeof sysv[0] || ins->loc.file != SC_ABI_GPR ||
                ins->loc.width != 8 || ins->loc.from_mem || ins->loc.mem_off != 0 ||
                ins->loc.stack_off != 0) return false;
            for (unsigned i = 0; i < arguments; ++i) {
                if (ins->loc.reg == sysv[i]) {
                    fprintf(out, "ARG %u %u 0\n", ins->dst, i);
                    return true;
                }
            }
            return false;
        }
        case LIR_CONST:
            fprintf(out, "CONST %u %" PRIu64 " 0\n", ins->dst, (uint64_t)ins->imm);
            return true;
        case LIR_COPY:
            if (ins->size_bytes != 0 && ins->size_bytes != 8) return false;
            fprintf(out, "COPY %u %u 0\n", ins->dst, ins->a);
            return true;
        case LIR_ALLOCA:
            if (ins->imm <= 0 || ins->imm % 8 != 0 || (ins->size_bytes != 0 && ins->size_bytes != 8) ||
                ins->slice_descriptor || ins->narrow_slot) return false;
            fprintf(out, "SLOT %u %" PRId64 " 0\n", ins->dst, ins->imm / 8);
            return true;
        case LIR_LOAD:
            if (ins->size_bytes != 8 || ins->imm != 0) return false;
            fprintf(out, "LOAD %u %u 0\n", ins->dst, ins->a);
            return true;
        case LIR_STORE:
            if (ins->size_bytes != 8 || ins->imm != 0 || ins->slice_descriptor) return false;
            fprintf(out, "STORE %u %u 0\n", ins->a, ins->b);
            return true;
        case LIR_ADD:
        case LIR_SUB:
        case LIR_MUL:
        case LIR_SHL:
        case LIR_SHR:
            if (ins->size_bytes != 0 && ins->size_bytes != 8) return false;
            fprintf(out, "%s %u %u %u\n", sc_lir_op_name(ins->op), ins->dst, ins->a, ins->b);
            return true;
        default:
            return false;
    }
}

static void observe_fold(const ScLirFunc *function, size_t index, bool after, void *context) {
    const Capture *capture = context;
    const char *name = sc_intern_str(capture->intern, function->name);
    bool chosen = false;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        if (strcmp(name, cases[i].name) == 0) chosen = true;
    }
    if (!chosen) return;
    (void)index;
    char dir[EVIDENCE_PATH_CAPACITY], path[EVIDENCE_PATH_CAPACITY];
    path_in(dir, capture->root, name);
    path_in(path, dir, after ? "after.lir" : "before.lir");
    FILE *out = fopen(path, "wb");
    REQUIRE(out != nullptr);
    if (function->block_count != 1 || function->contents != 0 || !function->inline_scalar_return) {
        fputs("unsupported\n", out);
    } else {
        const ScLirBlock *block = &function->blocks[0];
        fprintf(out, "tv-lir-v1 x86_64-linux-gnu first-fold %u %u\n", function->param_count, function->vreg_count);
        bool supported = true;
        for (size_t i = 0; supported && i < block->inst_count; ++i)
            supported = export_instruction(out, &block->insts[i], function->param_count);
        const ScLirTerm *term = &block->term;
        if (supported && term->kind == LIR_TERM_RET && term->ret_loc_count == 1 &&
            term->ret_locs[0].file == SC_ABI_GPR && term->ret_locs[0].width == 8 &&
            term->ret_locs[0].reg == 0 && !term->ret_locs[0].from_mem) {
            fprintf(out, "RET %u\n", term->ret_val);
        } else {
            fputs("UNSUPPORTED\n", out);
        }
    }
    REQUIRE(!ferror(out) && fclose(out) == 0);
}

static void require_status(const char *const args[], int expected) {
    Result result = run_command_timeout(args, 25);
    if (result.status != expected) fprintf(stderr, "%s%s", result.out.data, result.err.data);
    REQUIRE(result.status == expected);
    if (result.out.size != 0) REQUIRE(fputs(result.out.data, stdout) >= 0);
    free_result(result);
}

static void check_case(const char *const command[], const Case *test) {
    require_status(command, test->expected);
    if (test->expected != 0) return;
    const char *directory = command[2];
    char path[EVIDENCE_PATH_CAPACITY], saved[EVIDENCE_PATH_CAPACITY];
    path_in(path, directory, "after.lir");
    path_in(saved, directory, "saved.lir");
    REQUIRE(rename(path, saved) == 0);
    FILE *good = fopen(saved, "r"), *bad = fopen(path, "w");
    REQUIRE(good != nullptr && bad != nullptr);
    bool changed = false;
    char line[192];
    while (fgets(line, sizeof line, good) != nullptr) {
        unsigned dst;
        uint64_t constant;
        if (!changed && sscanf(line, "CONST %u %" SCNu64 " 0", &dst, &constant) == 2 &&
            constant == test->changed_constant) {
            REQUIRE(fprintf(bad, "CONST %u %" PRIu64 " 0\n", dst, constant + 1) > 0);
            changed = true;
        } else {
            REQUIRE(fputs(line, bad) >= 0);
        }
    }
    REQUIRE(changed && !ferror(good) && fclose(good) == 0 && fclose(bad) == 0);
    REQUIRE(translation_evidence_seal(directory, command[3], command[4], command[5]));
    require_status(command, 1);
    REQUIRE(rename(saved, path) == 0);
    REQUIRE(translation_evidence_seal(directory, command[3], command[4], command[5]));
}

static const ScFuncSpan *write_machine_span(const char *path, const ScNativeImage *image,
                                           const ScInterner *intern, const char *name) {
    for (size_t i = 0; i < image->obj.func_count; ++i) {
        const ScFuncSpan *span = &image->obj.funcs[i];
        if (span->is_foreign || span->is_foreign_data || span->name == SC_SYM_NONE ||
            strcmp(sc_intern_str(intern, span->name), name) != 0) continue;
        REQUIRE(span->end_off > span->start_off && span->end_off <= image->obj.code_len);
        FILE *file = fopen(path, "wb");
        REQUIRE(file != nullptr);
        REQUIRE(fprintf(file, "x86-span-v1 %u %u\n", span->start_off, span->end_off - span->start_off) > 0);
        REQUIRE(fclose(file) == 0);
        return span;
    }
    REQUIRE(false);
}

static void mutate_machine(const char *const command[], const ScCodeObj *code, const ScFuncSpan *span) {
    const char *directory = command[2];
    char driver[EVIDENCE_PATH_CAPACITY], native[EVIDENCE_PATH_CAPACITY];
    path_in(driver, directory, "driver-image");
    path_in(native, directory, "native-image");
    Blob file = read_file(driver);
    const size_t size = span->end_off - span->start_off;
    REQUIRE(size <= file.size);
    const uint8_t *body = code->code + span->start_off;
    size_t found = SIZE_MAX;
    for (size_t i = 0; i <= file.size - size; ++i) {
        if (memcmp(file.data + i, body, size) != 0) continue;
        REQUIRE(found == SIZE_MAX);
        found = i;
    }
    REQUIRE(found != SIZE_MAX);
    static const unsigned char immediate[] = { 0xb8, 42, 0, 0, 0 };
    size_t changed = SIZE_MAX;
    for (size_t i = 0; i + sizeof immediate <= size; ++i) {
        if (memcmp(body + i, immediate, sizeof immediate) != 0) continue;
        REQUIRE(changed == SIZE_MAX);
        changed = found + i + 1;
    }
    REQUIRE(changed != SIZE_MAX);
    char saved_driver[EVIDENCE_PATH_CAPACITY], saved_native[EVIDENCE_PATH_CAPACITY];
    path_in(saved_driver, directory, "saved-driver");
    path_in(saved_native, directory, "saved-native");
    REQUIRE(rename(driver, saved_driver) == 0 && rename(native, saved_native) == 0);
    file.data[changed] = 43;
    FILE *modified = fopen(driver, "wb");
    REQUIRE(modified != nullptr && fwrite(file.data, 1, file.size, modified) == file.size && fclose(modified) == 0);
    free(file.data);
    copy_file(driver, native);
    REQUIRE(translation_evidence_seal(directory, command[3], command[4], command[5]));
    Result result = run_command_timeout(command, 25);
    REQUIRE(result.status == 1 && strstr(result.err.data, "REJECT x86-64") != nullptr);
    free_result(result);
    REQUIRE(rename(saved_driver, driver) == 0 && rename(saved_native, native) == 0);
    REQUIRE(translation_evidence_seal(directory, command[3], command[4], command[5]));
    puts("PASS x86 checker rejected a changed machine return despite matching images and a rebuilt manifest");
}

static void mutate_span(const char *const command[], const ScFuncSpan *span, size_t text_size) {
    char path[EVIDENCE_PATH_CAPACITY], saved[EVIDENCE_PATH_CAPACITY];
    const char *directory = command[2];
    path_in(path, directory, "machine-span.txt");
    path_in(saved, directory, "saved-span.txt");
    REQUIRE(span->end_off < text_size && rename(path, saved) == 0);
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr && fprintf(file, "x86-span-v1 %u %u\n", span->start_off,
                                      span->end_off - span->start_off + 1u) > 0 && fclose(file) == 0);
    REQUIRE(translation_evidence_seal(directory, command[3], command[4], command[5]));
    Result result = run_command_timeout(command, 25);
    REQUIRE(result.status == 1 && strstr(result.err.data, "REJECT x86-64") != nullptr);
    free_result(result);
    REQUIRE(rename(saved, path) == 0 && translation_evidence_seal(directory, command[3], command[4], command[5]));
    puts("PASS x86 checker rejected a resealed span extending beyond the linked unwind range");
}

static bool word_type(const ScType *type) {
    return type != nullptr && type->kind == SC_TY_PRIM && type->prim == SC_PRIM_ULLONG;
}

static void write_interface(const char *path, const ScFrontend *frontend, const char *name) {
    for (size_t i = 0; i < frontend->tu.decl_count; ++i) {
        const ScDecl *decl = frontend->tu.decls[i];
        if (decl->kind != SC_DECL_FUNC || decl->func.body == nullptr ||
            strcmp(sc_intern_str(&frontend->intern, decl->name), name) != 0) continue;
        REQUIRE(!decl->func.is_variadic && word_type(decl->func.resolved_ret_type));
        for (size_t p = 0; p < decl->func.param_count; ++p)
            REQUIRE(word_type(decl->func.params[p].resolved_type));
        FILE *file = fopen(path, "wb");
        REQUIRE(file != nullptr);
        REQUIRE(fprintf(file, "tv-interface-v1 %s %zu word64\n", name, decl->func.param_count) > 0);
        REQUIRE(fclose(file) == 0);
        return;
    }
    REQUIRE(false);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 4);
    static const char source_path[] = "verification/translation.sc";
    char directory[] = "build/translation.XXXXXX";
    REQUIRE(mkdtemp(directory) != nullptr);
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char path[EVIDENCE_PATH_CAPACITY];
        path_in(path, directory, cases[i].name);
        REQUIRE(mkdir(path, 0700) == 0);
    }
    const Blob text = read_file(source_path);
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu", &target));
    const ScFrontendSource source = { .path = source_path, .text = text.data, .length = text.size };
    const ScFrontendOptions options = { .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr };
    ScFrontend frontend;
    sc_frontend_init(&frontend, &options);
    REQUIRE(sc_frontend_run(&frontend, SC_STAGE_CHECKED) == SC_STAGE_CHECKED);
    Capture capture = { directory, &frontend.intern };
    const ScNativeOptions native = { .observe_first_fold = observe_fold, .observation_context = &capture };
    ScNativeImage image;
    char diagnostic[512], executable[EVIDENCE_PATH_CAPACITY], driver[EVIDENCE_PATH_CAPACITY];
    ScNativeStatus status = sc_native_compile(&frontend.arena, &frontend.intern, &frontend.diag, &frontend.sema,
                                              &frontend.tu, &native, &image, diagnostic, sizeof diagnostic);
    if (status != SC_NATIVE_OK) fputs(diagnostic, stderr);
    REQUIRE(status == SC_NATIVE_OK);
    path_in(executable, directory, "native-image");
    path_in(driver, directory, "driver-image");
    REQUIRE(sc_native_write_executable(&image, &target, &frontend.intern, &frontend.sources, false, executable));
    require_status((const char *const[]){ argv[2], "build", "--backend=native", "--no-review",
                                         "-o", driver, source_path, nullptr }, 0);
    REQUIRE(evidence_same_file(executable, driver));
    require_status((const char *const[]){ executable, nullptr }, 0);
    const Blob version = command_output((const char *const[]){ argv[2], "--version", nullptr });
    size_t accepted = 0, unsupported = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char dir[EVIDENCE_PATH_CAPACITY], path[EVIDENCE_PATH_CAPACITY];
        path_in(dir, directory, cases[i].name);
        path_in(path, dir, "source.sc");
        copy_file(source_path, path);
        path_in(path, dir, "native-image");
        copy_file(executable, path);
        path_in(path, dir, "driver-image");
        copy_file(driver, path);
        path_in(path, dir, "compiler-version.txt");
        write_file(path, version.data);
        path_in(path, dir, "machine-span.txt");
        const ScFuncSpan *span = write_machine_span(path, &image, &frontend.intern, cases[i].name);
        path_in(path, dir, "typed-interface.txt");
        write_interface(path, &frontend, cases[i].name);
        REQUIRE(translation_evidence_seal(dir, argv[2], argv[0], argv[3]));
        check_case((const char *const[]){ argv[1], "--bundle", dir, argv[2], argv[0], argv[3], nullptr },
                   &cases[i]);
        require_status((const char *const[]){ argv[1], "--machine", dir, argv[2], argv[0], argv[3], nullptr },
                       cases[i].expected);
        if (strcmp(cases[i].name, "tv_constant") == 0) {
            mutate_machine((const char *const[]){ argv[1], "--machine", dir, argv[2], argv[0], argv[3], nullptr },
                           &image.obj, span);
            mutate_span((const char *const[]){ argv[1], "--machine", dir, argv[2], argv[0], argv[3], nullptr },
                        span, image.obj.code_len);
        }
        if (cases[i].expected == 0) ++accepted;
        else ++unsupported;
    }
    free(version.data);
    sc_native_image_destroy(&image);
    sc_frontend_destroy(&frontend);
    free(text.data);
    printf("PASS production translation summary: %zu accepted, %zu unsupported, %zu x86-64 correspondences\n",
           accepted, unsupported, accepted);
    printf("PASS production first-pass artifacts in %s\n", directory);
}

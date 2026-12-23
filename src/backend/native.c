#include "backend/native.h"

#include "backend/dwarf.h"
#include "backend/select.h"

#include <stdio.h>
#include <unistd.h>

static bool native_encode(ScInterner *intern, const ScTargetInfo *target, const ScLirProgram *lir, ScCodeObj *obj) {
    return target->arch == SC_ARCH_AARCH64 ? sc_encode_aarch64(intern, target, lir, obj)
                                          : sc_encode_x86_64(intern, target, lir, obj);
}

ScNativeStatus sc_native_compile(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                                 const ScSemaContext *sema, const ScTranslationUnit *tu,
                                 const ScNativeOptions *options, ScNativeImage *image,
                                 char *err, size_t errlen) {
    const ScTargetInfo *target = sema->target;
    *image = (ScNativeImage){ .lir = { .trap_overflow = options->trap_overflow, .debug_info = options->debug_info,
                                       .fp_reassociate = options->fp_reassociate,
                                       .retain_bounds_checks = options->retain_bounds_checks } };
    sc_codeobj_init(&image->obj);
    if (errlen > 0) err[0] = '\0';

    if (!sc_lir_lower(arena, intern, diag, target, sema, tu, &image->lir)) {
        snprintf(err, errlen, "native lowering failed");
        return SC_NATIVE_LOWERING_FAILED;
    }
    bool optimize = !options->skip_optimizer && !options->retain_bounds_checks;
    if (optimize) sc_lir_optimize_observed(arena, &image->lir, target, options->observe_first_fold,
                                           options->observe_optimization_pass, options->observation_context);
    if (target->os == SC_OS_MACOS || target->os == SC_OS_WINDOWS) {
        for (size_t f = 0; f < image->lir.func_count; ++f) {
            const ScLirFunc *fn = &image->lir.funcs[f];
            for (size_t b = 0; b < fn->block_count; ++b) {
                const ScLirBlock *block = &fn->blocks[b];
                for (size_t i = 0; i < block->inst_count; ++i) {
                    const ScLirInst *ins = &block->insts[i];
                    if (ins->is_dead || !sc_lir_op_is(ins->op, SC_OP_SYSCALL)) continue;
                    bool supported = target->os == SC_OS_MACOS
                                         ? sc_macho_runtime_import(ins->op) != SC_MACHO_IMPORT_COUNT
                                         : sc_win_runtime_supported(ins->op);
                    if (supported) continue;
                    sc_diag_error(diag, "SC0802", ins->location.span,
                                  target->os == SC_OS_MACOS
                                      ? "runtime operation is unavailable on native macOS"
                                      : "runtime operation is unavailable on native Windows");
                    return SC_NATIVE_LOWERING_FAILED;
                }
            }
        }
    }
    sc_lir_select(target, &image->lir, optimize);
    if (options->observe_allocation != nullptr)
        options->observe_allocation(&image->lir, false, options->observation_context);
    if (!sc_lir_regalloc(arena, target, &image->lir, diag)) {
        snprintf(err, errlen, "native stack layout failed");
        return SC_NATIVE_LOWERING_FAILED;
    }
    if (options->observe_allocation != nullptr)
        options->observe_allocation(&image->lir, true, options->observation_context);
    if (!native_encode(intern, target, &image->lir, &image->obj)) {
        snprintf(err, errlen, "%s", image->obj.bad_vreg ? "missing native operand" : "encoder failure");
        return SC_NATIVE_ENCODING_FAILED;
    }
    for (size_t i = 0; i < options->foreign_object_count; ++i) {
        if (!sc_link_foreign_object(&image->obj, intern, target, options->foreign_objects[i], err, errlen))
            return SC_NATIVE_FOREIGN_OBJECT_FAILED;
    }
    if (!sc_codeobj_resolve_calls(&image->obj, intern, err, errlen)) return SC_NATIVE_RESOLUTION_FAILED;
    return SC_NATIVE_OK;
}

void sc_native_image_destroy(ScNativeImage *image) {
    sc_codeobj_destroy(&image->obj);
    sc_lir_destroy(&image->lir);
}

bool sc_native_write_executable(const ScNativeImage *image, const ScTargetInfo *target,
                                const ScInterner *intern, const ScSourceManager *sources,
                                bool debug_info, const char *out_path) {
    /* ELF records the build directory. Mach-O uses it to normalize paths. */
    char source_root[4096];
    const char *debug_root = nullptr;
    if (debug_info && getcwd(source_root, sizeof source_root) != nullptr)
        debug_root = source_root;
    const ScDwarfInput dwarf = { .program = &image->lir, .intern = intern, .sources = sources,
                                 .source_root = debug_root };
    const ScDwarfInput *debug = debug_info ? &dwarf : nullptr;
    switch (target->obj_fmt) {
    case SC_OBJ_ELF64: return sc_link_elf64(target, &image->obj, debug, out_path);
    case SC_OBJ_PE32PLUS: return sc_link_pe32plus(target, &image->obj, out_path);
    case SC_OBJ_MACHO64: return sc_link_macho64(target, &image->obj, debug, out_path);
    }
    return false;
}

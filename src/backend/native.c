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
                                       .fp_reassociate = options->fp_reassociate } };
    sc_codeobj_init(&image->obj);
    if (errlen > 0) err[0] = '\0';

    if (!sc_lir_lower(arena, intern, diag, target, sema, tu, &image->lir)) {
        snprintf(err, errlen, "native lowering failed");
        return SC_NATIVE_LOWERING_FAILED;
    }
    if (!options->skip_optimizer) sc_lir_optimize(arena, &image->lir, target);
    sc_lir_select(target, &image->lir, !options->skip_optimizer);
    sc_lir_regalloc(arena, target, &image->lir);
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
    /* Mach-O debug maps name the build directory so paths stay reproducible. */
    char source_root[4096];
    const char *debug_root = nullptr;
    if (debug_info && target->obj_fmt == SC_OBJ_MACHO64 && getcwd(source_root, sizeof source_root) != nullptr)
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

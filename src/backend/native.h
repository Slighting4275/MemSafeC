#ifndef SC_BACKEND_NATIVE_H
#define SC_BACKEND_NATIVE_H

/*
 * The native compile pipeline: one checked translation unit in, one resolved
 * code object out. Owns pass order (lower, optimize, allocate registers,
 * encode for the target's architecture, add foreign objects, resolve calls)
 * and writing the executable in the target's object format.
 */

#include "backend/enc.h"
#include "backend/lir.h"
#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "common/span.h"
#include "front/ast.h"
#include "sema/typeck.h"

typedef struct ScNativeOptions {
    bool trap_overflow;
    bool debug_info;
    bool fp_reassociate;
    bool retain_bounds_checks;
    bool skip_optimizer; /* Lower and allocate only: isolates optimizer faults. */
    const char *const *foreign_objects;
    size_t foreign_object_count;
    ScLirFoldObserver observe_first_fold;
    void *observation_context;
    void (*observe_allocation)(const ScLirProgram *program, bool after, void *context);
    ScLirPassObserver observe_optimization_pass;
} ScNativeOptions;

typedef enum ScNativeStatus : uint8_t {
    SC_NATIVE_OK = 0,
    SC_NATIVE_LOWERING_FAILED,
    SC_NATIVE_ENCODING_FAILED,
    SC_NATIVE_FOREIGN_OBJECT_FAILED,
    SC_NATIVE_RESOLUTION_FAILED,
} ScNativeStatus;

/* The program a compile produced. lir stays alive for debug information. */
typedef struct ScNativeImage {
    ScLirProgram lir;
    ScCodeObj obj;
} ScNativeImage;

/* Compiles for sema->target. Always initializes image; the caller destroys it
 * whatever the status. On failure err holds a one-line reason (lowering also
 * reports through diag). */
[[nodiscard]] ScNativeStatus sc_native_compile(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                                               const ScSemaContext *sema, const ScTranslationUnit *tu,
                                               const ScNativeOptions *options, ScNativeImage *image,
                                               char *err, size_t errlen);

void sc_native_image_destroy(ScNativeImage *image);

/* Writes the executable for target's object format. With debug_info set,
 * ELF and Mach-O carry DWARF built from image->lir and sources. */
[[nodiscard]] bool sc_native_write_executable(const ScNativeImage *image, const ScTargetInfo *target,
                                              const ScInterner *intern, const ScSourceManager *sources,
                                              bool debug_info, const char *out_path);

#endif /* SC_BACKEND_NATIVE_H */

#ifndef SC_SEMA_TYPECK_H
#define SC_SEMA_TYPECK_H

#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "common/target.h"
#include "front/ast.h"
#include "sema/type.h"

/* One struct type's generated drop glue (ADR 0001): `static void
 * glue_name(struct T *)`. with_frees is the whole drop, which Backend A
 * emits; destructors_only calls the custom destructors alone, which native
 * code runs, and is nullptr when the type reaches no destructor. */
typedef struct ScDropGlue {
    const ScStructInfo *record;
    ScDecl *with_frees;
    ScDecl *destructors_only;
} ScDropGlue;

typedef struct ScSemaContext {
    ScArena *arena;
    ScInterner *intern;
    ScDiagEngine *diag;
    const ScTargetInfo *target;
    ScExtentCheck *extent_checks;

    ScStructInfo **structs;
    size_t struct_count;
    size_t struct_cap;

    ScEnumInfo **enums;
    size_t enum_count;
    size_t enum_cap;

    ScDropGlue *glue; /* in type declaration order; arena-owned */
    size_t glue_count;

    ScType *ty_void;
    ScType *ty_bool;
    ScType *ty_char;
    ScType *ty_i32;
    ScType *ty_u32;
    ScType *ty_i64;
    ScType *ty_u64;
    ScType *ty_usize;
    ScType *ty_f32;
    ScType *ty_f64;
    ScType *ty_nullptr;
    ScType *ty_error;
} ScSemaContext;

[[nodiscard]] bool sc_typecheck(ScArena *arena,
                                ScInterner *intern,
                                ScDiagEngine *diag,
                                const ScTargetInfo *target,
                                ScTranslationUnit *tu,
                                ScSemaContext *out_ctx);

/* Frees what sc_typecheck allocated outside the arena. */
void sc_sema_destroy(ScSemaContext *ctx);

#endif /* SC_SEMA_TYPECK_H */

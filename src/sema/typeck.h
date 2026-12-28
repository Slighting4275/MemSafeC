#ifndef SC_SEMA_TYPECK_H
#define SC_SEMA_TYPECK_H

#include "common/arena.h"
#include "common/diag.h"
#include "common/intern.h"
#include "common/target.h"
#include "front/ast.h"
#include "sema/type.h"

/* Generated drop glue for a whole struct or the fields left after a move.
 * Backend A emits with_frees. Native uses destructors_only when cleanup
 * reaches a custom destructor. */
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
    ScStructInfo *mutex_record;
    ScStructInfo *lock_guard_record;
    ScStructInfo *join_handle_record;
    ScStructInfo *thread_scope_record;

    ScEnumInfo **enums;
    size_t enum_count;
    size_t enum_cap;

    ScDropGlue *glue; /* whole structs in declaration order, then temporary cleanups */
    size_t glue_count;
    const ScExpr *static_slice; /* The first slice that initializes static storage, which no backend can lower. */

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

/* Whether dropping a value of type `t` calls some custom destructor. */
bool sc_type_reaches_destructor(const ScType *t);

/* Frees what sc_typecheck allocated outside the arena. */
void sc_sema_destroy(ScSemaContext *ctx);

#endif /* SC_SEMA_TYPECK_H */

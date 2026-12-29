#ifndef SC_CODEGEN_EMIT_C23_H
#define SC_CODEGEN_EMIT_C23_H

#include "common/intern.h"
#include "front/ast.h"
#include "sema/typeck.h"

#include <stdint.h>
#include <stdio.h>

typedef struct ScEmitOptions {
    bool trap_overflow;
    bool library; /* A unit linked into another program: statics it never uses must not warn. */
} ScEmitOptions;

/* A checked program and the package each of its sources belongs to. */
typedef struct ScFilcBridgeAbi {
    const ScInterner *intern;
    const ScSemaContext *sema;
    const ScTranslationUnit *tu;
    const uint32_t *tu_packages;   /* Package index of each source, tu->tu_count entries. */
    ScDecl *const *parsed_decls;   /* Every declaration at SC_STAGE_PARSED, before repeated tags are merged. */
    size_t parsed_decl_count;
} ScFilcBridgeAbi;

[[nodiscard]] bool sc_emit_c23(const ScInterner *intern,
                               const ScSemaContext *sema,
                               const ScTranslationUnit *tu,
                               const ScEmitOptions *opts,
                               FILE *out);

/* selected is indexed by source symbol ID. Return the first private tag
 * reached by a selected signature, or SC_SYM_NONE. */
[[nodiscard]] ScSymId sc_library_private_type(const ScSemaContext *sema,
                                              const ScTranslationUnit *tu, const bool *selected);

/* Writes a C header for a unit emitted with opts->library: the prototypes of
 * the functions it defines with external linkage and the types their signatures
 * reach, directly or through other types, as sc_emit_c23 emits them. A null
 * selection includes all exports. guard names the include guard. Slice types
 * have guards of their own, so one C file can include several of these headers.
 * Returns false on a write error. */
[[nodiscard]] bool sc_emit_library_header(const ScInterner *intern,
                                          const ScSemaContext *sema,
                                          const ScTranslationUnit *tu,
                                          const bool *selected,
                                          const char *guard,
                                          FILE *out);

/* Canonical module order, indexed by tu_id. The caller owns all streams. */
typedef struct ScLibraryPartition {
    const char *header_name;
    FILE *header;
    FILE *source;
} ScLibraryPartition;

[[nodiscard]] bool sc_emit_library_split(const ScSemaContext *sema, const ScTranslationUnit *tu,
                                         const ScEmitOptions *opts, const bool *selected,
                                         FILE *types, FILE *internal, const ScLibraryPartition *modules);

/* Writes sc_filc_bridge.h for one package: the prototypes of its allowed
 * [[sc::filc_extern]] functions and the types their signatures reach, laid out
 * as sc_emit_c23 emits them. A record defined only in another package's
 * private sources is left opaque unless a signature needs it by value.
 * Returns false on a write error. */
[[nodiscard]] bool sc_emit_filc_bridge_header(const ScFilcBridgeAbi *abi, uint32_t package, FILE *out);

#endif /* SC_CODEGEN_EMIT_C23_H */

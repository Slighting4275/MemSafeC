#ifndef SC_MIR_MIR_H
#define SC_MIR_MIR_H

#include "common/intern.h"
#include "common/span.h"
#include "sema/type.h"

#include <stddef.h>
#include <stdint.h>

static constexpr uint8_t SC_MAX_PLACE_DEPTH = 8;
static constexpr uint32_t SC_LOCAL_NONE = UINT32_MAX;
static constexpr uint32_t SC_BLOCK_NONE = UINT32_MAX;
static constexpr uint32_t SC_STORAGE_UNKNOWN = UINT32_MAX - 1;
static constexpr uint32_t SC_FIELD_ELEMENT = UINT32_MAX;

typedef struct ScMirFieldPath {
    const struct ScMirFieldPath *parent;
    uint32_t field;
} ScMirFieldPath;

typedef struct ScMirPlace {
    uint32_t local;
    uint32_t fields[SC_MAX_PLACE_DEPTH];
    uint8_t field_depth;
    uint8_t overlap_at; /* One-based first overlapping variant selector, or zero. */
    bool has_deref;
    bool has_index;
    const ScMirFieldPath *ref_path; /* Full projection for region analysis */
} ScMirPlace;

static inline ScMirPlace sc_place_local(uint32_t local) {
    return (ScMirPlace){ .local = local };
}

/*
 * Two places conflict if they share the same base local and neither
 * diverges on a disjoint struct field (s.a vs s.b are disjoint!).
 */
static inline bool sc_place_conflicts(ScMirPlace a, ScMirPlace b) {
    if (a.local == SC_LOCAL_NONE || b.local == SC_LOCAL_NONE) {
        return false;
    }
    if (a.local != b.local) {
        return false;
    }
    uint8_t min_d = a.field_depth < b.field_depth ? a.field_depth : b.field_depth;
    for (uint8_t i = 0; i < min_d; ++i) {
        if (a.overlap_at == i + 1 || b.overlap_at == i + 1) return true;
        if (a.fields[i] != b.fields[i]) {
            return false; /* Disjoint struct fields! */
        }
    }
    return true;
}

typedef enum ScMirStmtKind : uint8_t {
    SC_MIR_INIT = 0,          /* Local initialized (non-move value) */
    SC_MIR_MOVE,              /* dst = move src_place */
    SC_MIR_TAKE,              /* dst = _Take(src_place) (sets src_place = nullptr) */
    SC_MIR_BORROW,            /* dst = &src_place or &mut src_place */
    SC_MIR_COPY_BORROW,       /* dst = src_borrow (region equality in Polonius) */
    SC_MIR_READ_PLACE,        /* Read of a local/field place */
    SC_MIR_WRITE_PLACE,       /* Direct mutation of a local/field place */
    SC_MIR_DEREF_READ,        /* Dereference read through pointer local `src` */
    SC_MIR_DEREF_WRITE,       /* Dereference write through pointer local `dst` */
    SC_MIR_NULL_CHECK,        /* Dereference nullability check on pointer local `src` */
    SC_MIR_ASSUME_NONNULL,    /* Path-sensitive proof: local `src` != nullptr */
    SC_MIR_ASSUME_NULL,       /* Path-sensitive proof: local `src` == nullptr */
    SC_MIR_TAG_CHECK,         /* Tagged-union variant check: local `src` has tag `tag_val` */
    SC_MIR_ASSUME_TAG,        /* Path-sensitive proof: local `src` has tag `tag_val` */
    SC_MIR_RESET_TAG,         /* Reset known tag on local `dst` */
    SC_MIR_ARENA_ENTER,       /* Enter lexical arena region */
    SC_MIR_ARENA_EXIT,        /* Exit lexical arena region and invalidate its loans */
    SC_MIR_ARENA_RESET,
    SC_MIR_ARENA_FREE,
    SC_MIR_BOUNDS_CHECK,      /* Spatial bounds check */
    SC_MIR_CALL,              /* Function call (L-to-R args, two-phase activation) */
    SC_MIR_DROP,              /* Deterministic scope-exit drop of local `dst` */
    SC_MIR_RETURN_VAL,        /* Return value (checks dangling borrow escape!) */
    SC_MIR_REF,               /* Reference flow for lexical lifetime checking */
    SC_MIR_NONNULL_STORE,     /* Local `src` is stored into a non-nullable pointer slot */
} ScMirStmtKind;

typedef enum ScMirRefKind : uint8_t {
    SC_REF_COPY,              /* Copy a reference value to a temporary */
    SC_REF_ADDRESS,           /* Form a reference to a place */
    SC_REF_LOAD,              /* Load a reference value from a place */
    SC_REF_STORE,             /* Store a reference value in a place */
    SC_REF_USE,               /* Consume the value of a place */
    SC_REF_ZERO,              /* Default-initialize the reference fields */
} ScMirRefKind;

typedef struct ScMirScope {
    const struct ScMirScope *parent;
    uint32_t depth;
} ScMirScope;

/* Region analysis exports only holder IDs. Gather all inputs before
 * scattering any output, even for aliased aggregate assignments. */
typedef struct ScLoanRange {
    uint32_t first;
    uint32_t width;
    bool weak;
    bool writes_through; /* A DROP or a call may write what it refers to. */
    uint16_t written_field; /* One-based, zero covers the backing object. */
    /* For the source of a call row, by type (sc_type_ref_relation). */
    bool copied;   /* The row can hold the same reference. */
    bool derived;  /* The row can hold a reference into what this one refers to. */
    bool direct;   /* The argument itself, which the call reborrows. */
    uint32_t root; /* For a read of a call: which argument leaf it is reached from. */
    /* For a read of a call to a function with a body, or 0. */
    uint32_t input;  /* The input of the callee that it stands for, which the callee sees as one. */
    uint32_t below;  /* The input for what its memory leads to, or its own if it is that one. */
    uint32_t object; /* The arena object that holds it. */
    struct ScLoanRange *next;
} ScLoanRange;

/* Names an arena allocation by its result local. In a function with a loop, the
 * objects of its earlier runs count as another one. */
static inline uint32_t sc_loan_object(uint32_t local, bool earlier) {
    return 1 + 2 * local + earlier;
}

/* The `below` of a read that comes from a record argument itself. */
static constexpr uint32_t SC_BELOW_ANY = UINT32_MAX;

/* One substitution row per return or written reference leaf. A scalar
 * reference result adds parents to the ordinary returned-loan site. */
typedef struct ScLoanEffect {
    ScLoanRange *sources;
    ScLoanRange *destinations;
    bool returned_parent;
    bool taken; /* The destinations get the call's own mutable loan, derived from the sources. */
    bool issues;   /* Some source is derived: the row gets a loan of its own. */
    bool is_mut;   /* That loan can be written through. */
    bool may_copy;  /* That loan can also be the same reference as one of its sources. */
    struct ScLoanEffect *next;
} ScLoanEffect;

typedef struct ScLoanCall {
    ScLoanRange **reads;
    const bool *arg_writes; /* Whether it writes through an argument itself, or nullptr if unknown. */
    ScLoanEffect *effects;
    bool issues_loan; /* A row is taken. */
    uint32_t issued; /* Rows that issue a loan of their own. */
} ScLoanCall;

typedef struct ScLoanFlow {
    ScLoanRange *inputs;
    ScLoanRange *outputs;
    uint32_t width;
    bool age_allocation; /* Transfer the previous recent object before reusing its lanes. */
} ScLoanFlow;
typedef struct ScDropTransfer {
    uint32_t from, to;
    struct ScDropTransfer *next;
} ScDropTransfer;

typedef enum ScMirDropPhase : uint8_t {
    SC_MIR_DROP_COMPLETE = 0, /* Ordinary drop, or overwrite without reference lanes. */
    SC_MIR_DROP_CHECK_OLD,   /* Inspect ownership before storing the replacement. */
    SC_MIR_DROP_CAPTURED,    /* Observe the captured value after the store. */
} ScMirDropPhase;

typedef struct ScMirStmt {
    ScMirStmtKind kind;
    ScSpan span;
    ScMirPlace dst;
    ScMirPlace src;
    bool is_mut;              /* For BORROW */
    bool is_two_phase;        /* For BORROW (two-phase call argument) */
    const ScMirPlace *through; /* For BORROW: `src` as seen from the reference loaded on its path */
    bool in_unsafe;
    const ScStmt *arena_region; /* For ARENA_ENTER/EXIT and arena BORROW */
    const ScMirScope *arena_scope; /* Lexical scope enclosing ARENA_ENTER */
    int64_t tag_val;          /* For ASSUME_TAG and TAG_CHECK */
    ScSymId callee_name;      /* For CALL */
    const ScType *callee_type; /* Resolved function signature, including indirect calls */
    uint32_t *call_args;      /* Local IDs of call args */
    uint32_t *ref_args;       /* Argument values at their evaluation points */
    bool *return_sources;      /* May-return arguments for a reference result, from region solving. */
    size_t call_arg_count;
    ScMirRefKind ref_kind;
    ScMirDropPhase drop_phase; /* Only for SC_MIR_DROP */
    const ScLoanFlow *loan_flow;
    ScDropTransfer *drop_transfers;
    union { /* Disjoint statement kinds, initialized by region export. */
        const ScLoanCall *loan_call; /* CALL */
        ScLoanRange *drop_reads;    /* DROP */
    };
    ScExitAction *exit_action; /* For DROP: the exit plan action it lowers */
    /* For a MOVE out of a variable: the identifier; for an assignment's
     * WRITE_PLACE: the assignment. The move checker marks drop flags on it. */
    ScExpr *origin;
    const ScType *value_type; /* For an assignment's WRITE_PLACE: the type of the place written */
} ScMirStmt;

typedef enum ScMirTermKind : uint8_t {
    SC_TERM_NONE = 0,
    SC_TERM_GOTO,
    SC_TERM_BRANCH,
    SC_TERM_RETURN,
} ScMirTermKind;

typedef struct ScMirTerm {
    ScMirTermKind kind;
    ScSpan span;
    uint32_t target;          /* GOTO target or BRANCH true target */
    uint32_t false_target;    /* BRANCH false target */
    uint32_t cond_local;      /* Optional condition local */
} ScMirTerm;

/* What an expression does to a mutex. Only the lock check (check/lockck.c) reads
 * these, so they stay beside the statements and are not a kind of statement. */
typedef enum ScMirLockKind : uint8_t {
    SC_LOCK_NEED = 0,         /* Data that `mutex` guards is read or written */
    SC_LOCK_LEND,             /* `local` becomes a reference to data that `mutex` guards */
    SC_LOCK_GUARD,            /* `local` becomes a guard that holds `mutex` */
    SC_LOCK_TAKE,             /* sc_mutex_lock(&mutex) */
    SC_LOCK_RETURN,           /* sc_mutex_unlock(&mutex) */
    SC_LOCK_GIVE,             /* The guard in `local` goes into an object or a global */
} ScMirLockKind;

typedef struct ScMirLockStep {
    ScMirLockKind kind;
    ScSpan span;
    size_t before;            /* Index of the statement that comes after it */
    uint32_t local;
    ScSymId mutex;
    struct ScMirLockStep *next;
} ScMirLockStep;

typedef struct ScMirBlock {
    uint32_t id;
    ScMirStmt *stmts;
    size_t stmt_count;
    size_t stmt_cap;
    ScMirTerm term;

    ScMirLockStep *locks;     /* In order, from the arena */
    ScMirLockStep *last_lock;

    uint32_t *preds;
    size_t pred_count;
    size_t pred_cap;
} ScMirBlock;

typedef struct ScMirLocal {
    uint32_t id;
    ScSymId name;
    ScType *type;
    ScSpan span;
    bool is_param;
    bool is_temp;
    bool is_static;
    bool is_array_view;
    const ScMirScope *scope;
    const ScStmt *arena_region;
    const void *decl;   /* its ScStmt or ScParam, for a named variable */
} ScMirLocal;

typedef struct ScMirFunc {
    ScSymId name;
    ScSpan span;
    ScType *ret_type;
    bool is_unsafe;
    bool has_unsafe; /* It has an unsafe block. */
    bool is_static;
    bool address_taken;
    const ScSymId *requires_locks; /* The mutexes its callers hold */
    uint8_t requires_lock_count;

    ScMirLocal *locals;
    uint32_t local_count;
    uint32_t local_cap;
    uint32_t loan_slots;   /* Extra reference-bearing leaves */
    const ScType **loan_types; /* The reference type of each extra leaf, or nullptr */
    bool has_loop; /* A block can run again, so one statement can issue loans for several objects */
    ScLoanRange *incoming; /* Non-scalar formal leaves and tracked pointee leaves */
    uint32_t loan_scratch; /* Largest parallel assignment */

    ScMirBlock *blocks;
    uint32_t block_count;
    uint32_t block_cap;
} ScMirFunc;

typedef struct ScMirProgram {
    ScMirFunc *funcs;
    size_t func_count;
    bool is_complete; /* It defines main, so all of its callers are known. */
    bool is_library; /* emit-c --lib, distinct from checking a fragment without main. */
} ScMirProgram;

void sc_mir_program_destroy(ScMirProgram *prog);

#endif /* SC_MIR_MIR_H */

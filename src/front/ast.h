#ifndef SC_FRONT_AST_H
#define SC_FRONT_AST_H

#include "common/intern.h"
#include "common/span.h"
#include "front/token.h"

#include <stddef.h>
#include <stdint.h>

typedef struct ScType ScType; /* Resolved semantic type (from sema/type.h) */
typedef struct ScExpr ScExpr;
typedef struct ScStmt ScStmt;
typedef struct ScAstType ScAstType;

typedef enum ScPrimKind : uint8_t {
    SC_PRIM_VOID = 0,
    SC_PRIM_BOOL,
    SC_PRIM_CHAR,
    SC_PRIM_I8,
    SC_PRIM_U8,
    SC_PRIM_I16,
    SC_PRIM_U16,
    SC_PRIM_I32,
    SC_PRIM_U32,
    SC_PRIM_LONG,
    SC_PRIM_ULONG,
    SC_PRIM_LLONG,
    SC_PRIM_ULLONG,
    SC_PRIM_I64,
    SC_PRIM_U64,
    SC_PRIM_ISIZE,
    SC_PRIM_USIZE,
    SC_PRIM_F32,
    SC_PRIM_F64,
} ScPrimKind;

typedef enum ScAstTypeKind : uint8_t {
    SC_AST_TY_PRIM = 0,
    SC_AST_TY_NAMED,
    SC_AST_TY_PTR,
    SC_AST_TY_ARRAY,
    SC_AST_TY_SLICE,
    SC_AST_TY_AUTO,
    SC_AST_TY_TYPEOF,
    SC_AST_TY_BITINT,
    SC_AST_TY_FUNC_PTR,
} ScAstTypeKind;

struct ScAstType {
    ScAstTypeKind kind;
    ScSpan span;
    bool is_const;
    bool is_constexpr;
    bool is_volatile;
    bool is_restrict;
    bool is_owned;
    bool is_nullable;
    bool is_noescape;
    bool is_static_lt;
    ScSymId lifetime;

    union {
        ScPrimKind prim;
        struct {
            ScSymId name;
            bool is_struct_tag;
            bool is_union_tag;
            bool is_enum_tag;
        } named;
        struct {
            ScAstType *inner;
        } ptr;
        struct {
            ScAstType *elem;
            ScExpr *len_expr; /* nullptr for unsized */
        } array;
        struct {
            ScAstType *elem;
        } slice;
        struct {
            ScExpr *expr;
            ScAstType *type;
            bool unqual;
        } typeof_t;
        struct {
            uint32_t bits;
            bool is_unsigned;
        } bitint;
        struct {
            ScAstType *ret;
            ScAstType **params;
            size_t param_count;
        } func_ptr;
    };
};

typedef enum ScExprKind : uint8_t {
    SC_EXPR_INT = 0,
    SC_EXPR_FLOAT,
    SC_EXPR_BOOL,
    SC_EXPR_CHAR,
    SC_EXPR_STR,
    SC_EXPR_NULLPTR,
    SC_EXPR_IDENT,
    SC_EXPR_UNARY,
    SC_EXPR_BINARY,
    SC_EXPR_TERNARY,
    SC_EXPR_CALL,
    SC_EXPR_MEMBER,
    SC_EXPR_INDEX,
    SC_EXPR_SUBSLICE,
    SC_EXPR_TAKE,
    SC_EXPR_BIT_CAST,
    SC_EXPR_CAST,
    SC_EXPR_TYPE_QUERY,
    SC_EXPR_SIZEOF_EXPR,
    SC_EXPR_INIT_LIST,
    SC_EXPR_ARENA_ALLOC,
    SC_EXPR_DROP_FREE, /* only in compiler-built drops: free the heap memory `place` owns */
    SC_EXPR_GENERIC,   /* replaced by its selected expression during type checking */
} ScExprKind;

typedef struct ScGenericAssociation {
    ScAstType *type; /* nullptr for default */
    ScExpr *expr;
    ScSpan span;
} ScGenericAssociation;

typedef struct ScInitItem {
    ScSymId field_name; /* SC_SYM_NONE for positional */
    ScExpr *value;
    ScSpan span;
    size_t destination; /* Checked field or element index, SIZE_MAX if unresolved. */
    ScType *destination_type;
} ScInitItem;

/* Declaration identity and aliasing facts for automatic scalars and slices. */
typedef struct ScVrpBinding {
    size_t id;
    const ScType *type;
    struct ScVrpBinding *next;
    bool address_taken;
    bool written_in_defer;
} ScVrpBinding;

typedef struct ScExtentBuffer {
    size_t arg;
    const ScExpr *byte_index; /* A slice subscript checked again at runtime. */
} ScExtentBuffer;

typedef struct ScExtentCheck {
    ScExpr *call;
    int8_t length_arg;
    ScExtentBuffer buffers[2];
    uint8_t buffer_count;
    bool stdout_byte_arg; /* Backend A adapts an audited uint8_t buffer to the char ABI. */
    bool seen;
    bool proven;
    struct ScExtentCheck *next;
} ScExtentCheck;

/* A temporary that owns something no variable, parameter or field takes over.
 * Capture it when evaluated, then drop it at the full-expression boundary, or
 * drop only its remaining fields when `moved` names the one that moved out. */
typedef struct ScTemporaryDrop {
    struct ScExitAction *action; /* What MIR lowers the drop to. */
    const ScSymId *moved;        /* Field names, innermost first. */
    size_t moved_depth;
    ScSymId storage;
    ScSymId live;
    ScType *type;
    const ScStmt *drop;
    const ScStmt *drop_destructors; /* Null when native can skip capturing this temporary. */
    struct ScTemporaryDrop *next;
} ScTemporaryDrop;

typedef struct ScCallSequence {
    size_t id;
    const ScExpr *call;
    const ScType *signature;
    bool indirect;
    const struct ScCallSequence *next;
} ScCallSequence;

struct ScExpr {
    ScExprKind kind;
    ScSpan span;
    ScType *ty; /* Populated by typeck */
    /* A static initializer that is an arithmetic constant, converted to the
     * object it initializes: a sign- or zero-extended integer, or the bits of a
     * float or double. */
    uint64_t static_bits;
    bool has_static_bits;
    bool static_narrows; /* The conversion loses more than a sign, which C compilers warn about. */
    ScVrpBinding *vrp_binding; /* Only on identifier expressions. */
    ScSymId required_guard; /* Resolved guarded-global identifier; zero for other bindings. */
    bool is_array_param; /* C passes an array parameter as a pointer. */
    bool float_is_f32; /* A floating literal with the f suffix. */
    /* Drop flags (ADR 0004), set by the move checker: an identifier that
     * moves its variable clears the variable's flag, and an assignment of
     * the whole variable sets it. */
    bool clears_drop_flag;
    bool sets_drop_flag;
    bool is_drop_temporary; /* Identifier for the compiler's temporary storage. */
    ScTemporaryDrop *temporary_drops; /* Owned by this full expression, last created first. */
    ScTemporaryDrop *capture_temporary; /* Set on the expression that creates the temporary. */
    const ScCallSequence *call_sequences; /* Storage for calls in this full expression. */

    union {
        struct {
            uint64_t val;
            bool is_unsigned;
            uint8_t long_count;
            bool is_decimal;
        } int_lit;
        double float_val;
        bool bool_val;
        uint64_t char_val;
        struct {
            ScSymId str_sym;
            bool str_inexact; /* From the token: unusable as exact bytes. */
        };
        ScSymId ident;
        struct {
            ScTokKind op;
            bool is_postfix;
            ScExpr *operand;
        } unary;
        struct {
            ScTokKind op;
            ScExpr *lhs;
            ScExpr *rhs;
            /* `=` over an owned place (ADR 0002): the drop of the value it
             * replaces, or nullptr for a raw store. Set by the type checker. */
            struct ScExitAction *overwrite;
        } binary;
        struct {
            ScExpr *cond;
            ScExpr *then_expr;
            ScExpr *else_expr;
        } ternary;
        struct {
            ScExpr *callee;
            ScExpr **args;
            size_t arg_count;
            ScExtentCheck *extent_check;
            const ScCallSequence *sequence;
        } call;
        struct {
            ScExpr *base;
            ScSymId field;
            bool is_arrow;
        } member;
        struct {
            ScExpr *base;
            ScExpr *index;
            const ScExpr *crt_argc; /* Checked subscript of the CRT's argument vector. */
            bool cstr_bytes; /* Byte subscript of a proven NUL-terminated CRT argument. */
            bool bounds_elided; /* Proven 0 <= index < len by VRP */
            /* Proven by VRP only if the expression's earlier operands run first:
             * an earlier checked s[c] in the same expression bounds the cursor
             * for a remaining-length guard. Native code evaluates operands left
             * to right and honours it; Backend A's C leaves them unsequenced and
             * keeps the check. */
            bool bounds_after_check;
        } index;
        struct {
            ScExpr *base;
            ScExpr *lo;
            ScExpr *hi;
        } subslice;
        struct {
            ScExpr *place;
        } take;
        struct {
            ScAstType *target_type;
            ScExpr *expr;
        } cast;
        struct {
            ScAstType *target_type;
            ScType *resolved_type;
            uint64_t value;
            bool alignment;
        } type_query;
        struct {
            ScExpr *expr;
            uint64_t value;
        } sizeof_expr;
        struct {
            ScAstType *type; /* nullptr for bare { ... } */
            ScInitItem *items;
            size_t count;
        } init_list;
        struct {
            ScSymId arena_name;
            ScAstType *alloc_type;
            const ScStmt *region;
        } arena_alloc;
        struct {
            ScExpr *place; /* an owned pointer or slice, already known non-null */
        } drop_free;
        struct {
            ScExpr *control;
            ScGenericAssociation *associations;
            size_t count;
        } generic;
    };
};

/* The upper bound of an open sub-slice, `s[n..]`: sizeof without an operand.
 * It stands for the length of the enclosing sub-slice's base, which both
 * backends evaluate once, before the bounds, and read the length from. */
static inline bool sc_expr_is_open_end(const ScExpr *e) {
    return e->kind == SC_EXPR_SIZEOF_EXPR && e->sizeof_expr.expr == nullptr;
}

/* The base whose storage a projection accesses. */
static inline const ScExpr *sc_place_base(const ScExpr *e) {
    if (e->kind == SC_EXPR_MEMBER) return e->member.base;
    if (e->kind == SC_EXPR_INDEX) return e->index.base;
    if (e->kind == SC_EXPR_UNARY && e->unary.op == SC_TOK_STAR) return e->unary.operand;
    return nullptr;
}

static inline bool sc_place_has_index(const ScExpr *e) {
    for (; e != nullptr; e = sc_place_base(e)) {
        if (e->kind == SC_EXPR_INDEX) return true;
    }
    return false;
}

typedef struct ScSwitchCase {
    bool is_default;
    bool valid_value;
    bool fallthrough;
    ScExpr *label;
    int64_t value;
    ScStmt **stmts;
    size_t stmt_count;
    ScSpan span;
} ScSwitchCase;

typedef enum ScStmtKind : uint8_t {
    SC_STMT_BLOCK = 0,
    SC_STMT_VAR,
    SC_STMT_EXPR,
    SC_STMT_IF,
    SC_STMT_WHILE,
    SC_STMT_DO_WHILE,
    SC_STMT_FOR,
    SC_STMT_RETURN,
    SC_STMT_BREAK,
    SC_STMT_CONTINUE,
    SC_STMT_GOTO,
    SC_STMT_LABEL,
    SC_STMT_SWITCH,
    SC_STMT_DEFER,
    SC_STMT_ARENA,
    SC_STMT_ARENA_RESET,
    SC_STMT_ARENA_FREE,
    SC_STMT_STATIC_ASSERT,
} ScStmtKind;

/* The counted loop `for (size_t i = 0; i < s.len; ++i)` that the backend's
 * loop idioms start from: i is a local 64-bit unsigned binding, never
 * addressed or volatile, stepping by one from 0 to the length of the plain
 * slice s. Range analysis sets it on each such FOR; induction is nullptr on
 * every other loop. */
typedef struct ScLoopFacts {
    const ScVrpBinding *induction;
    const ScExpr *index; /* i, as the condition reads it */
    const ScExpr *bound; /* s.len */
    const ScExpr *slice; /* s */
} ScLoopFacts;

/* Cleanup on a scope exit (sema/exits.h builds it; MIR and both backends
 * lower it). Actions run in order: innermost scope first, and within one
 * scope its defers newest first, then its owned variables newest first, then
 * the arena whose body that scope is. */
typedef enum ScExitKind : uint8_t {
    SC_EXIT_DEFER,  /* run `stmt`, a deferred body */
    SC_EXIT_DROP,   /* drop the owned variable `name` */
    SC_EXIT_ARENA,  /* leave arena `stmt`, freeing its memory */
} ScExitKind;

/* Whether a dropped variable still owns its value at an exit, as the move
 * checker found it on every path there. */
typedef enum ScExitOwns : uint8_t {
    SC_OWNS_UNKNOWN, /* not analysed: drop as declared */
    SC_OWNS_YES,
    SC_OWNS_NO,      /* moved out, or never set */
    SC_OWNS_MAYBE,   /* on some paths only: check the drop flag */
} ScExitOwns;

typedef struct ScExitAction {
    ScExitKind kind;
    /* DROP only: `returned` is the variable a `return` hands to the caller
     * (never dropped); `owns` is set by the move checker (moveck.c). */
    bool returned;
    ScExitOwns owns;
    bool shadowed;       /* DROP: an inner variable of the same name hides it at this exit */
    /* DROP of the value an assignment overwrites (ADR 0002), held in `_sc_old`;
     * `in_value` when the assignment's result is used, so no statement can
     * run the drop. */
    bool overwrite;
    bool in_value;
    ScExpr *overwrite_store; /* the generated assignment in an overwrite statement */
    ScStmt *guarded_overwrite; /* block for a MAYBE overwrite of a whole variable */
    ScSymId overwrite_guard;   /* saved drop flag within that block */
    ScSymId name;
    const ScType *type;
    const void *decl;    /* DROP: the variable's ScStmt, or its ScParam */
    const ScStmt *stmt;  /* DEFER: the deferred body; ARENA: the arena statement */
    const ScExpr *glue;  /* DROP: the user drop call native code makes, or nullptr */
    /* DROP of a type with drop glue in it (ADR 0001): the whole drop with heap
     * frees, which Backend A runs; and, for an owned slice whose elements
     * reach a destructor, the destructor calls alone, which native code runs. */
    const ScStmt *drop;
    const ScStmt *drop_destructors;
    uint32_t depth;      /* lexical scope depth the action belongs to */
} ScExitAction;

typedef struct ScExitPlan {
    ScExitAction *actions;
    uint32_t count;
} ScExitPlan;

struct ScStmt {
    ScStmtKind kind;
    ScSpan span;
    /* Cleanup when control leaves this statement: a block's end (its own
     * scope; a function body's also covers the parameters), and the scopes a
     * break, continue, goto or return leaves. Set by the type checker. */
    ScExitPlan exit;

    union {
        struct {
            ScStmt **stmts;
            size_t count;
            bool is_unsafe;
        } block;
        struct {
            ScSymId name;
            ScAstType *type;
            ScType *resolved_type;
            ScExpr *init;
            ScVrpBinding *vrp_binding;
            bool is_const;
            bool is_static;
            bool used_at_compile_time;
            bool renamed_for_defer; /* A deferred use still names the outer binding. */
            bool drop_flag; /* ADR 0004: it has a drop flag, set by the move checker */
        } var;
        struct {
            ScExpr *expr;
            /* An assignment that drops what it overwrites (ADR 0002): the
             * statements both backends run in its place when the move
             * checker finds the place owns a value, ending in that drop. */
            struct ScStmt *overwrite;
        } expr;
        struct {
            ScExpr *cond;
            ScStmt *then_br;
            ScStmt *else_br;
        } if_s;
        struct {
            ScExpr *cond;
            ScStmt *body;
        } while_s;
        struct {
            ScStmt *init; /* SC_STMT_VAR or SC_STMT_EXPR or nullptr */
            ScExpr *cond;
            ScExpr *step;
            ScStmt *body;
            ScLoopFacts facts; /* set by range analysis */
        } for_s;
        struct {
            ScExpr *expr;
        } ret;
        struct {
            ScSymId label;
            const ScStmt *target_arena; /* Innermost arena still active at the destination. */
            uint32_t target_depth;
        } goto_s;
        struct {
            ScSymId label;
            ScStmt *stmt;
        } label_s;
        struct {
            ScExpr *cond;
            ScSwitchCase *cases;
            size_t case_count;
        } switch_s;
        struct {
            ScStmt *body;
        } defer_s;
        struct {
            ScSymId name;
            ScStmt *body;
            const ScStmt *parent_arena;
        } arena_s;
        struct {
            ScSymId name;
            const ScStmt *region;
        } arena_op;
        struct {
            ScExpr *cond;
            ScSymId msg;
        } static_assert_s;
    };
};

/* An expression statement whose assignment drops what it overwrites runs its
 * overwrite block where the move checker found the place owning a value on
 * some path into it; everywhere else it is the plain store it always was.
 * Unlike a scope exit, SC_OWNS_UNKNOWN (lowered before the move checker ran)
 * stores plainly: guessing a drop would free a moved-from or unset value. */
static inline const ScStmt *sc_overwrite_body(const ScStmt *s) {
    const ScStmt *body = s->expr.overwrite;
    if (body == nullptr) return nullptr;
    const ScExitAction *drop = &body->exit.actions[0];
    if (drop->owns == SC_OWNS_MAYBE) return drop->guarded_overwrite;
    return drop->owns == SC_OWNS_YES ? body : nullptr;
}

typedef struct ScParam {
    ScSymId name;
    ScAstType *type;
    ScType *resolved_type;
    ScSpan span;
    bool drop_flag; /* ADR 0004: it has a drop flag, set by the move checker */
} ScParam;

typedef struct ScFieldDecl {
    ScSymId name;
    ScAstType *type;
    ScSpan span;
    bool is_union_variant;
    ScSymId when_variant;   /* [[sc::when(ENUM_VAL)]] */
    ScSymId counted_by;     /* [[sc::counted_by(field)]] */
    ScSymId sized_by;       /* [[sc::sized_by(field)]] */
    ScExpr *bit_width;      /* C23 bitfield width (`T name : N;`), nullptr if none (M5b) */
} ScFieldDecl;

typedef struct ScEnumVariant {
    ScSymId name;
    int64_t value;
    ScSpan span;
} ScEnumVariant;

typedef enum ScDeclKind : uint8_t {
    SC_DECL_FUNC = 0,
    SC_DECL_STRUCT,
    SC_DECL_ENUM,
    SC_DECL_TYPEDEF,
    SC_DECL_GLOBAL,
    SC_DECL_STATIC_ASSERT,
} ScDeclKind;

static constexpr size_t SC_MAX_FUNC_LOCKS = 8;

typedef struct ScDecl {
    ScDeclKind kind;
    ScSymId name;
    ScSymId emitted_name; /* Mangled symbol for TU-private static decls, or SC_SYM_NONE/name. */
    uint32_t tu_id;       /* Originating translation unit index assigned by frontend_parse. */
    ScSpan span;
    /* Expanded definition and root source for whole-program tag merging. */
    const ScToken *tag_tokens;
    size_t tag_token_count;
    ScFileId tag_input;

    union {
        struct {
            ScAstType *ret_type;
            ScType *resolved_ret_type;
            ScParam *params;
            size_t param_count;
            ScStmt *body; /* nullptr if prototype */
            bool is_unsafe;
            bool is_extern;
            bool is_filc_extern;
            bool is_static;
            bool is_variadic;
            bool has_defer;
            ScVrpBinding *vrp_bindings;
            size_t vrp_binding_count;
            ScSymId requires_locks[SC_MAX_FUNC_LOCKS]; /* [[sc::requires_lock(mtx)]] */
            uint8_t requires_lock_count;
            ScType *resolved_signature;
        } func;
        struct {
            ScFieldDecl *fields;
            size_t field_count;
            bool is_union;
            bool is_forward;
            bool has_forward;
            bool is_cell;
            bool is_packed;
            ScSymId tagged_by;
            ScSymId drop_fn;
            ScSymId drop_ptr_fn;
            ScSymId *lifetime_params;
            size_t lifetime_param_count;
        } record;
        struct {
            ScEnumVariant *variants;
            size_t variant_count;
            ScAstType *underlying_type;
        } enum_d;
        struct {
            ScAstType *type;
        } typedef_d;
        struct {
            ScAstType *type;
            ScType *resolved_type;
            ScExpr *init;
            bool is_const;
            bool is_static;
            bool is_atomic;
            bool is_thread_local;
            ScSymId guarded_by; /* [[sc::guarded_by(mtx)]] */
        } global;
        struct {
            ScExpr *cond;
            ScSymId msg;
        } static_assert_d;
    };
} ScDecl;

static inline ScSymId sc_decl_emitted_name(const ScDecl *d) {
    return d->emitted_name != SC_SYM_NONE ? d->emitted_name : d->name;
}

typedef struct ScTuFilcExtern {
    const char *const *symbols;
    size_t count;
} ScTuFilcExtern;

typedef struct ScTranslationUnit {
    ScDecl **decls;
    size_t decl_count;
    uint32_t tu_count;
    const char *const *module_ids; /* Sorted root-relative paths indexed by tu_id, or null for ordinary inputs. */
    const bool *source_identifiers; /* In module mode, identifier tokens indexed by intern ID. */
    size_t source_identifier_capacity;
    const ScTuFilcExtern *tu_filc_externs; /* Per-TU package-scoped [[sc::filc_extern]] allowlist, or nullptr. */
} ScTranslationUnit;

#endif /* SC_FRONT_AST_H */

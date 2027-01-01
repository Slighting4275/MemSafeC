/*
 * The C API of parse.h over the Safe C23 parser core in parse.sc (Stage 15b).
 * This host owns ScParser state, token pre-classification, flat pool grow-and-
 * retry adapters, non-recursive O(1)-stack AST materialization, Statements /
 * Blocks / Switches / Local-Tag hoisting and Top-Level Declarations (Stage 15c),
 * ScArena allocation, ScInterner interning, ScDiagEngine reporting, and the
 * GD17-proved sc_check_source_tokens namespace/keyword guard.
 *
 * build/safec23 links this file with selfhost/parse_sc.o. Stage 0 links parse.c.
 */

#include "front/parse.h"
#include "parse_sc.h" /* Generated from parse.sc by the bootstrap. */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static constexpr uint32_t SC_PARSE_NONE = 4294967295U;

#define SAME_TOK(name) static_assert((int)PARSE_TOK_##name == (int)SC_TOK_##name)
SAME_TOK(EOF);
SAME_TOK(ERROR);
SAME_TOK(IDENT);
SAME_TOK(LIFETIME);
SAME_TOK(INT_LIT);
SAME_TOK(FLOAT_LIT);
SAME_TOK(CHAR_LIT);
SAME_TOK(STR_LIT);
SAME_TOK(PP_NUMBER);
SAME_TOK(KW_AUTO);
SAME_TOK(KW_BOOL);
SAME_TOK(KW_BREAK);
SAME_TOK(KW_CASE);
SAME_TOK(KW_CHAR);
SAME_TOK(KW_CONST);
SAME_TOK(KW_CONSTEXPR);
SAME_TOK(KW_CONTINUE);
SAME_TOK(KW_DEFAULT);
SAME_TOK(KW_DO);
SAME_TOK(KW_DOUBLE);
SAME_TOK(KW_ELSE);
SAME_TOK(KW_ENUM);
SAME_TOK(KW_EXTERN);
SAME_TOK(KW_FALSE);
SAME_TOK(KW_FLOAT);
SAME_TOK(KW_FOR);
SAME_TOK(KW_GOTO);
SAME_TOK(KW_IF);
SAME_TOK(KW_INLINE);
SAME_TOK(KW_INT);
SAME_TOK(KW_LONG);
SAME_TOK(KW_NULLPTR);
SAME_TOK(KW_RESTRICT);
SAME_TOK(KW_RETURN);
SAME_TOK(KW_SHORT);
SAME_TOK(KW_SIGNED);
SAME_TOK(KW_SIZEOF);
SAME_TOK(KW_ALIGNOF);
SAME_TOK(KW_ALIGNAS);
SAME_TOK(KW_GENERIC);
SAME_TOK(KW_STATIC);
SAME_TOK(KW_STATIC_ASSERT);
SAME_TOK(KW_STRUCT);
SAME_TOK(KW_SWITCH);
SAME_TOK(KW_TRUE);
SAME_TOK(KW_TYPEDEF);
SAME_TOK(KW_TYPEOF);
SAME_TOK(KW_TYPEOF_UNQUAL);
SAME_TOK(KW_BITINT);
SAME_TOK(KW_UNION);
SAME_TOK(KW_UNSIGNED);
SAME_TOK(KW_VOID);
SAME_TOK(KW_VOLATILE);
SAME_TOK(KW_WHILE);
SAME_TOK(KW_ATOMIC);
SAME_TOK(KW_THREAD_LOCAL);
SAME_TOK(KW_OWNED);
SAME_TOK(KW_NULLABLE);
SAME_TOK(KW_NOESCAPE);
SAME_TOK(KW_SC_STATIC);
SAME_TOK(KW_SLICE);
SAME_TOK(KW_TAKE);
SAME_TOK(KW_UNSAFE);
SAME_TOK(KW_DEFER);
SAME_TOK(KW_ARENA);
SAME_TOK(KW_BIT_CAST);
SAME_TOK(LPAREN);
SAME_TOK(RPAREN);
SAME_TOK(LBRACE);
SAME_TOK(RBRACE);
SAME_TOK(LBRACKET);
SAME_TOK(RBRACKET);
SAME_TOK(LBRACKET2);
SAME_TOK(RBRACKET2);
SAME_TOK(SEMI);
SAME_TOK(COMMA);
SAME_TOK(DOT);
SAME_TOK(DOTDOT);
SAME_TOK(ELLIPSIS);
SAME_TOK(ARROW);
SAME_TOK(COLON);
SAME_TOK(COLON2);
SAME_TOK(QUESTION);
SAME_TOK(HASH);
SAME_TOK(HASH2);
SAME_TOK(PLUS);
SAME_TOK(PLUSPLUS);
SAME_TOK(PLUS_EQ);
SAME_TOK(MINUS);
SAME_TOK(MINUSMINUS);
SAME_TOK(MINUS_EQ);
SAME_TOK(STAR);
SAME_TOK(STAR_EQ);
SAME_TOK(SLASH);
SAME_TOK(SLASH_EQ);
SAME_TOK(PERCENT);
SAME_TOK(PERCENT_EQ);
SAME_TOK(AMP);
SAME_TOK(AMPAMP);
SAME_TOK(AMP_EQ);
SAME_TOK(PIPE);
SAME_TOK(PIPEPIPE);
SAME_TOK(PIPE_EQ);
SAME_TOK(CARET);
SAME_TOK(CARET_EQ);
SAME_TOK(TILDE);
SAME_TOK(BANG);
SAME_TOK(BANG_EQ);
SAME_TOK(EQ);
SAME_TOK(EQEQ);
SAME_TOK(LT);
SAME_TOK(LT_EQ);
SAME_TOK(LSHIFT);
SAME_TOK(LSHIFT_EQ);
SAME_TOK(GT);
SAME_TOK(GT_EQ);
SAME_TOK(RSHIFT);
SAME_TOK(RSHIFT_EQ);
#undef SAME_TOK

#define SAME_PRIM(name) static_assert((int)PARSE_PRIM_##name == (int)SC_PRIM_##name)
SAME_PRIM(VOID);
SAME_PRIM(BOOL);
SAME_PRIM(CHAR);
SAME_PRIM(I8);
SAME_PRIM(U8);
SAME_PRIM(I16);
SAME_PRIM(U16);
SAME_PRIM(I32);
SAME_PRIM(U32);
SAME_PRIM(LONG);
SAME_PRIM(ULONG);
SAME_PRIM(LLONG);
SAME_PRIM(ULLONG);
SAME_PRIM(I64);
SAME_PRIM(U64);
SAME_PRIM(ISIZE);
SAME_PRIM(USIZE);
SAME_PRIM(F32);
SAME_PRIM(F64);
#undef SAME_PRIM

#define SAME_AST_TY(name) static_assert((int)PARSE_TY_##name == (int)SC_AST_TY_##name)
SAME_AST_TY(PRIM);
SAME_AST_TY(NAMED);
SAME_AST_TY(PTR);
SAME_AST_TY(ARRAY);
SAME_AST_TY(SLICE);
SAME_AST_TY(AUTO);
SAME_AST_TY(TYPEOF);
SAME_AST_TY(BITINT);
SAME_AST_TY(FUNC_PTR);
#undef SAME_AST_TY

#define SAME_EXPR(name) static_assert((int)PARSE_EXPR_##name == (int)SC_EXPR_##name)
SAME_EXPR(INT);
SAME_EXPR(FLOAT);
SAME_EXPR(BOOL);
SAME_EXPR(CHAR);
SAME_EXPR(STR);
SAME_EXPR(NULLPTR);
SAME_EXPR(IDENT);
SAME_EXPR(UNARY);
SAME_EXPR(BINARY);
SAME_EXPR(TERNARY);
SAME_EXPR(CALL);
SAME_EXPR(MEMBER);
SAME_EXPR(INDEX);
SAME_EXPR(SUBSLICE);
SAME_EXPR(TAKE);
SAME_EXPR(BIT_CAST);
SAME_EXPR(CAST);
SAME_EXPR(TYPE_QUERY);
SAME_EXPR(SIZEOF_EXPR);
SAME_EXPR(INIT_LIST);
SAME_EXPR(ARENA_ALLOC);
SAME_EXPR(DROP_FREE);
SAME_EXPR(GENERIC);
#undef SAME_EXPR

static_assert(sizeof(enum ParseTokKind) == sizeof(ScTokKind));
static_assert(sizeof(enum ParsePrimKind) == sizeof(ScPrimKind));
static_assert(sizeof(enum ParseAstTypeKind) == sizeof(ScAstTypeKind));
static_assert(sizeof(enum ParseExprKind) == sizeof(ScExprKind));
static_assert(sizeof(struct ParseSpan) == sizeof(ScSpan));
static_assert(offsetof(struct ParseSpan, file_id) == offsetof(ScSpan, file_id));
static_assert(offsetof(struct ParseSpan, offset) == offsetof(ScSpan, offset));
static_assert(offsetof(struct ParseSpan, len) == offsetof(ScSpan, len));
static_assert(offsetof(struct ParseSpan, macro_origin) == offsetof(ScSpan, macro_origin));
static_assert(sizeof(ScSymId) == sizeof(uint32_t));
static_assert(sizeof(ScFileId) == sizeof(uint32_t));
static_assert(SC_MAX_FUNC_LOCKS == 8);

/* Test-only hooks for forced tiny initial pool capacity stress testing
 * (mode 0 = default, mode 1 = initial cap 0, mode 2 = initial cap 1). */
static size_t g_parse_pool_cap_mode = 0;
static uint32_t g_parse_pool_grow_mask = 0;

void sc_parse_set_test_pool_init_cap(size_t mode);
uint32_t sc_parse_take_test_grow_mask(void);

void sc_parse_set_test_pool_init_cap(size_t mode) {
    g_parse_pool_cap_mode = mode;
}

uint32_t sc_parse_take_test_grow_mask(void) {
    uint32_t mask = g_parse_pool_grow_mask;
    g_parse_pool_grow_mask = 0;
    return mask;
}

typedef struct ScLocalTag {
    ScSymId name;
    ScDecl *decl;
    const struct ScLocalTag *in_scope;
    const struct ScLocalTag *all;
} ScLocalTag;

typedef struct ScParsePoolState {
    struct ParseTypeNode *types;
    size_t types_cap;
    struct ParseExprNode *exprs;
    size_t exprs_cap;
    uint32_t *type_ids;
    size_t type_ids_cap;
    uint32_t *expr_ids;
    size_t expr_ids_cap;
    struct ParseParamNode *params;
    size_t params_cap;
    struct ParseInitItemNode *init_items;
    size_t init_items_cap;
    struct ParseGenericAssocNode *generic_assocs;
    size_t generic_assocs_cap;
    uint32_t *lifetimes;
    size_t lifetimes_cap;
    uint32_t *msg_parts;
    size_t msg_parts_cap;
    uint32_t *scratch_ids;
    size_t scratch_ids_cap;
    struct ParseLocalTag *local_tags;
    size_t local_tags_cap;
    ScAstType **m_types;
    size_t m_types_cap;
    ScExpr **m_exprs;
    size_t m_exprs_cap;
} ScParsePoolState;

typedef struct ScParser {
    ScArena *arena;
    ScInterner *intern;
    ScDiagEngine *diag;
    const ScToken *toks;
    size_t len;
    size_t pos;

    /* Simple typedef name registry so parser can distinguish Type *x from a * b */
    ScSymId *typedefs;
    size_t typedef_count;
    size_t typedef_cap;
    const ScLocalTag *local_tags;
    const ScLocalTag *block_tags;
    const ScLocalTag *all_local_tags;
    size_t local_tag_count;
    size_t half_closed; /* 1 + the position of a `]]` whose first `]` is already used, or 0. */

    /* Stage 15b pre-classified token table and reusable flat pool buffers. */
    struct ParseTok *ptoks;
    ScParsePoolState pools;
} ScParser;

static struct ParseSpan sc_span_to_parse(ScSpan s) {
    return (struct ParseSpan){
        .file_id = s.file_id,
        .offset = s.offset,
        .len = s.len,
        .macro_origin = s.macro_origin,
    };
}

static ScSpan sc_span_from_parse(struct ParseSpan s) {
    return (ScSpan){
        .file_id = s.file_id,
        .offset = s.offset,
        .len = s.len,
        .macro_origin = s.macro_origin,
    };
}

static sc_slice_c_uint8_t sc_parse_sym_slice(const ScInterner *intern, ScSymId sym) {
    return (sc_slice_c_uint8_t){
        .ptr = (const uint8_t *)sc_intern_str(intern, sym),
        .len = sc_intern_len(intern, sym),
    };
}

static const ScLocalTag *sc_find_local_tag(const ScParser *p, ScSymId name, const ScLocalTag *stop) {
    for (const ScLocalTag *tag = p->local_tags; tag != stop; tag = tag->in_scope) {
        if (tag->name == name) return tag;
    }
    return nullptr;
}

/* Overflow-checked dynamic array growth for parser-local scratch buffers. */
static void sc_parser_grow(void **buf, size_t *cap, size_t elem_size, size_t init_cap) {
    struct ParseGrowPlan plan = parse_plan_grow(*cap, elem_size, init_cap);
    if (!plan.ok) {
        abort();
    }
    void *grown = realloc(*buf, plan.bytes);
    if (grown == nullptr) {
        abort();
    }
    *buf = grown;
    *cap = plan.new_cap;
}

static ScToken sc_peek(const ScParser *p) {
    if (p->len == 0 || p->toks == nullptr) {
        return (ScToken){ .kind = SC_TOK_EOF };
    }
    return p->toks[parse_peek_idx(p->len, p->pos)];
}

static ScToken sc_peek_at(const ScParser *p, size_t offset) {
    if (p->len == 0 || p->toks == nullptr) {
        return (ScToken){ .kind = SC_TOK_EOF };
    }
    return p->toks[parse_peek_at_idx(p->len, p->pos, offset)];
}

static ScToken sc_advance(ScParser *p) {
    ScToken t = sc_peek(p);
    p->pos = parse_advance_idx(p->len, p->pos);
    return t;
}

static bool sc_match(ScParser *p, ScTokKind kind) {
    if (sc_peek(p).kind == kind) {
        sc_advance(p);
        return true;
    }
    return false;
}

static bool sc_expect(ScParser *p, ScTokKind kind, const char *msg) {
    if (p->diag->recursion_limit_exceeded) return false;
    if (sc_peek(p).kind == kind) {
        sc_advance(p);
        return true;
    }
    sc_diag_error(p->diag, "SC0110", sc_peek(p).span, msg);
    return false;
}

/* The `]` that closes a subscript or an array or slice declarator. The lexer
 * joins two adjacent brackets into the `]]` that ends an attribute list, but in
 * a[b[0]] they close two subscripts. Each call takes one half; the token is
 * consumed with its second half. */
[[maybe_unused]] static bool sc_expect_rbracket(ScParser *p, ScSpan *span, const char *msg) {
    ScToken t = sc_peek(p);
    *span = t.span;
    if (t.kind != SC_TOK_RBRACKET2 || p->diag->recursion_limit_exceeded) {
        return sc_expect(p, SC_TOK_RBRACKET, msg);
    }
    struct ParseRBracketSplit split = parse_split_rbracket(
        t.span.offset, t.span.len, t.int_val, p->pos, p->half_closed);
    span->offset = split.span_offset;
    span->len = split.span_len;
    p->half_closed = split.next_half_closed;
    if (split.advance) {
        sc_advance(p);
    }
    return true;
}

/* After a comma in a list that cannot end in one. Returns false after an error. */
static bool sc_refuse_trailing_comma(ScParser *p, bool is_call_args) {
    enum ParseTrailingCommaKind kind = parse_check_trailing_comma(
        (enum ParseTokKind)sc_peek(p).kind, is_call_args);
    if (kind == PARSE_COMMA_OK) return true;
    if (kind == PARSE_COMMA_CALL_ARG) {
        sc_diag_error(p->diag, "SC0114", sc_peek(p).span, "expected an argument after ','");
    } else {
        sc_diag_error(p->diag, "SC0112", sc_peek(p).span, "expected a parameter after ','");
    }
    return false;
}

/* ---- Token pre-classification pass (runs once per sc_parse invocation) ---- */

static struct ParseTok *sc_build_parse_toks(const ScInterner *intern, const ScToken *toks, size_t len) {
    if (len == 0 || toks == nullptr) return nullptr;
    if (len > SIZE_MAX / sizeof(struct ParseTok)) abort();
    struct ParseTok *out = malloc(len * sizeof(struct ParseTok));
    if (out == nullptr) abort();

    for (size_t i = 0; i < len; ++i) {
        const ScToken *t = &toks[i];
        struct ParseTok pt = {
            .span = sc_span_to_parse(t->span),
            .sym = t->sym,
            .kind = (enum ParseTokKind)t->kind,
            .int_long_count = t->int_long_count,
            .float_is_f32 = t->float_is_f32,
            .int_is_unsigned = t->int_is_unsigned,
            .int_is_decimal = t->int_is_decimal,
            .str_inexact = t->str_inexact,
            .has_leading_space = t->has_leading_space,
        };
        if (t->kind == SC_TOK_FLOAT_LIT) {
            pt.f64_val = t->float_val;
        } else {
            pt.int_val = t->int_val;
        }
        if (t->kind == SC_TOK_IDENT && intern != nullptr && t->sym != SC_SYM_NONE) {
            sc_slice_c_uint8_t name = sc_parse_sym_slice(intern, t->sym);
            struct ParsePrimResult bp = parse_builtin_type_name(name);
            pt.is_builtin_type = bp.found;
            pt.builtin_prim = bp.prim;
            pt.is_builtin_typedef = parse_builtin_typedef_name(name);
            pt.is_string_prefix = parse_starts_string_prefix(name);
            pt.std_attr_args = parse_attr_arguments(name);
            pt.sc_attr_kind = parse_sc_attr_kind(name);
            pt.special_ident = parse_special_ident_kind(name);
        }
        out[i] = pt;
    }
    return out;
}

/* ---- Flat pool lifecycle & PARSE_GROW handling ---- */

static void sc_pool_ensure_cap(void **buf, size_t *cap, size_t elem_size, size_t need, size_t default_init) {
    size_t init = g_parse_pool_cap_mode != 0 ? 1 : default_init;
    while (*cap < need) {
        sc_parser_grow(buf, cap, elem_size, init);
    }
}

static void sc_pools_init(ScParsePoolState *ps) {
    *ps = (ScParsePoolState){};
    if (g_parse_pool_cap_mode == 1) {
        /* Forced initial capacity 0: every pool starts empty and grows on demand. */
        return;
    }
    if (g_parse_pool_cap_mode == 2) {
        /* Forced initial capacity 1: every pool starts at 1 element. */
        sc_pool_ensure_cap((void **)&ps->types, &ps->types_cap, sizeof(*ps->types), 1, 1);
        sc_pool_ensure_cap((void **)&ps->exprs, &ps->exprs_cap, sizeof(*ps->exprs), 1, 1);
        sc_pool_ensure_cap((void **)&ps->type_ids, &ps->type_ids_cap, sizeof(*ps->type_ids), 1, 1);
        sc_pool_ensure_cap((void **)&ps->expr_ids, &ps->expr_ids_cap, sizeof(*ps->expr_ids), 1, 1);
        sc_pool_ensure_cap((void **)&ps->params, &ps->params_cap, sizeof(*ps->params), 1, 1);
        sc_pool_ensure_cap((void **)&ps->init_items, &ps->init_items_cap, sizeof(*ps->init_items), 1, 1);
        sc_pool_ensure_cap((void **)&ps->generic_assocs, &ps->generic_assocs_cap, sizeof(*ps->generic_assocs), 1, 1);
        sc_pool_ensure_cap((void **)&ps->lifetimes, &ps->lifetimes_cap, sizeof(*ps->lifetimes), 1, 1);
        sc_pool_ensure_cap((void **)&ps->msg_parts, &ps->msg_parts_cap, sizeof(*ps->msg_parts), 1, 1);
        sc_pool_ensure_cap((void **)&ps->scratch_ids, &ps->scratch_ids_cap, sizeof(*ps->scratch_ids), 1, 1);
        return;
    }
    sc_pool_ensure_cap((void **)&ps->types, &ps->types_cap, sizeof(*ps->types), 32, 32);
    sc_pool_ensure_cap((void **)&ps->exprs, &ps->exprs_cap, sizeof(*ps->exprs), 64, 64);
    sc_pool_ensure_cap((void **)&ps->type_ids, &ps->type_ids_cap, sizeof(*ps->type_ids), 16, 16);
    sc_pool_ensure_cap((void **)&ps->expr_ids, &ps->expr_ids_cap, sizeof(*ps->expr_ids), 32, 32);
    sc_pool_ensure_cap((void **)&ps->params, &ps->params_cap, sizeof(*ps->params), 16, 16);
    sc_pool_ensure_cap((void **)&ps->init_items, &ps->init_items_cap, sizeof(*ps->init_items), 16, 16);
    sc_pool_ensure_cap((void **)&ps->generic_assocs, &ps->generic_assocs_cap, sizeof(*ps->generic_assocs), 8, 8);
    sc_pool_ensure_cap((void **)&ps->lifetimes, &ps->lifetimes_cap, sizeof(*ps->lifetimes), 16, 16);
    sc_pool_ensure_cap((void **)&ps->msg_parts, &ps->msg_parts_cap, sizeof(*ps->msg_parts), 8, 8);
    sc_pool_ensure_cap((void **)&ps->scratch_ids, &ps->scratch_ids_cap, sizeof(*ps->scratch_ids), 32, 32);
}

static void sc_pools_destroy(ScParsePoolState *ps) {
    free(ps->types);
    free(ps->exprs);
    free(ps->type_ids);
    free(ps->expr_ids);
    free(ps->params);
    free(ps->init_items);
    free(ps->generic_assocs);
    free(ps->lifetimes);
    free(ps->msg_parts);
    free(ps->scratch_ids);
    free(ps->local_tags);
    free(ps->m_types);
    free(ps->m_exprs);
    *ps = (ScParsePoolState){};
}

static void sc_pools_grow(ScParsePoolState *ps, enum ParsePoolId pool, size_t need) {
    if ((uint32_t)pool < 32U) {
        g_parse_pool_grow_mask |= (1U << (uint32_t)pool);
    }
    switch (pool) {
        case PARSE_POOL_TYPES:
            sc_pool_ensure_cap((void **)&ps->types, &ps->types_cap, sizeof(*ps->types), need, 32);
            return;
        case PARSE_POOL_EXPRS:
            sc_pool_ensure_cap((void **)&ps->exprs, &ps->exprs_cap, sizeof(*ps->exprs), need, 64);
            return;
        case PARSE_POOL_TYPE_IDS:
            sc_pool_ensure_cap((void **)&ps->type_ids, &ps->type_ids_cap, sizeof(*ps->type_ids), need, 16);
            return;
        case PARSE_POOL_EXPR_IDS:
            sc_pool_ensure_cap((void **)&ps->expr_ids, &ps->expr_ids_cap, sizeof(*ps->expr_ids), need, 32);
            return;
        case PARSE_POOL_PARAMS:
            sc_pool_ensure_cap((void **)&ps->params, &ps->params_cap, sizeof(*ps->params), need, 16);
            return;
        case PARSE_POOL_INIT_ITEMS:
            sc_pool_ensure_cap((void **)&ps->init_items, &ps->init_items_cap, sizeof(*ps->init_items), need, 16);
            return;
        case PARSE_POOL_GENERIC_ASSOCS:
            sc_pool_ensure_cap((void **)&ps->generic_assocs, &ps->generic_assocs_cap, sizeof(*ps->generic_assocs), need, 8);
            return;
        case PARSE_POOL_LIFETIMES:
            sc_pool_ensure_cap((void **)&ps->lifetimes, &ps->lifetimes_cap, sizeof(*ps->lifetimes), need, 16);
            return;
        case PARSE_POOL_MSG_PARTS:
            sc_pool_ensure_cap((void **)&ps->msg_parts, &ps->msg_parts_cap, sizeof(*ps->msg_parts), need, 8);
            return;
        case PARSE_POOL_SCRATCH_IDS:
            sc_pool_ensure_cap((void **)&ps->scratch_ids, &ps->scratch_ids_cap, sizeof(*ps->scratch_ids), need, 32);
            return;
        case PARSE_POOL_NONE:
            abort();
    }
    abort();
}

static size_t sc_snapshot_local_tags(ScParser *p) {
    size_t count = 0;
    for (const ScLocalTag *tag = p->local_tags; tag != nullptr; tag = tag->in_scope) {
        ++count;
    }
    if (count == 0) return 0;
    while (p->pools.local_tags_cap < count) {
        sc_parser_grow((void **)&p->pools.local_tags, &p->pools.local_tags_cap,
                       sizeof(*p->pools.local_tags), 8);
    }
    size_t i = 0;
    for (const ScLocalTag *tag = p->local_tags; tag != nullptr; tag = tag->in_scope) {
        p->pools.local_tags[i++] = (struct ParseLocalTag){
            .name = tag->name,
            .decl_name = tag->decl->name,
            .is_union = tag->decl->record.is_union,
        };
    }
    return count;
}

static struct ParsePools sc_make_pools_view(const ScParser *p, const struct ParseTok *ptoks,
                                            size_t local_tag_count) {
    return (struct ParsePools){
        .toks = { .ptr = ptoks, .len = p->len },
        .typedefs = { .ptr = p->typedefs, .len = p->typedef_count },
        .local_tags = { .ptr = p->pools.local_tags, .len = local_tag_count },
        .types = { .ptr = p->pools.types, .len = p->pools.types_cap },
        .exprs = { .ptr = p->pools.exprs, .len = p->pools.exprs_cap },
        .type_ids = { .ptr = p->pools.type_ids, .len = p->pools.type_ids_cap },
        .expr_ids = { .ptr = p->pools.expr_ids, .len = p->pools.expr_ids_cap },
        .params = { .ptr = p->pools.params, .len = p->pools.params_cap },
        .init_items = { .ptr = p->pools.init_items, .len = p->pools.init_items_cap },
        .generic_assocs = { .ptr = p->pools.generic_assocs, .len = p->pools.generic_assocs_cap },
        .lifetimes = { .ptr = p->pools.lifetimes, .len = p->pools.lifetimes_cap },
        .msg_parts = { .ptr = p->pools.msg_parts, .len = p->pools.msg_parts_cap },
        .scratch_ids = { .ptr = p->pools.scratch_ids, .len = p->pools.scratch_ids_cap },
    };
}

/* ---- Exhaustive ParseErrKind -> (code, message) dispatch ---- */

static void sc_report_parse_err(ScDiagEngine *diag, enum ParseErrKind kind,
                                ScSpan span, const char *msg_override) {
    const char *code = "SC0110";
    const char *msg = nullptr;
    switch (kind) {
        case PARSE_ERR_NONE:
            return;
        case PARSE_ERR_ATTR_CELL_NO_ARGS:
            msg = "[[sc::cell]] takes no arguments";
            break;
        case PARSE_ERR_ATTR_PACKED_NO_ARGS:
            msg = "[[sc::packed]] takes no arguments";
            break;
        case PARSE_ERR_ATTR_FILC_EXTERN_NO_ARGS:
            msg = "[[sc::filc_extern]] takes no arguments";
            break;
        case PARSE_ERR_ATTR_DUP_CELL:
            msg = "duplicate [[sc::cell]] attribute";
            break;
        case PARSE_ERR_ATTR_DUP_FILC_EXTERN:
            msg = "duplicate [[sc::filc_extern]] attribute";
            break;
        case PARSE_ERR_ATTR_LOCK_LPAREN:
            msg = "expected '(' with mutex identifier in lock attribute";
            break;
        case PARSE_ERR_ATTR_LOCK_IDENT:
            msg = "expected mutex identifier in lock attribute";
            break;
        case PARSE_ERR_ATTR_LOCK_RPAREN:
            msg = "expected ')' after single mutex identifier in lock attribute";
            break;
        case PARSE_ERR_ATTR_DUP_GUARDED_BY:
            msg = "duplicate [[sc::guarded_by]] attribute on declaration";
            break;
        case PARSE_ERR_ATTR_DUP_REQUIRES_LOCK:
            msg = "duplicate [[sc::requires_lock]] attribute for the same mutex";
            break;
        case PARSE_ERR_ATTR_TOO_MANY_LOCKS:
            msg = "too many [[sc::requires_lock]] attributes on function (limit 8)";
            break;
        case PARSE_ERR_ATTR_ARG_RPAREN:
            msg = "expected ')' in attribute argument";
            break;
        case PARSE_ERR_ATTR_NO_ARGS:
            msg = "this attribute takes no arguments";
            break;
        case PARSE_ERR_ATTR_MSG_STRING:
            msg = "expected a string as the message of the attribute";
            break;
        case PARSE_ERR_ATTR_MSG_RPAREN:
            msg = "expected ')' after the message of the attribute";
            break;
        case PARSE_ERR_ATTR_CLOSE:
            msg = "expected ']]' to close attribute";
            break;
        case PARSE_ERR_ATTR_MISPLACED_PACKED:
            code = "SC0245";
            msg = "[[sc::packed]] belongs on a record definition";
            break;
        case PARSE_ERR_ATTR_MISPLACED_CELL:
            msg = "[[sc::cell]] is only valid on a struct or union definition";
            break;
        case PARSE_ERR_ATTR_MISPLACED_GUARDED_BY:
            msg = "[[sc::guarded_by]] is only valid on a global variable declaration";
            break;
        case PARSE_ERR_ATTR_MISPLACED_REQUIRES_LOCK:
            msg = "[[sc::requires_lock]] is only valid on a function declaration";
            break;
        case PARSE_ERR_ATTR_MISPLACED_FILC_EXTERN:
            msg = "[[sc::filc_extern]] is only valid on a bodyless function declaration";
            break;
        case PARSE_ERR_LIFETIME_EXPECTED:
            msg = "expected lifetime parameter";
            break;
        case PARSE_ERR_LIFETIME_LIMIT:
            msg = "too many lifetime parameters (limit 16)";
            break;
        case PARSE_ERR_LIFETIME_GT:
            msg = "expected '>' after lifetime parameter list";
            break;
        case PARSE_ERR_MSG_STRING:
            msg = msg_override != nullptr ? msg_override : "expected a string";
            break;
        case PARSE_ERR_TYPEOF_LPAREN:
            msg = "expected '(' after typeof";
            break;
        case PARSE_ERR_TYPEOF_RPAREN:
            msg = "expected ')' after typeof";
            break;
        case PARSE_ERR_BITINT_LPAREN:
            msg = "expected '(' after _BitInt";
            break;
        case PARSE_ERR_BITINT_WIDTH_EXPECTED:
            code = "SC0129";
            msg = "expected bit width in _BitInt(N)";
            break;
        case PARSE_ERR_BITINT_WIDTH_INVALID:
            code = "SC0129";
            msg = "invalid bit width in _BitInt(N)";
            break;
        case PARSE_ERR_BITINT_RPAREN:
            msg = "expected ')' after _BitInt(N)";
            break;
        case PARSE_ERR_ALIGNAS_UNSUPPORTED:
            code = "SC0112";
            msg = "explicit object alignment is not supported in Safe C23";
            break;
        case PARSE_ERR_TAG_NAME:
            code = "SC0111";
            msg = "expected tag name";
            break;
        case PARSE_ERR_TAG_KIND_CONFLICT:
            code = "SC0227";
            msg = "record tag uses a different kind in this scope";
            break;
        case PARSE_ERR_TYPE_SPECIFIER:
            code = "SC0112";
            msg = "expected type specifier";
            break;
        case PARSE_ERR_SLICE_RBRACKET:
            msg = "expected ']' after _Slice";
            break;
        case PARSE_ERR_FUNCPTR_RPAREN:
            msg = "expected ')' in function pointer declarator";
            break;
        case PARSE_ERR_FUNCPTR_PARAMS_LPAREN:
            msg = "expected '(' for function pointer parameters";
            break;
        case PARSE_ERR_TRAILING_COMMA_PARAM:
            code = "SC0112";
            msg = "expected a parameter after ','";
            break;
        case PARSE_ERR_FUNCPTR_PARAMS_RPAREN:
            msg = "expected ')' after function pointer parameters";
            break;
        case PARSE_ERR_ARRAY_RBRACKET:
            msg = "expected ']' in array declarator";
            break;
        case PARSE_ERR_INIT_LBRACE:
            msg = "expected '{'";
            break;
        case PARSE_ERR_INIT_FIELD_NAME:
            code = "SC0113";
            msg = "expected field name after '.'";
            break;
        case PARSE_ERR_INIT_EQ:
            msg = "expected '=' in designated initializer";
            break;
        case PARSE_ERR_INIT_RBRACE:
            msg = "expected '}'";
            break;
        case PARSE_ERR_GENERIC_LPAREN:
            msg = "expected '(' after _Generic";
            break;
        case PARSE_ERR_GENERIC_COMMA:
            msg = "expected ',' after the _Generic controlling expression";
            break;
        case PARSE_ERR_GENERIC_CONTROL:
            code = "SC0114";
            msg = "_Generic requires a controlling expression";
            break;
        case PARSE_ERR_GENERIC_COLON:
            msg = "expected ':' in _Generic association";
            break;
        case PARSE_ERR_GENERIC_ASSOC_EXPR:
            code = "SC0114";
            msg = "_Generic association requires an expression";
            break;
        case PARSE_ERR_GENERIC_RPAREN:
            msg = "expected ')' after _Generic associations";
            break;
        case PARSE_ERR_ARENA_ALLOC_NAME:
            code = "SC0122";
            msg = "expected arena name as first argument to arena_alloc(A, T)";
            break;
        case PARSE_ERR_ARENA_ALLOC_COMMA:
            msg = "expected ',' in arena_alloc(A, T)";
            break;
        case PARSE_ERR_ARENA_ALLOC_RPAREN:
            msg = "expected ')' after arena_alloc";
            break;
        case PARSE_ERR_TAKE_LPAREN:
            msg = "expected '(' after _Take";
            break;
        case PARSE_ERR_TAKE_RPAREN:
            msg = "expected ')' after _Take operand";
            break;
        case PARSE_ERR_BITCAST_LPAREN:
            msg = "expected '(' after sc_bit_cast";
            break;
        case PARSE_ERR_BITCAST_COMMA:
            msg = "expected ',' in sc_bit_cast(To, expr)";
            break;
        case PARSE_ERR_BITCAST_RPAREN:
            msg = "expected ')' after sc_bit_cast";
            break;
        case PARSE_ERR_TYPE_RPAREN:
            msg = "expected ')' after type";
            break;
        case PARSE_ERR_EXPR_RPAREN:
            msg = "expected ')'";
            break;
        case PARSE_ERR_EXPECTED_EXPR:
            code = "SC0114";
            msg = "expected expression";
            break;
        case PARSE_ERR_TRAILING_COMMA_ARG:
            code = "SC0114";
            msg = "expected an argument after ','";
            break;
        case PARSE_ERR_CALL_RPAREN:
            msg = "expected ')' in call";
            break;
        case PARSE_ERR_SUBSLICE_RBRACKET:
            msg = "expected ']' after sub-slice";
            break;
        case PARSE_ERR_INDEX_RBRACKET:
            msg = "expected ']' after index";
            break;
        case PARSE_ERR_MEMBER_FIELD:
            code = "SC0115";
            msg = "expected field name";
            break;
        case PARSE_ERR_ALIGNOF_TYPE_RPAREN:
            msg = "expected ')' after alignof type";
            break;
        case PARSE_ERR_SIZEOF_TYPE_RPAREN:
            msg = "expected ')' after sizeof type";
            break;
        case PARSE_ERR_ALIGNOF_REQUIRES_TYPE:
            msg = "alignof requires a parenthesized type name";
            break;
        case PARSE_ERR_CAST_RPAREN:
            msg = "expected ')' after cast type";
            break;
        case PARSE_ERR_TERNARY_COLON:
            msg = "expected ':' in ternary expression";
            break;
    }
    if (msg != nullptr) {
        sc_diag_error(diag, code, span, msg);
    }
}

/* ---- Linux stack-floor & recursion preflight ---- */

static bool sc_preflight_recursion(ScParser *p) {
    if (p->diag->recursion_limit_exceeded) return false;
    if (p->diag->recursion_depth >= p->diag->recursion_limit) {
        sc_diag_recursion_limit(p->diag, sc_peek(p).span);
        return false;
    }
#ifdef __linux__
    if ((uintptr_t)__builtin_frame_address(0) < p->diag->recursion_stack_floor) {
        sc_diag_error(p->diag, "SC0011", sc_peek(p).span,
                      "compiler recursion exhausted the available stack space");
        p->diag->recursion_limit_exceeded = true;
        return false;
    }
#endif
    return true;
}

static bool sc_handle_parse_status(ScParser *p, const struct ParseResult *res, const char *msg_override) {
    if (res->final_depth != p->diag->recursion_depth) abort();
    p->pos = res->end_pos;
    p->half_closed = res->end_half_closed;
    switch (res->status) {
        case PARSE_OK:
            return true;
        case PARSE_RECURSION_LIMIT:
            sc_diag_recursion_limit(p->diag, sc_span_from_parse(res->err_span));
            return false;
        case PARSE_RECURSION_SUPPRESSED:
            return false;
        case PARSE_ERROR:
            sc_report_parse_err(p->diag, res->err_kind, sc_span_from_parse(res->err_span), msg_override);
            return false;
        case PARSE_GROW:
            abort();
    }
    abort();
}

/* ---- Non-recursive, O(1)-stack flat pool materialization ---- */

static void sc_materialize_pools(ScParser *p, const struct ParseResult *res) {
    ScParsePoolState *ps = &p->pools;
    if (res->types_used > 0) {
        while (ps->m_types_cap < (size_t)res->types_used) {
            sc_parser_grow((void **)&ps->m_types, &ps->m_types_cap, sizeof(*ps->m_types), 32);
        }
    }
    if (res->exprs_used > 0) {
        while (ps->m_exprs_cap < (size_t)res->exprs_used) {
            sc_parser_grow((void **)&ps->m_exprs, &ps->m_exprs_cap, sizeof(*ps->m_exprs), 64);
        }
    }

    /* Pass 1: allocate all arena nodes up front (handles arbitrary child order). */
    for (uint32_t i = 0; i < res->types_used; ++i) {
        ps->m_types[i] = sc_arena_alloc(p->arena, ScAstType);
    }
    for (uint32_t i = 0; i < res->exprs_used; ++i) {
        ps->m_exprs[i] = sc_arena_alloc(p->arena, ScExpr);
    }

    /* Pass 2a: wire every ScAstType node in O(1) stack. */
    for (uint32_t i = 0; i < res->types_used; ++i) {
        const struct ParseTypeNode *n = &ps->types[i];
        ScAstType *at = ps->m_types[i];
        at->kind = (ScAstTypeKind)n->kind;
        at->span = sc_span_from_parse(n->span);
        at->is_const = n->is_const;
        at->is_constexpr = n->is_constexpr;
        at->is_volatile = n->is_volatile;
        at->is_restrict = n->is_restrict;
        at->is_owned = n->is_owned;
        at->is_nullable = n->is_nullable;
        at->is_noescape = n->is_noescape;
        at->is_static_lt = n->is_static_lt;
        at->lifetime = n->lifetime;

        switch (n->kind) {
            case PARSE_TY_PRIM:
                at->prim = (ScPrimKind)n->prim;
                break;
            case PARSE_TY_NAMED:
                at->named.name = n->sym;
                at->named.is_struct_tag = n->flag0;
                at->named.is_union_tag = n->flag1;
                at->named.is_enum_tag = n->flag2;
                break;
            case PARSE_TY_PTR:
                if (n->inner >= res->types_used) abort();
                at->ptr.inner = ps->m_types[n->inner];
                break;
            case PARSE_TY_ARRAY:
                if (n->inner >= res->types_used) abort();
                at->array.elem = ps->m_types[n->inner];
                if (n->expr_id != SC_PARSE_NONE) {
                    if (n->expr_id >= res->exprs_used) abort();
                    at->array.len_expr = ps->m_exprs[n->expr_id];
                }
                break;
            case PARSE_TY_SLICE:
                if (n->inner >= res->types_used) abort();
                at->slice.elem = ps->m_types[n->inner];
                break;
            case PARSE_TY_AUTO:
                break;
            case PARSE_TY_TYPEOF:
                at->typeof_t.unqual = n->flag0;
                if (n->inner != SC_PARSE_NONE) {
                    if (n->inner >= res->types_used) abort();
                    at->typeof_t.type = ps->m_types[n->inner];
                }
                if (n->expr_id != SC_PARSE_NONE) {
                    if (n->expr_id >= res->exprs_used) abort();
                    at->typeof_t.expr = ps->m_exprs[n->expr_id];
                }
                break;
            case PARSE_TY_BITINT:
                at->bitint.bits = n->bitint_bits;
                at->bitint.is_unsigned = n->flag0;
                break;
            case PARSE_TY_FUNC_PTR:
                if (n->inner >= res->types_used) abort();
                at->func_ptr.ret = ps->m_types[n->inner];
                at->func_ptr.param_count = n->list_count;
                if (n->list_count > 0) {
                    if (n->list_start > res->type_ids_used ||
                        n->list_count > res->type_ids_used - n->list_start) abort();
                    at->func_ptr.params = sc_arena_alloc_array(p->arena, ScAstType *, n->list_count);
                    for (uint32_t k = 0; k < n->list_count; ++k) {
                        uint32_t pid = ps->type_ids[n->list_start + k];
                        if (pid >= res->params_used) abort();
                        uint32_t pty = ps->params[pid].type_id;
                        if (pty >= res->types_used) abort();
                        at->func_ptr.params[k] = ps->m_types[pty];
                    }
                }
                break;
        }
    }

    /* Pass 2b: wire every ScExpr node in O(1) stack. */
    for (uint32_t i = 0; i < res->exprs_used; ++i) {
        const struct ParseExprNode *n = &ps->exprs[i];
        ScExpr *e = ps->m_exprs[i];
        e->kind = (ScExprKind)n->kind;
        e->span = sc_span_from_parse(n->span);

        switch (n->kind) {
            case PARSE_EXPR_INT:
                e->int_lit.val = n->int_val;
                e->int_lit.is_unsigned = n->flag0;
                e->int_lit.long_count = n->int_long_count;
                e->int_lit.is_decimal = n->flag1;
                break;
            case PARSE_EXPR_FLOAT:
                e->float_val = n->f64_val;
                e->float_is_f32 = n->flag0;
                break;
            case PARSE_EXPR_BOOL:
                e->bool_val = n->flag0;
                break;
            case PARSE_EXPR_CHAR:
                e->char_val = n->int_val;
                break;
            case PARSE_EXPR_STR:
                e->str_sym = n->sym;
                e->str_inexact = n->flag0;
                break;
            case PARSE_EXPR_NULLPTR:
                break;
            case PARSE_EXPR_IDENT:
                e->ident = n->sym;
                break;
            case PARSE_EXPR_UNARY:
                if (n->lhs >= res->exprs_used) abort();
                e->unary.op = (ScTokKind)n->op;
                e->unary.is_postfix = n->flag0;
                e->unary.operand = ps->m_exprs[n->lhs];
                break;
            case PARSE_EXPR_BINARY:
                if (n->lhs >= res->exprs_used || n->rhs >= res->exprs_used) abort();
                e->binary.op = (ScTokKind)n->op;
                e->binary.lhs = ps->m_exprs[n->lhs];
                e->binary.rhs = ps->m_exprs[n->rhs];
                break;
            case PARSE_EXPR_TERNARY:
                if (n->lhs >= res->exprs_used || n->rhs >= res->exprs_used ||
                    n->extra >= res->exprs_used) abort();
                e->ternary.cond = ps->m_exprs[n->lhs];
                e->ternary.then_expr = ps->m_exprs[n->rhs];
                e->ternary.else_expr = ps->m_exprs[n->extra];
                break;
            case PARSE_EXPR_CALL:
                if (n->lhs >= res->exprs_used) abort();
                e->call.callee = ps->m_exprs[n->lhs];
                e->call.arg_count = n->list_count;
                if (n->list_count > 0) {
                    if (n->list_start > res->expr_ids_used ||
                        n->list_count > res->expr_ids_used - n->list_start) abort();
                    e->call.args = sc_arena_alloc_array(p->arena, ScExpr *, n->list_count);
                    for (uint32_t k = 0; k < n->list_count; ++k) {
                        uint32_t aid = ps->expr_ids[n->list_start + k];
                        if (aid >= res->exprs_used) abort();
                        e->call.args[k] = ps->m_exprs[aid];
                    }
                }
                break;
            case PARSE_EXPR_MEMBER:
                if (n->lhs >= res->exprs_used) abort();
                e->member.base = ps->m_exprs[n->lhs];
                e->member.field = n->sym;
                e->member.is_arrow = n->flag0;
                break;
            case PARSE_EXPR_INDEX:
                if (n->lhs >= res->exprs_used || n->rhs >= res->exprs_used) abort();
                e->index.base = ps->m_exprs[n->lhs];
                e->index.index = ps->m_exprs[n->rhs];
                break;
            case PARSE_EXPR_SUBSLICE:
                if (n->lhs >= res->exprs_used || n->rhs >= res->exprs_used ||
                    n->extra >= res->exprs_used) abort();
                e->subslice.base = ps->m_exprs[n->lhs];
                e->subslice.lo = ps->m_exprs[n->rhs];
                e->subslice.hi = ps->m_exprs[n->extra];
                break;
            case PARSE_EXPR_TAKE:
                if (n->lhs >= res->exprs_used) abort();
                e->take.place = ps->m_exprs[n->lhs];
                break;
            case PARSE_EXPR_BIT_CAST:
            case PARSE_EXPR_CAST:
                if (n->type_id >= res->types_used || n->lhs >= res->exprs_used) abort();
                e->cast.target_type = ps->m_types[n->type_id];
                e->cast.expr = ps->m_exprs[n->lhs];
                break;
            case PARSE_EXPR_TYPE_QUERY:
                if (n->type_id >= res->types_used) abort();
                e->type_query.target_type = ps->m_types[n->type_id];
                e->type_query.alignment = n->flag0;
                break;
            case PARSE_EXPR_SIZEOF_EXPR:
                if (n->lhs != SC_PARSE_NONE) {
                    if (n->lhs >= res->exprs_used) abort();
                    e->sizeof_expr.expr = ps->m_exprs[n->lhs];
                }
                break;
            case PARSE_EXPR_INIT_LIST:
                if (n->type_id != SC_PARSE_NONE) {
                    if (n->type_id >= res->types_used) abort();
                    e->init_list.type = ps->m_types[n->type_id];
                }
                e->init_list.count = n->list_count;
                if (n->list_count > 0) {
                    if (n->list_start > res->expr_ids_used ||
                        n->list_count > res->expr_ids_used - n->list_start) abort();
                    e->init_list.items = sc_arena_alloc_array(p->arena, ScInitItem, n->list_count);
                    for (uint32_t k = 0; k < n->list_count; ++k) {
                        uint32_t iid = ps->expr_ids[n->list_start + k];
                        if (iid >= res->init_items_used) abort();
                        const struct ParseInitItemNode *it = &ps->init_items[iid];
                        if (it->value_expr >= res->exprs_used) abort();
                        e->init_list.items[k] = (ScInitItem){
                            .field_name = it->field_name,
                            .value = ps->m_exprs[it->value_expr],
                            .span = sc_span_from_parse(it->span),
                        };
                    }
                }
                break;
            case PARSE_EXPR_ARENA_ALLOC:
                if (n->type_id >= res->types_used) abort();
                e->arena_alloc.arena_name = n->sym;
                e->arena_alloc.alloc_type = ps->m_types[n->type_id];
                break;
            case PARSE_EXPR_DROP_FREE:
                if (n->lhs >= res->exprs_used) abort();
                e->drop_free.place = ps->m_exprs[n->lhs];
                break;
            case PARSE_EXPR_GENERIC:
                if (n->lhs >= res->exprs_used) abort();
                e->generic.control = ps->m_exprs[n->lhs];
                e->generic.count = n->list_count;
                if (n->list_count > 0) {
                    if (n->list_start > res->expr_ids_used ||
                        n->list_count > res->expr_ids_used - n->list_start) abort();
                    e->generic.associations = sc_arena_alloc_array(p->arena, ScGenericAssociation, n->list_count);
                    for (uint32_t k = 0; k < n->list_count; ++k) {
                        uint32_t aid = ps->expr_ids[n->list_start + k];
                        if (aid >= res->generic_assocs_used) abort();
                        const struct ParseGenericAssocNode *ga = &ps->generic_assocs[aid];
                        if (ga->expr_id >= res->exprs_used) abort();
                        ScAstType *gty = nullptr;
                        if (ga->type_id != SC_PARSE_NONE) {
                            if (ga->type_id >= res->types_used) abort();
                            gty = ps->m_types[ga->type_id];
                        }
                        e->generic.associations[k] = (ScGenericAssociation){
                            .type = gty,
                            .expr = ps->m_exprs[ga->expr_id],
                            .span = sc_span_from_parse(ga->span),
                        };
                    }
                }
                break;
        }
    }
}

static ScAstType *materialize_type(ScParser *p, const struct ParseResult *res) {
    if (res->root_id >= res->types_used) abort();
    sc_materialize_pools(p, res);
    return p->pools.m_types[res->root_id];
}

static ScExpr *materialize_expr(ScParser *p, const struct ParseResult *res) {
    if (res->root_id >= res->exprs_used) abort();
    sc_materialize_pools(p, res);
    return p->pools.m_exprs[res->root_id];
}

/* ---- Stage 15b host adapters (delegating to parse.sc) ---- */

/* The message of a static_assert or an attribute: strings, which C joins. An
 * encoding prefix changes nothing, because no program can read the message.
 * Kept as a white-box hook for tests/parse_wf_test.c (which may construct
 * ScParser directly without calling sc_parse). */
static bool sc_parse_message(ScParser *p, ScSymId *out, const char *expected) {
    struct ParseTok *temp_ptoks = nullptr;
    const struct ParseTok *ptoks = p->ptoks;
    if (ptoks == nullptr && p->len > 0 && p->toks != nullptr) {
        temp_ptoks = sc_build_parse_toks(p->intern, p->toks, p->len);
        ptoks = temp_ptoks;
    }

    uint32_t *temp_parts = nullptr;
    size_t temp_parts_cap = 0;
    const bool use_temp_parts = (temp_ptoks != nullptr);

    struct ParseResult res = {};
    while (true) {
        struct ParsePools pools = sc_make_pools_view(p, ptoks, 0);
        if (use_temp_parts) {
            pools.msg_parts = (sc_slice_uint32_t){ .ptr = temp_parts, .len = temp_parts_cap };
        }
        struct ParseInput in = {
            .pos = p->pos,
            .half_closed = p->half_closed,
            .recursion_depth = p->diag->recursion_depth,
            .recursion_limit = p->diag->recursion_limit,
            .preset_exceeded = p->diag->recursion_limit_exceeded,
        };
        res = parse_message_parts(&pools, in);
        if (res.status == PARSE_GROW) {
            if (use_temp_parts) {
                sc_pool_ensure_cap((void **)&temp_parts, &temp_parts_cap, sizeof(*temp_parts), res.grow_need, 8);
            } else {
                sc_pools_grow(&p->pools, res.grow_pool, res.grow_need);
            }
            continue;
        }
        break;
    }

    if (!sc_handle_parse_status(p, &res, expected)) {
        free(temp_parts);
        free(temp_ptoks);
        return false;
    }

    const uint32_t *parts = use_temp_parts ? temp_parts : p->pools.msg_parts;
    size_t total_len = 0;
    for (uint32_t i = 0; i < res.msg_parts_used; ++i) {
        size_t part_len = sc_intern_len(p->intern, parts[i]);
        if (part_len > SIZE_MAX - total_len) abort();
        total_len += part_len;
    }

    if (res.msg_parts_used == 1) {
        *out = parts[0];
    } else {
        char *text = malloc(total_len + 1);
        if (text == nullptr) abort();
        size_t off = 0;
        for (uint32_t i = 0; i < res.msg_parts_used; ++i) {
            size_t part_len = sc_intern_len(p->intern, parts[i]);
            memcpy(text + off, sc_intern_str(p->intern, parts[i]), part_len);
            off += part_len;
        }
        text[total_len] = '\0';
        *out = sc_intern_n(p->intern, text, total_len);
        free(text);
    }

    free(temp_parts);
    free(temp_ptoks);
    return true;
}

static void sc_register_typedef(ScParser *p, ScSymId name) {
    if (p->typedef_count > 0 &&
        parse_typedef_list_contains((sc_slice_c_uint32_t){ .ptr = p->typedefs, .len = p->typedef_count },
                                    p->typedef_count, name)) {
        return;
    }
    if (p->typedef_count >= p->typedef_cap) {
        void *buf = p->typedefs;
        sc_parser_grow(&buf, &p->typedef_cap, sizeof(ScSymId), 32);
        p->typedefs = buf;
    }
    p->typedefs[p->typedef_count++] = name;
}

static bool sc_starts_type(const ScParser *p) {
    if (p->ptoks == nullptr || p->len == 0) return false;
    return parse_starts_type_at(
        (sc_slice_c_struct_ParseTok){ .ptr = p->ptoks, .len = p->len },
        p->pos,
        (sc_slice_c_uint32_t){ .ptr = p->typedefs, .len = p->typedef_count },
        p->typedef_count);
}

/* Forward declarations */
static ScExpr *sc_parse_expr(ScParser *p);
static ScExpr *sc_parse_assign(ScParser *p);
static ScStmt *sc_parse_stmt(ScParser *p);
static ScStmt *sc_parse_block(ScParser *p);
static ScAstType *sc_parse_type_with_declarator(ScParser *p, ScSymId *out_name);

typedef struct ParseAttrs ScAttrInfo;

[[nodiscard]] static bool sc_validate_attrs(ScParser *p, const ScAttrInfo *attrs, ScSpan next_span,
                                            bool allow_packed, bool allow_cell, bool allow_guarded_by,
                                            bool allow_requires_lock, bool allow_filc_extern) {
    struct ParseResult res = parse_validate_attrs(
        attrs, sc_span_to_parse(next_span),
        allow_packed, allow_cell, allow_guarded_by, allow_requires_lock, allow_filc_extern);
    if (res.status == PARSE_OK) return true;
    sc_report_parse_err(p->diag, res.err_kind, sc_span_from_parse(res.err_span), nullptr);
    return false;
}

[[nodiscard]] static bool sc_reject_misplaced_attrs(ScParser *p, const ScAttrInfo *attrs,
                                                    bool allow_cell, bool allow_guarded_by,
                                                    bool allow_requires_lock, bool allow_filc_extern) {
    return sc_validate_attrs(p, attrs, (ScSpan){}, true,
                             allow_cell, allow_guarded_by, allow_requires_lock, allow_filc_extern);
}

[[nodiscard]] static bool sc_parse_attributes(ScParser *p, ScAttrInfo *out) {
    struct ParseResult res = {};
    while (true) {
        struct ParsePools pools = sc_make_pools_view(p, p->ptoks, 0);
        struct ParseInput in = {
            .pos = p->pos,
            .half_closed = p->half_closed,
            .recursion_depth = p->diag->recursion_depth,
            .recursion_limit = p->diag->recursion_limit,
            .preset_exceeded = p->diag->recursion_limit_exceeded,
        };
        struct ParseAttrs dummy = {};
        res = parse_attributes_into(&pools, in, out != nullptr ? out : &dummy, out != nullptr);
        if (res.status == PARSE_GROW) {
            sc_pools_grow(&p->pools, res.grow_pool, res.grow_need);
            continue;
        }
        break;
    }
    return sc_handle_parse_status(p, &res, nullptr);
}

[[nodiscard]] static bool sc_parse_lifetime_params(ScParser *p, ScSymId **out_list, size_t *out_count) {
    const bool record = (out_list != nullptr && out_count != nullptr);
    struct ParseResult res = {};
    while (true) {
        struct ParsePools pools = sc_make_pools_view(p, p->ptoks, 0);
        struct ParseInput in = {
            .pos = p->pos,
            .half_closed = p->half_closed,
            .recursion_depth = p->diag->recursion_depth,
            .recursion_limit = p->diag->recursion_limit,
            .preset_exceeded = p->diag->recursion_limit_exceeded,
        };
        res = parse_lifetime_params_into(&pools, in, record);
        if (res.status == PARSE_GROW) {
            sc_pools_grow(&p->pools, res.grow_pool, res.grow_need);
            continue;
        }
        break;
    }
    if (!sc_handle_parse_status(p, &res, nullptr)) return false;
    if (record && res.lifetimes_used > 0) {
        *out_list = sc_arena_alloc_array(p->arena, ScSymId, res.lifetimes_used);
        memcpy(*out_list, p->pools.lifetimes, res.lifetimes_used * sizeof(ScSymId));
        *out_count = res.lifetimes_used;
    }
    return true;
}

static ScAstType *sc_parse_base_type(ScParser *p) {
    size_t lt_count = sc_snapshot_local_tags(p);
    struct ParseResult res = {};
    while (true) {
        struct ParsePools pools = sc_make_pools_view(p, p->ptoks, lt_count);
        struct ParseInput in = {
            .pos = p->pos,
            .half_closed = p->half_closed,
            .recursion_depth = p->diag->recursion_depth,
            .recursion_limit = p->diag->recursion_limit,
            .preset_exceeded = p->diag->recursion_limit_exceeded,
        };
        res = parse_base_type_into(&pools, in);
        if (res.status == PARSE_GROW) {
            sc_pools_grow(&p->pools, res.grow_pool, res.grow_need);
            continue;
        }
        break;
    }
    if (!sc_handle_parse_status(p, &res, nullptr)) return nullptr;
    return materialize_type(p, &res);
}

static ScAstType *sc_parse_type_with_declarator(ScParser *p, ScSymId *out_name) {
    if (!sc_preflight_recursion(p)) return nullptr;
    size_t lt_count = sc_snapshot_local_tags(p);
    struct ParseResult res = {};
    while (true) {
        struct ParsePools pools = sc_make_pools_view(p, p->ptoks, lt_count);
        struct ParseInput in = {
            .pos = p->pos,
            .half_closed = p->half_closed,
            .recursion_depth = p->diag->recursion_depth,
            .recursion_limit = p->diag->recursion_limit,
            .preset_exceeded = p->diag->recursion_limit_exceeded,
            .want_name = (out_name != nullptr),
        };
        res = parse_type_with_declarator_into(&pools, in);
        if (res.status == PARSE_GROW) {
            sc_pools_grow(&p->pools, res.grow_pool, res.grow_need);
            continue;
        }
        break;
    }
    if (!sc_handle_parse_status(p, &res, nullptr)) return nullptr;
    if (out_name != nullptr) *out_name = res.decl_name;
    return materialize_type(p, &res);
}

static ScExpr *sc_parse_assign(ScParser *p) {
    if (!sc_preflight_recursion(p)) return nullptr;
    size_t lt_count = sc_snapshot_local_tags(p);
    struct ParseResult res = {};
    while (true) {
        struct ParsePools pools = sc_make_pools_view(p, p->ptoks, lt_count);
        struct ParseInput in = {
            .pos = p->pos,
            .half_closed = p->half_closed,
            .recursion_depth = p->diag->recursion_depth,
            .recursion_limit = p->diag->recursion_limit,
            .preset_exceeded = p->diag->recursion_limit_exceeded,
        };
        res = parse_assign_into(&pools, in);
        if (res.status == PARSE_GROW) {
            sc_pools_grow(&p->pools, res.grow_pool, res.grow_need);
            continue;
        }
        break;
    }
    if (!sc_handle_parse_status(p, &res, nullptr)) return nullptr;
    return materialize_expr(p, &res);
}

static ScExpr *sc_parse_expr(ScParser *p) {
    return sc_parse_assign(p);
}

/* ---- Statements, Blocks, Switches, Local-Tag hoisting & Top-Level Decls (Stage 15c) ---- */

static ScStmt *sc_parse_var_decl(ScParser *p, bool require_semi) {
    ScSpan start = sc_peek(p).span;
    bool is_static = sc_match(p, SC_TOK_KW_STATIC);
    ScSymId name = SC_SYM_NONE;
    ScAstType *ty = sc_parse_type_with_declarator(p, &name);
    if (ty == nullptr) return nullptr;
    if (name == SC_SYM_NONE) {
        sc_diag_error(p->diag, "SC0116", sc_peek(p).span, "expected variable name");
        return nullptr;
    }
    ScExpr *init = nullptr;
    if (sc_match(p, SC_TOK_EQ)) {
        init = sc_parse_assign(p);
        if (init == nullptr) return nullptr;
    }
    ScToken end = sc_peek(p);
    if (require_semi && !sc_expect(p, SC_TOK_SEMI, "expected ';' after variable declaration")) {
        return nullptr;
    }
    ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
    s->kind = SC_STMT_VAR;
    s->span = sc_span_merge(start, end.span);
    s->var.name = name;
    s->var.type = ty;
    s->var.init = init;
    s->var.is_const = ty->is_const;
    s->var.is_static = is_static;
    return s;
}

static ScStmt *sc_parse_block_item(ScParser *p) {
    ScToken kind = sc_peek(p);
    if (!parse_is_local_record_fwd((enum ParseTokKind)kind.kind,
                                   (enum ParseTokKind)sc_peek_at(p, 1).kind,
                                   (enum ParseTokKind)sc_peek_at(p, 2).kind)) {
        return sc_parse_stmt(p);
    }
    sc_advance(p);
    ScToken name = sc_advance(p);
    ScToken semi = sc_advance(p);
    bool is_union = kind.kind == SC_TOK_KW_UNION;
    const ScLocalTag *prior = sc_find_local_tag(p, name.sym, p->block_tags);
    if (prior != nullptr && prior->decl->record.is_union != is_union) {
        sc_diag_error(p->diag, "SC0227", name.span, "forward declaration conflicts with the kind of this tag");
        return nullptr;
    }
    if (prior == nullptr) {
        /* Backend A emits these opaque types as declarations with unique
         * names. References have already been bound in their block scope. */
        uint8_t unique[80];
        ScFileId root = p->toks[p->len - 1].span.file_id;
        if (p->local_tag_count == SIZE_MAX) abort();
        struct ParseFormatResult fmt = parse_format_local_tag(
            root, p->local_tag_count++, (sc_slice_uint8_t){ .ptr = unique, .len = sizeof(unique) });
        if (!fmt.ok) abort();
        ScDecl *decl = sc_arena_alloc(p->arena, ScDecl);
        *decl = (ScDecl){ .kind = SC_DECL_STRUCT, .name = sc_intern_n(p->intern, (const char *)unique, fmt.len),
                         .span = name.span, .tag_input = root,
                         .record = { .is_forward = true, .is_union = is_union } };
        ScLocalTag *tag = sc_arena_alloc(p->arena, ScLocalTag);
        *tag = (ScLocalTag){ .name = name.sym, .decl = decl, .in_scope = p->local_tags, .all = p->all_local_tags };
        p->local_tags = p->all_local_tags = tag;
    }
    ScStmt *empty = sc_arena_alloc(p->arena, ScStmt);
    empty->kind = SC_STMT_BLOCK;
    empty->span = sc_span_merge(kind.span, semi.span);
    return empty;
}

static ScStmt *sc_parse_block(ScParser *p) {
    ScToken lb = sc_peek(p);
    if (!sc_expect(p, SC_TOK_LBRACE, "expected '{'")) return nullptr;

    ScStmt **stmts = nullptr;
    size_t count = 0;
    size_t cap = 0;
    const ScLocalTag *outer = p->block_tags;
    p->block_tags = p->local_tags;

    while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
        size_t before = p->pos;
        ScStmt *st = sc_parse_block_item(p);
        if (st == nullptr || p->pos <= before) {
            p->local_tags = p->block_tags;
            p->block_tags = outer;
            free(stmts);
            return nullptr;
        }
        if (count >= cap) {
            void *buf = stmts;
            sc_parser_grow(&buf, &cap, sizeof(ScStmt *), 8);
            stmts = buf;
        }
        stmts[count++] = st;
    }
    ScToken rb = sc_peek(p);
    p->local_tags = p->block_tags;
    p->block_tags = outer;
    if (!sc_expect(p, SC_TOK_RBRACE, "expected '}'")) { free(stmts); return nullptr; }

    ScStmt *blk = sc_arena_alloc(p->arena, ScStmt);
    blk->kind = SC_STMT_BLOCK;
    blk->span = sc_span_merge(lb.span, rb.span);
    blk->block.count = count;
    if (count > 0) {
        blk->block.stmts = sc_arena_alloc_array(p->arena, ScStmt *, count);
        memcpy(blk->block.stmts, stmts, count * sizeof(ScStmt *));
    }
    free(stmts);
    return blk;
}

/* static_assert(condition, message); after its keyword. */
static bool sc_parse_static_assert(ScParser *p, ScExpr **condition, ScSymId *message, ScSpan *end) {
    *message = SC_SYM_NONE;
    if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after static_assert")) return false;
    *condition = sc_parse_assign(p);
    if (*condition == nullptr) return false;
    if (sc_match(p, SC_TOK_COMMA) && !sc_parse_message(p, message, "expected a string after ',' in static_assert")) return false;
    if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after static_assert")) return false;
    *end = sc_peek(p).span;
    return sc_expect(p, SC_TOK_SEMI, "expected ';' after static_assert");
}

static ScStmt *sc_parse_stmt_impl(ScParser *p);

static ScStmt *sc_parse_stmt(ScParser *p) {
    if (!sc_recursion_enter(p->diag, sc_peek(p).span)) return nullptr;
    ScStmt *result = sc_parse_stmt_impl(p);
    sc_recursion_leave(p->diag);
    return result;
}

static ScStmt *sc_parse_stmt_impl(ScParser *p) {
    ScAttrInfo sattrs = {};
    if (!sc_parse_attributes(p, &sattrs)) return nullptr;
    if (!sc_validate_attrs(p, &sattrs, sc_peek(p).span, false, false, false, false, false)) return nullptr;
    ScToken t = sc_peek(p);

    if (t.kind == SC_TOK_LBRACE) {
        return sc_parse_block(p);
    }
    if (t.kind == SC_TOK_KW_STATIC_ASSERT) {
        sc_advance(p);
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_STATIC_ASSERT;
        ScSpan end;
        if (!sc_parse_static_assert(p, &s->static_assert_s.cond, &s->static_assert_s.msg, &end)) return nullptr;
        s->span = sc_span_merge(t.span, end);
        return s;
    }
    if (t.kind == SC_TOK_KW_ARENA) {
        sc_advance(p);
        if (sc_peek(p).kind != SC_TOK_IDENT) {
            sc_diag_error(p->diag, "SC0123", sc_peek(p).span, "expected arena region name after 'arena'");
            return nullptr;
        }
        ScToken aname = sc_advance(p);
        if (sc_peek(p).kind == SC_TOK_IDENT) {
            const char *op = sc_intern_str(p->intern, aname.sym);
            bool reset = strcmp(op, "reset") == 0;
            if (reset || strcmp(op, "free") == 0) {
                ScToken name = sc_advance(p);
                ScToken end = sc_peek(p);
                if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after arena operation")) return nullptr;
                ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
                s->kind = reset ? SC_STMT_ARENA_RESET : SC_STMT_ARENA_FREE;
                s->span = sc_span_merge(t.span, end.span);
                s->arena_op.name = name.sym;
                return s;
            }
        }
        ScStmt *body = sc_parse_block(p);
        if (body == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_ARENA;
        s->span = sc_span_merge(t.span, body->span);
        s->arena_s.name = aname.sym;
        s->arena_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_KW_SWITCH) {
        sc_advance(p);
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'switch'")) return nullptr;
        ScExpr *cond = sc_parse_expr(p);
        if (cond == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after switch condition")) return nullptr;
        if (!sc_expect(p, SC_TOK_LBRACE, "expected '{' in switch")) return nullptr;

        ScSwitchCase *cases = nullptr;
        size_t ccount = 0;
        size_t ccap = 0;
        const ScLocalTag *outer = p->block_tags;
        p->block_tags = p->local_tags;
        while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
            ScSwitchCase sc = { .span = sc_peek(p).span };
            if (sc_match(p, SC_TOK_KW_CASE)) {
                sc.label = sc_parse_assign(p);
                if (sc.label == nullptr) { p->local_tags = p->block_tags; p->block_tags = outer; free(cases); return nullptr; }
                if (!sc_expect(p, SC_TOK_COLON, "expected ':' after case label")) { p->local_tags = p->block_tags; p->block_tags = outer; free(cases); return nullptr; }
            } else if (sc_match(p, SC_TOK_KW_DEFAULT)) {
                sc.is_default = true;
                if (!sc_expect(p, SC_TOK_COLON, "expected ':' after default")) { p->local_tags = p->block_tags; p->block_tags = outer; free(cases); return nullptr; }
            } else {
                sc_diag_error(p->diag, "SC0125", sc_peek(p).span, "expected 'case' or 'default' in structured switch");
                p->local_tags = p->block_tags;
                p->block_tags = outer;
                free(cases);
                return nullptr;
            }
            ScStmt **stmts = nullptr;
            size_t scount = 0;
            size_t scap = 0;
            while (sc_peek(p).kind != SC_TOK_KW_CASE &&
                   sc_peek(p).kind != SC_TOK_KW_DEFAULT &&
                   sc_peek(p).kind != SC_TOK_RBRACE &&
                   sc_peek(p).kind != SC_TOK_EOF) {
                if (sc_peek(p).kind == SC_TOK_LBRACKET2 && sc_peek_at(p, 1).kind == SC_TOK_IDENT &&
                    strcmp(sc_intern_str(p->intern, sc_peek_at(p, 1).sym), "fallthrough") == 0 &&
                    sc_peek_at(p, 2).kind == SC_TOK_RBRACKET2) {
                    ScSpan marker = sc_advance(p).span;
                    sc_advance(p);
                    sc_advance(p);
                    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after [[fallthrough]]")) {
                        p->local_tags = p->block_tags;
                        p->block_tags = outer;
                        free(stmts);
                        free(cases);
                        return nullptr;
                    }
                    ScTokKind next = sc_peek(p).kind;
                    if (next != SC_TOK_KW_CASE && next != SC_TOK_KW_DEFAULT) {
                        sc_diag_error(p->diag, "SC0124", marker, "[[fallthrough]] must precede the next switch label");
                        p->local_tags = p->block_tags;
                        p->block_tags = outer;
                        free(stmts);
                        free(cases);
                        return nullptr;
                    }
                    sc.fallthrough = true;
                    break;
                }
                size_t before = p->pos;
                ScStmt *st = sc_parse_block_item(p);
                if (st == nullptr || p->pos <= before) {
                    p->local_tags = p->block_tags;
                    p->block_tags = outer;
                    free(stmts);
                    free(cases);
                    return nullptr;
                }
                if (scount >= scap) {
                    void *buf = stmts;
                    sc_parser_grow(&buf, &scap, sizeof(ScStmt *), 4);
                    stmts = buf;
                }
                stmts[scount++] = st;
            }
            sc.stmt_count = scount;
            if (scount > 0) {
                sc.stmts = sc_arena_alloc_array(p->arena, ScStmt *, scount);
                memcpy(sc.stmts, stmts, scount * sizeof(ScStmt *));
            }
            free(stmts);
            if (ccount >= ccap) {
                void *buf = cases;
                sc_parser_grow(&buf, &ccap, sizeof(ScSwitchCase), 4);
                cases = buf;
            }
            cases[ccount++] = sc;
        }
        ScToken rb = sc_peek(p);
        p->local_tags = p->block_tags;
        p->block_tags = outer;
        if (!sc_expect(p, SC_TOK_RBRACE, "expected '}' after switch")) { free(cases); return nullptr; }

        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_SWITCH;
        s->span = sc_span_merge(t.span, rb.span);
        s->switch_s.cond = cond;
        s->switch_s.case_count = ccount;
        if (ccount > 0) {
            s->switch_s.cases = sc_arena_alloc_array(p->arena, ScSwitchCase, ccount);
            memcpy(s->switch_s.cases, cases, ccount * sizeof(ScSwitchCase));
        }
        free(cases);
        return s;
    }
    if (t.kind == SC_TOK_KW_IF) {
        sc_advance(p);
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'if'")) return nullptr;
        ScExpr *cond = sc_parse_expr(p);
        if (cond == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after if condition")) return nullptr;
        ScStmt *then_br = sc_parse_stmt(p);
        if (then_br == nullptr) return nullptr;
        ScStmt *else_br = nullptr;
        if (sc_match(p, SC_TOK_KW_ELSE)) {
            else_br = sc_parse_stmt(p);
            if (else_br == nullptr) return nullptr;
        }
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_IF;
        s->span = sc_span_merge(t.span, else_br != nullptr ? else_br->span : then_br->span);
        s->if_s.cond = cond;
        s->if_s.then_br = then_br;
        s->if_s.else_br = else_br;
        return s;
    }
    if (t.kind == SC_TOK_KW_DO) {
        sc_advance(p);
        ScStmt *body = sc_parse_stmt(p);
        if (body == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_KW_WHILE, "expected 'while' after 'do' body")) return nullptr;
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'while'")) return nullptr;
        ScExpr *cond = sc_parse_expr(p);
        if (cond == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after do-while condition")) return nullptr;
        ScSpan end = sc_peek(p).span;
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after do-while statement")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_DO_WHILE;
        s->span = sc_span_merge(t.span, end);
        s->while_s.cond = cond;
        s->while_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_KW_WHILE) {
        sc_advance(p);
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'while'")) return nullptr;
        ScExpr *cond = sc_parse_expr(p);
        if (cond == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after while condition")) return nullptr;
        ScStmt *body = sc_parse_stmt(p);
        if (body == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_WHILE;
        s->span = sc_span_merge(t.span, body->span);
        s->while_s.cond = cond;
        s->while_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_KW_FOR) {
        sc_advance(p);
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'for'")) return nullptr;
        ScStmt *init = nullptr;
        if (sc_peek(p).kind != SC_TOK_SEMI) {
            if (sc_starts_type(p)) {
                init = sc_parse_var_decl(p, true);
            } else {
                ScExpr *ie = sc_parse_expr(p);
                if (ie == nullptr) return nullptr;
                if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after for init")) return nullptr;
                init = sc_arena_alloc(p->arena, ScStmt);
                init->kind = SC_STMT_EXPR;
                init->span = ie->span;
                init->expr.expr = ie;
            }
            if (init == nullptr) return nullptr;
        } else {
            sc_advance(p);
        }
        ScExpr *cond = nullptr;
        if (sc_peek(p).kind != SC_TOK_SEMI) {
            cond = sc_parse_expr(p);
            if (cond == nullptr) return nullptr;
        }
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after for condition")) return nullptr;
        ScExpr *step = nullptr;
        if (sc_peek(p).kind != SC_TOK_RPAREN) {
            step = sc_parse_expr(p);
            if (step == nullptr) return nullptr;
        }
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after for header")) return nullptr;
        ScStmt *body = sc_parse_stmt(p);
        if (body == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_FOR;
        s->span = sc_span_merge(t.span, body->span);
        s->for_s.init = init;
        s->for_s.cond = cond;
        s->for_s.step = step;
        s->for_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_KW_RETURN) {
        sc_advance(p);
        ScExpr *val = nullptr;
        if (sc_peek(p).kind != SC_TOK_SEMI) {
            val = sc_parse_expr(p);
            if (val == nullptr) return nullptr;
        }
        ScToken semi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after return")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_RETURN;
        s->span = sc_span_merge(t.span, semi.span);
        s->ret.expr = val;
        return s;
    }
    if (t.kind == SC_TOK_KW_BREAK) {
        sc_advance(p);
        ScToken semi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after break")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_BREAK;
        s->span = sc_span_merge(t.span, semi.span);
        return s;
    }
    if (t.kind == SC_TOK_KW_CONTINUE) {
        sc_advance(p);
        ScToken semi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after continue")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_CONTINUE;
        s->span = sc_span_merge(t.span, semi.span);
        return s;
    }
    if (t.kind == SC_TOK_KW_GOTO) {
        sc_advance(p);
        if (sc_peek(p).kind != SC_TOK_IDENT) {
            sc_diag_error(p->diag, "SC0117", sc_peek(p).span, "expected label name after goto");
            return nullptr;
        }
        ScToken lbl = sc_advance(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after goto")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_GOTO;
        s->span = sc_span_merge(t.span, lbl.span);
        s->goto_s.label = lbl.sym;
        return s;
    }
    if (t.kind == SC_TOK_KW_DEFER) {
        sc_advance(p);
        ScStmt *body = sc_parse_stmt(p);
        if (body == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_DEFER;
        s->span = sc_span_merge(t.span, body->span);
        s->defer_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_IDENT && sc_peek_at(p, 1).kind == SC_TOK_COLON) {
        sc_advance(p);
        sc_advance(p);
        ScStmt *inner = sc_parse_stmt(p);
        if (inner == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_LABEL;
        s->span = sc_span_merge(t.span, inner->span);
        s->label_s.label = t.sym;
        s->label_s.stmt = inner;
        return s;
    }
    if (t.kind == SC_TOK_KW_STATIC || sc_starts_type(p)) {
        return sc_parse_var_decl(p, true);
    }

    ScExpr *e = sc_parse_expr(p);
    if (e == nullptr) return nullptr;
    ScToken semi = sc_peek(p);
    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after expression")) return nullptr;
    ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
    s->kind = SC_STMT_EXPR;
    s->span = sc_span_merge(e->span, semi.span);
    s->expr.expr = e;
    return s;
}

static ScDecl *sc_parse_record_decl(ScParser *p, bool is_union, ScSpan start, const ScAttrInfo *attrs) {
    if (sc_peek(p).kind != SC_TOK_IDENT) {
        sc_diag_error(p->diag, "SC0118", sc_peek(p).span, "expected struct/union name");
        return nullptr;
    }
    ScToken name = sc_advance(p);
    ScSymId *lt_params = nullptr;
    size_t lt_count = 0;
    if (!sc_parse_lifetime_params(p, &lt_params, &lt_count)) return nullptr;

    ScToken semi = sc_peek(p);
    if (sc_match(p, SC_TOK_SEMI)) {
        if (!sc_reject_misplaced_attrs(p, attrs, false, false, false, false)) return nullptr;
        if (!parse_record_fwd_attrs_ok(attrs->is_cell, attrs->is_packed, attrs->tagged_by != SC_SYM_NONE,
                                       attrs->drop_fn != SC_SYM_NONE, attrs->drop_ptr_fn != SC_SYM_NONE, lt_count)) {
            sc_diag_error(p->diag, "SC0118", start, "record layout, ownership and lifetimes belong on the definition");
            return nullptr;
        }
        ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
        d->kind = SC_DECL_STRUCT;
        d->name = name.sym;
        d->span = sc_span_merge(start, semi.span);
        d->record.is_union = is_union;
        d->record.is_forward = true;
        return d;
    }
    if (!sc_reject_misplaced_attrs(p, attrs, true, false, false, false)) return nullptr;

    if (!sc_expect(p, SC_TOK_LBRACE, "expected '{' in struct/union definition")) return nullptr;

    ScFieldDecl *fields = nullptr;
    size_t count = 0;
    size_t cap = 0;
    while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
        ScAttrInfo fattr = {};
        if (!sc_parse_attributes(p, &fattr)) { free(fields); return nullptr; }
        if (!sc_validate_attrs(p, &fattr, sc_peek(p).span, false, false, false, false, false)) {
            free(fields);
            return nullptr;
        }
        /* Anonymous tagged union block inside a struct: `union { [[sc::when(A)]] int a; ... };` */
        if (!is_union && sc_peek(p).kind == SC_TOK_KW_UNION && sc_peek_at(p, 1).kind == SC_TOK_LBRACE) {
            sc_advance(p); /* union */
            sc_advance(p); /* { */
            while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
                ScAttrInfo vattr = {};
                if (!sc_parse_attributes(p, &vattr)) { free(fields); return nullptr; }
                if (!sc_reject_misplaced_attrs(p, &vattr, false, false, false, false)) { free(fields); return nullptr; }
                ScSpan vstart = sc_peek(p).span;
                ScSymId vname = SC_SYM_NONE;
                ScAstType *vty = sc_parse_type_with_declarator(p, &vname);
                if (vty == nullptr) { free(fields); return nullptr; }
                ScToken vsemi = sc_peek(p);
                if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after union variant")) { free(fields); return nullptr; }
                if (count >= cap) {
                    void *buf = fields;
                    sc_parser_grow(&buf, &cap, sizeof(ScFieldDecl), 8);
                    fields = buf;
                }
                fields[count++] = (ScFieldDecl){
                    .name = vname,
                    .type = vty,
                    .span = sc_span_merge(vstart, vsemi.span),
                    .is_union_variant = true,
                    .when_variant = vattr.when_variant,
                };
            }
            if (!sc_expect(p, SC_TOK_RBRACE, "expected '}' after union")) { free(fields); return nullptr; }
            if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after union")) { free(fields); return nullptr; }
            continue;
        }
        ScSpan fstart = sc_peek(p).span;
        ScSymId fname = SC_SYM_NONE;
        ScAstType *fty = sc_parse_type_with_declarator(p, &fname);
        if (fty == nullptr) { free(fields); return nullptr; }
        ScExpr *bw = nullptr;
        if (!is_union && sc_match(p, SC_TOK_COLON)) {
            bw = sc_parse_assign(p);
            if (bw == nullptr) { free(fields); return nullptr; }
        }
        if (fname == SC_SYM_NONE && bw == nullptr) {
            sc_diag_error(p->diag, "SC0119", sc_peek(p).span, "expected field name");
            free(fields);
            return nullptr;
        }
        ScToken fsemi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after struct field")) { free(fields); return nullptr; }
        if (count >= cap) {
            void *buf = fields;
            sc_parser_grow(&buf, &cap, sizeof(ScFieldDecl), 8);
            fields = buf;
        }
        fields[count++] = (ScFieldDecl){
            .name = fname,
            .type = fty,
            .span = sc_span_merge(fstart, fsemi.span),
            .counted_by = fattr.counted_by,
            .sized_by = fattr.sized_by,
            .bit_width = bw,
        };
    }
    ScToken rb = sc_peek(p);
    if (!sc_expect(p, SC_TOK_RBRACE, "expected '}'")) { free(fields); return nullptr; }
    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after struct definition")) { free(fields); return nullptr; }

    ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
    d->kind = SC_DECL_STRUCT;
    d->name = name.sym;
    d->span = sc_span_merge(start, rb.span);
    d->record.is_union = is_union;
    d->record.is_cell = attrs->is_cell;
    d->record.is_packed = attrs->is_packed;
    d->record.tagged_by = attrs->tagged_by;
    d->record.field_count = count;
    d->record.drop_fn = attrs->drop_fn;
    d->record.drop_ptr_fn = attrs->drop_ptr_fn;
    d->record.lifetime_params = lt_params;
    d->record.lifetime_param_count = lt_count;
    if (count > 0) {
        d->record.fields = sc_arena_alloc_array(p->arena, ScFieldDecl, count);
        memcpy(d->record.fields, fields, count * sizeof(ScFieldDecl));
    }
    free(fields);
    return d;
}

static bool sc_parse_enum_literal(ScParser *p, ScToken *lit, int64_t *out) {
    bool neg = sc_match(p, SC_TOK_MINUS);
    if (sc_peek(p).kind != SC_TOK_INT_LIT) {
        sc_diag_error(p->diag, "SC0128", sc_peek(p).span, "expected integer literal for enum value");
        return false;
    }
    *lit = sc_advance(p);
    struct ParseEnumVal r = parse_enum_literal_val(lit->int_val, neg);
    if (!r.ok) {
        sc_diag_error(p->diag, "SC0128", lit->span, "enum value out of signed 64-bit range");
        return false;
    }
    *out = r.value;
    return true;
}

/* An integer literal, negated or not. In parentheses another may be subtracted
 * from it, which is how <stdint.h> writes INT64_MIN. */
static bool sc_parse_enum_value(ScParser *p, int64_t *out) {
    bool parens = sc_match(p, SC_TOK_LPAREN);
    ScToken lit = {};
    if (!sc_parse_enum_literal(p, &lit, out)) return false;
    if (!parens) return true;
    if (sc_match(p, SC_TOK_MINUS)) {
        ScToken second = {};
        int64_t amount = 0;
        if (!sc_parse_enum_literal(p, &second, &amount)) return false;
        struct ParseEnumVal diff = parse_enum_diff_val(
            *out, lit.int_val, lit.int_long_count, lit.int_is_unsigned,
            amount, second.int_val, second.int_long_count, second.int_is_unsigned);
        if (!diff.ok) {
            sc_diag_error(p->diag, "SC0128", lit.span, "enum value needs a signed difference in the range of its type");
            return false;
        }
        *out = diff.value;
    }
    return sc_expect(p, SC_TOK_RPAREN, "expected ')' after enum value");
}

static ScDecl *sc_parse_enum_decl(ScParser *p, ScSpan start) {
    if (sc_peek(p).kind != SC_TOK_IDENT) {
        sc_diag_error(p->diag, "SC0126", sc_peek(p).span, "expected enum name");
        return nullptr;
    }
    ScToken name = sc_advance(p);
    ScAstType *underlying = nullptr;
    if (sc_match(p, SC_TOK_COLON)) {
        underlying = sc_parse_base_type(p);
        if (underlying == nullptr) return nullptr;
    }
    if (!sc_expect(p, SC_TOK_LBRACE, "expected '{' in enum definition")) return nullptr;

    ScEnumVariant *vars = nullptr;
    size_t count = 0;
    size_t cap = 0;
    int64_t next_val = 0;
    bool next_val_overflow = false;
    while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
        if (sc_peek(p).kind != SC_TOK_IDENT) {
            sc_diag_error(p->diag, "SC0127", sc_peek(p).span, "expected enum enumerator name");
            free(vars);
            return nullptr;
        }
        ScToken vt = sc_advance(p);
        int64_t val = next_val;
        if (sc_match(p, SC_TOK_EQ)) {
            if (!sc_parse_enum_value(p, &val)) {
                free(vars);
                return nullptr;
            }
        } else if (next_val_overflow) {
            sc_diag_error(p->diag, "SC0128", vt.span, "implicit enum value overflows signed 64-bit range");
            free(vars);
            return nullptr;
        }
        struct ParseEnumVal step = parse_enum_next_val(val);
        next_val = step.value;
        next_val_overflow = !step.ok;
        if (count >= cap) {
            void *buf = vars;
            sc_parser_grow(&buf, &cap, sizeof(ScEnumVariant), 8);
            vars = buf;
        }
        vars[count++] = (ScEnumVariant){ .name = vt.sym, .value = val, .span = vt.span };
        if (!sc_match(p, SC_TOK_COMMA)) break;
    }
    ScToken rb = sc_peek(p);
    if (!sc_expect(p, SC_TOK_RBRACE, "expected '}' after enum")) { free(vars); return nullptr; }
    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after enum")) { free(vars); return nullptr; }

    ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
    d->kind = SC_DECL_ENUM;
    d->name = name.sym;
    d->span = sc_span_merge(start, rb.span);
    d->enum_d.variant_count = count;
    d->enum_d.underlying_type = underlying;
    if (count > 0) {
        d->enum_d.variants = sc_arena_alloc_array(p->arena, ScEnumVariant, count);
        memcpy(d->enum_d.variants, vars, count * sizeof(ScEnumVariant));
    }
    free(vars);
    return d;
}

static ScDecl *sc_parse_top_decl(ScParser *p) {
    ScAttrInfo attrs = {};
    if (!sc_parse_attributes(p, &attrs)) return nullptr;

    ScSpan start = sc_peek(p).span;
    if (attrs.is_packed && sc_peek(p).kind != SC_TOK_KW_STRUCT &&
        sc_peek(p).kind != SC_TOK_KW_UNION && sc_peek(p).kind != SC_TOK_KW_TYPEDEF) {
        if (!sc_validate_attrs(p, &attrs, start, false, true, true, true, true)) return nullptr;
    }

    /* Top-level static_assert(...) */
    if (sc_peek(p).kind == SC_TOK_KW_STATIC_ASSERT) {
        if (!sc_reject_misplaced_attrs(p, &attrs, false, false, false, false)) return nullptr;
        sc_advance(p);
        ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
        d->kind = SC_DECL_STATIC_ASSERT;
        ScSpan end;
        if (!sc_parse_static_assert(p, &d->static_assert_d.cond, &d->static_assert_d.msg, &end)) return nullptr;
        d->span = sc_span_merge(start, end);
        return d;
    }

    /* Standalone enum definition: `enum Kind [: uint8_t] { ... };` */
    if (parse_is_standalone_enum_start((enum ParseTokKind)sc_peek(p).kind,
                                       (enum ParseTokKind)sc_peek_at(p, 1).kind,
                                       (enum ParseTokKind)sc_peek_at(p, 2).kind)) {
        if (!sc_reject_misplaced_attrs(p, &attrs, false, false, false, false)) return nullptr;
        sc_advance(p);
        return sc_parse_enum_decl(p, start);
    }

    /* typedef */
    if (sc_match(p, SC_TOK_KW_TYPEDEF)) {
        if ((sc_peek(p).kind == SC_TOK_KW_STRUCT || sc_peek(p).kind == SC_TOK_KW_UNION) &&
            (sc_peek_at(p, 1).kind == SC_TOK_LBRACE ||
             (sc_peek_at(p, 1).kind == SC_TOK_IDENT && sc_peek_at(p, 2).kind == SC_TOK_LBRACE))) {
            if (!sc_reject_misplaced_attrs(p, &attrs, true, false, false, false)) return nullptr;
            bool is_union = (sc_advance(p).kind == SC_TOK_KW_UNION);
            ScSymId tag = SC_SYM_NONE;
            if (sc_peek(p).kind == SC_TOK_IDENT) {
                tag = sc_advance(p).sym;
            }
            if (sc_peek(p).kind == SC_TOK_LBRACE) {
                sc_advance(p);
                ScFieldDecl *fields = nullptr;
                size_t count = 0;
                size_t cap = 0;
                while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
                    ScAttrInfo fattr = {};
                    if (!sc_parse_attributes(p, &fattr)) { free(fields); return nullptr; }
                    if (!sc_validate_attrs(p, &fattr, sc_peek(p).span, false, false, false, false, false)) {
                        free(fields);
                        return nullptr;
                    }
                    ScSpan fstart = sc_peek(p).span;
                    ScSymId fname = SC_SYM_NONE;
                    ScAstType *fty = sc_parse_type_with_declarator(p, &fname);
                    if (fty == nullptr) { free(fields); return nullptr; }
                    ScExpr *bw = nullptr;
                    if (!is_union && sc_match(p, SC_TOK_COLON)) {
                        bw = sc_parse_assign(p);
                        if (bw == nullptr) { free(fields); return nullptr; }
                    }
                    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after field")) { free(fields); return nullptr; }
                    if (count >= cap) {
                        void *buf = fields;
                        sc_parser_grow(&buf, &cap, sizeof(ScFieldDecl), 8);
                        fields = buf;
                    }
                    fields[count++] = (ScFieldDecl){ .name = fname, .type = fty, .span = fstart, .bit_width = bw };
                }
                if (!sc_expect(p, SC_TOK_RBRACE, "expected '}'")) { free(fields); return nullptr; }
                if (sc_peek(p).kind != SC_TOK_IDENT) {
                    sc_diag_error(p->diag, "SC0120", sc_peek(p).span, "expected typedef name");
                    free(fields);
                    return nullptr;
                }
                ScToken alias = sc_advance(p);
                if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after typedef")) { free(fields); return nullptr; }
                sc_register_typedef(p, alias.sym);
                ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
                d->kind = SC_DECL_STRUCT;
                d->name = tag != SC_SYM_NONE ? tag : alias.sym;
                d->span = sc_span_merge(start, alias.span);
                d->record.is_union = is_union;
                d->record.is_cell = attrs.is_cell;
                d->record.is_packed = attrs.is_packed;
                d->record.tagged_by = attrs.tagged_by;
                d->record.field_count = count;
                d->record.drop_fn = attrs.drop_fn;
                d->record.drop_ptr_fn = attrs.drop_ptr_fn;
                if (count > 0) {
                    d->record.fields = sc_arena_alloc_array(p->arena, ScFieldDecl, count);
                    memcpy(d->record.fields, fields, count * sizeof(ScFieldDecl));
                }
                free(fields);
                return d;
            }
        }
        if (!sc_validate_attrs(p, &attrs, start, false, false, false, false, false)) return nullptr;
        ScSymId alias = SC_SYM_NONE;
        ScAstType *ty = sc_parse_type_with_declarator(p, &alias);
        if (ty == nullptr) return nullptr;
        if (alias == SC_SYM_NONE) {
            sc_diag_error(p->diag, "SC0120", sc_peek(p).span, "expected typedef name");
            return nullptr;
        }
        ScToken semi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after typedef")) return nullptr;
        sc_register_typedef(p, alias);
        ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
        d->kind = SC_DECL_TYPEDEF;
        d->name = alias;
        d->span = sc_span_merge(start, semi.span);
        d->typedef_d.type = ty;
        return d;
    }

    /* Standalone struct/union definition or forward declaration. */
    if (parse_is_top_record_start((enum ParseTokKind)sc_peek(p).kind,
                                  (enum ParseTokKind)sc_peek_at(p, 1).kind,
                                  (enum ParseTokKind)sc_peek_at(p, 2).kind,
                                  (enum ParseTokKind)sc_peek_at(p, 3).kind)) {
        bool is_union = (sc_advance(p).kind == SC_TOK_KW_UNION);
        return sc_parse_record_decl(p, is_union, start, &attrs);
    }

    if (attrs.is_packed) {
        if (!sc_validate_attrs(p, &attrs, start, false, true, true, true, true)) return nullptr;
    }
    bool is_extern = false;
    bool is_static = false;
    bool is_atomic = false;
    bool is_thread_local = false;
    while (true) {
        if (sc_match(p, SC_TOK_KW_EXTERN))            is_extern = true;
        else if (sc_match(p, SC_TOK_KW_STATIC))       is_static = true;
        else if (sc_match(p, SC_TOK_KW_INLINE))       { /* accepted */ }
        else if (sc_match(p, SC_TOK_KW_ATOMIC))       is_atomic = true;
        else if (sc_match(p, SC_TOK_KW_THREAD_LOCAL)) is_thread_local = true;
        else if (sc_peek(p).kind == SC_TOK_LBRACKET2) {
            if (!sc_parse_attributes(p, &attrs)) return nullptr;
        }
        else break;
    }

    ScSymId name = SC_SYM_NONE;
    ScAstType *ret_or_var_ty = sc_parse_type_with_declarator(p, &name);
    if (ret_or_var_ty == nullptr) return nullptr;
    if (name == SC_SYM_NONE) {
        sc_diag_error(p->diag, "SC0121", sc_peek(p).span, "expected declaration name");
        return nullptr;
    }

    /* Function declaration or definition */
    if (sc_match(p, SC_TOK_LPAREN)) {
        if (!sc_reject_misplaced_attrs(p, &attrs, false, false, true, true)) return nullptr;
        if (is_atomic || is_thread_local) {
            sc_diag_error(p->diag, "SC0110", start,
                          "_Atomic and thread_local are not valid on function declarations");
            return nullptr;
        }
        ScParam *params = nullptr;
        size_t count = 0;
        size_t cap = 0;
        bool is_variadic = false;

        if (sc_peek(p).kind == SC_TOK_KW_VOID && sc_peek_at(p, 1).kind == SC_TOK_RPAREN) {
            sc_advance(p);
        } else {
            while (sc_peek(p).kind != SC_TOK_RPAREN && sc_peek(p).kind != SC_TOK_EOF) {
                if (sc_match(p, SC_TOK_ELLIPSIS)) {
                    is_variadic = true;
                    break;
                }
                ScSpan pstart = sc_peek(p).span;
                ScSymId pname = SC_SYM_NONE;
                ScAstType *pty = sc_parse_type_with_declarator(p, &pname);
                if (pty == nullptr) { free(params); return nullptr; }
                if (count >= cap) {
                    void *buf = params;
                    sc_parser_grow(&buf, &cap, sizeof(ScParam), 4);
                    params = buf;
                }
                params[count++] = (ScParam){
                    .name = pname,
                    .type = pty,
                    .span = pstart,
                };
                if (!sc_match(p, SC_TOK_COMMA)) break;
                if (!sc_refuse_trailing_comma(p, false)) { free(params); return nullptr; }
            }
        }
        ScToken rp = sc_peek(p);
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after parameter list")) {
            free(params);
            return nullptr;
        }

        ScStmt *body = nullptr;
        ScSpan end_span = rp.span;
        if (sc_peek(p).kind == SC_TOK_LBRACE) {
            body = sc_parse_block(p);
            if (body == nullptr) { free(params); return nullptr; }
            end_span = body->span;
        } else {
            ScToken semi = sc_peek(p);
            if (!sc_expect(p, SC_TOK_SEMI, "expected ';' or '{' after function signature")) {
                free(params);
                return nullptr;
            }
            end_span = semi.span;
        }

        if (attrs.is_filc_extern) {
            if (body != nullptr) {
                sc_diag_error(p->diag, "SC0110", sc_span_from_parse(attrs.filc_extern_span),
                              "[[sc::filc_extern]] is only valid on a bodyless function declaration");
                free(params);
                return nullptr;
            }
            if (is_static) {
                sc_diag_error(p->diag, "SC0110", sc_span_from_parse(attrs.filc_extern_span),
                              "[[sc::filc_extern]] function declaration cannot be static");
                free(params);
                return nullptr;
            }
        }

        ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
        d->kind = SC_DECL_FUNC;
        d->name = name;
        d->span = sc_span_merge(start, end_span);
        d->func.ret_type = ret_or_var_ty;
        d->func.param_count = count;
        d->func.body = body;
        d->func.is_extern = is_extern;
        d->func.is_filc_extern = attrs.is_filc_extern;
        d->func.is_static = is_static;
        d->func.is_variadic = is_variadic;
        d->func.requires_lock_count = attrs.requires_lock_count;
        for (uint8_t li = 0; li < attrs.requires_lock_count; ++li) {
            d->func.requires_locks[li] = attrs.requires_locks[li];
        }
        if (count > 0) {
            d->func.params = sc_arena_alloc_array(p->arena, ScParam, count);
            memcpy(d->func.params, params, count * sizeof(ScParam));
        }
        free(params);
        return d;
    }

    /* Global variable declaration */
    if (!sc_reject_misplaced_attrs(p, &attrs, false, true, false, false)) return nullptr;
    ScExpr *init = nullptr;
    if (sc_match(p, SC_TOK_EQ)) {
        init = sc_parse_assign(p);
        if (init == nullptr) return nullptr;
    }
    ScToken semi = sc_peek(p);
    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after global declaration")) return nullptr;

    ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
    d->kind = SC_DECL_GLOBAL;
    d->name = name;
    d->span = sc_span_merge(start, semi.span);
    d->global.type = ret_or_var_ty;
    d->global.init = init;
    d->global.is_const = ret_or_var_ty->is_const;
    d->global.is_static = is_static;
    d->global.is_atomic = is_atomic;
    d->global.is_thread_local = is_thread_local;
    d->global.guarded_by = attrs.guarded_by;
    return d;
}

/* SC0240: the compiler declares hidden names of its own (`_sc_new`, `_sc_old`,
 * drop glue, the runtime header's macro locals) beside the user's, so a user
 * name in that prefix could be shadowed by one or shadow it. The check runs on
 * the preprocessed tokens and reports each name once, at its first appearance.
 * Reject the retired __unsafe keyword here as well, including macro expansions. */
static void sc_check_source_tokens(ScInterner *intern, ScDiagEngine *diag, const ScTokenVec *tokens) {
    ScSymId *seen = nullptr;
    size_t seen_count = 0;
    for (size_t i = 0; i < tokens->len; ++i) {
        const ScToken *t = &tokens->data[i];
        if (t->kind == SC_TOK_KW_UNSAFE) {
            sc_diag_error(diag, "SC0241", t->span, "__unsafe is disabled; use checked operations");
            sc_diag_suggest_edit(diag, t->span, "Remove the retired __unsafe keyword", "");
            continue;
        }
        if (t->kind != SC_TOK_IDENT) continue;
        const char *name = sc_intern_str(intern, t->sym);
        if (strncmp(name, "_sc_", 4) != 0) continue;
        bool reported = false;
        for (size_t k = 0; k < seen_count && !reported; ++k) reported = seen[k] == t->sym;
        if (reported) continue;
        ScSymId *grown = realloc(seen, (seen_count + 1) * sizeof(*seen));
        if (grown == nullptr) abort();
        seen = grown;
        seen[seen_count++] = t->sym;
        char msg[256];
        snprintf(msg, sizeof msg, "`%s` is in the `_sc_` prefix the compiler reserves for its hidden names; rename it",
                 name);
        sc_diag_error(diag, "SC0240", t->span, msg);
    }
    free(seen);
}

bool sc_parse(ScArena *arena,
              ScInterner *intern,
              ScDiagEngine *diag,
              const ScTokenVec *tokens,
              ScTranslationUnit *out_tu) {
    out_tu->decls = nullptr;
    out_tu->decl_count = 0;
    const bool valid = tokens != nullptr && tokens->data != nullptr && tokens->len > 0 &&
                       parse_stream_valid(true, tokens->len, (enum ParseTokKind)tokens->data[tokens->len - 1].kind);
    if (!valid) {
        sc_diag_error(diag, "SC0110", (ScSpan){},
                      "malformed token stream: missing end-of-file sentinel");
        return false;
    }

    sc_check_source_tokens(intern, diag, tokens);
    if (sc_diag_has_errors(diag)) return false;

    ScParser p = {
        .arena = arena,
        .intern = intern,
        .diag = diag,
        .toks = tokens->data,
        .len = tokens->len,
        .pos = 0,
        .ptoks = sc_build_parse_toks(intern, tokens->data, tokens->len),
    };
    sc_pools_init(&p.pools);

    ScDecl **decls = nullptr;
    size_t count = 0;
    size_t cap = 0;
    bool ok = true;

    while (sc_peek(&p).kind != SC_TOK_EOF) {
        size_t start = p.pos;
        ScDecl *d = sc_parse_top_decl(&p);
        if (d == nullptr || diag->recursion_limit_exceeded || p.pos <= start) {
            if (d != nullptr && !diag->recursion_limit_exceeded && p.pos <= start) {
                sc_diag_error(diag, "SC0110", sc_peek(&p).span, "parser failed to advance token cursor");
            }
            ok = false;
            break;
        }
        if (d->kind == SC_DECL_STRUCT || d->kind == SC_DECL_ENUM) {
            size_t length = p.pos - start;
            ScToken *definition = sc_arena_alloc_array(arena, ScToken, length);
            memcpy(definition, p.toks + start, length * sizeof(*definition));
            d->tag_tokens = definition;
            d->tag_token_count = length;
            d->tag_input = p.toks[p.len - 1].span.file_id;
        }
        if (count >= cap) {
            void *buf = decls;
            sc_parser_grow(&buf, &cap, sizeof(ScDecl *), 16);
            decls = buf;
        }
        decls[count++] = d;
    }

    if (ok && !sc_diag_has_errors(diag)) {
        if (p.local_tag_count > SIZE_MAX - count) abort();
        out_tu->decl_count = count + p.local_tag_count;
        if (out_tu->decl_count > 0) {
            out_tu->decls = sc_arena_alloc_array(arena, ScDecl *, out_tu->decl_count);
            size_t index = p.local_tag_count;
            for (const ScLocalTag *tag = p.all_local_tags; tag != nullptr; tag = tag->all) {
                out_tu->decls[--index] = tag->decl;
            }
            if (count > 0) memcpy(out_tu->decls + p.local_tag_count, decls, count * sizeof(ScDecl *));
        }
    }

    free(decls);
    free(p.typedefs);
    free(p.ptoks);
    sc_pools_destroy(&p.pools);
    return ok && !sc_diag_has_errors(diag);
}

/*
 * The C API of parse.h over the Safe C23 parser core in parse.sc (Stage 15c).
 * This host owns token pre-classification, whole-TU flat pool grow-and-retry
 * over `parse_translation_unit`, non-recursive O(1)-stack AST materialization
 * and local-tag hoisting, ScArena allocation, ScInterner interning,
 * ScDiagEngine reporting, the GD17-proved `sc_check_source_tokens` guard, and
 * white-box hooks for tests/parse_wf_test.c.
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

#define SAME_STMT(name) static_assert((int)PARSE_STMT_##name == (int)SC_STMT_##name)
SAME_STMT(BLOCK);
SAME_STMT(VAR);
SAME_STMT(EXPR);
SAME_STMT(IF);
SAME_STMT(WHILE);
SAME_STMT(DO_WHILE);
SAME_STMT(FOR);
SAME_STMT(RETURN);
SAME_STMT(BREAK);
SAME_STMT(CONTINUE);
SAME_STMT(GOTO);
SAME_STMT(LABEL);
SAME_STMT(SWITCH);
SAME_STMT(DEFER);
SAME_STMT(ARENA);
SAME_STMT(ARENA_RESET);
SAME_STMT(ARENA_FREE);
SAME_STMT(STATIC_ASSERT);
#undef SAME_STMT

#define SAME_DECL(name) static_assert((int)PARSE_DECL_##name == (int)SC_DECL_##name)
SAME_DECL(FUNC);
SAME_DECL(STRUCT);
SAME_DECL(ENUM);
SAME_DECL(TYPEDEF);
SAME_DECL(GLOBAL);
SAME_DECL(STATIC_ASSERT);
#undef SAME_DECL

static_assert(sizeof(enum ParseTokKind) == sizeof(ScTokKind));
static_assert(sizeof(enum ParsePrimKind) == sizeof(ScPrimKind));
static_assert(sizeof(enum ParseAstTypeKind) == sizeof(ScAstTypeKind));
static_assert(sizeof(enum ParseExprKind) == sizeof(ScExprKind));
static_assert(sizeof(enum ParseStmtKind) == sizeof(ScStmtKind));
static_assert(sizeof(enum ParseDeclKind) == sizeof(ScDeclKind));
static_assert(sizeof(struct ParseSpan) == sizeof(ScSpan));
static_assert(offsetof(struct ParseSpan, file_id) == offsetof(ScSpan, file_id));
static_assert(offsetof(struct ParseSpan, offset) == offsetof(ScSpan, offset));
static_assert(offsetof(struct ParseSpan, len) == offsetof(ScSpan, len));
static_assert(offsetof(struct ParseSpan, macro_origin) == offsetof(ScSpan, macro_origin));
static_assert(sizeof(struct ParseStmtNode) > 0 && alignof(struct ParseStmtNode) >= alignof(uint32_t));
static_assert(sizeof(struct ParseDeclNode) > 0 && alignof(struct ParseDeclNode) >= alignof(size_t));
static_assert(sizeof(struct ParseFieldDecl) > 0 && alignof(struct ParseFieldDecl) >= alignof(uint32_t));
static_assert(sizeof(struct ParseEnumVariant) > 0 && alignof(struct ParseEnumVariant) >= alignof(int64_t));
static_assert(sizeof(struct ParseSwitchCase) > 0 && alignof(struct ParseSwitchCase) >= alignof(uint32_t));
static_assert(sizeof(ScSymId) == sizeof(uint32_t));
static_assert(sizeof(ScFileId) == sizeof(uint32_t));
static_assert(SC_MAX_FUNC_LOCKS == 8);
static_assert(sizeof(((struct ParseDeclNode *)nullptr)->requires_locks) == sizeof(uint32_t) * SC_MAX_FUNC_LOCKS);

/* Test-only hooks for forced tiny initial pool capacity stress testing
 * (mode 0 = proportional default, mode 1 = initial cap 0, mode 2 = initial cap 1). */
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

typedef struct ScParsePoolState {
    struct ParseTypeNode *types;
    size_t types_cap;
    struct ParseExprNode *exprs;
    size_t exprs_cap;
    struct ParseStmtNode *stmts;
    size_t stmts_cap;
    struct ParseDeclNode *decls;
    size_t decls_cap;
    uint32_t *type_ids;
    size_t type_ids_cap;
    uint32_t *expr_ids;
    size_t expr_ids_cap;
    uint32_t *stmt_ids;
    size_t stmt_ids_cap;
    uint32_t *decl_ids;
    size_t decl_ids_cap;
    struct ParseParamNode *params;
    size_t params_cap;
    struct ParseInitItemNode *init_items;
    size_t init_items_cap;
    struct ParseGenericAssocNode *generic_assocs;
    size_t generic_assocs_cap;
    struct ParseFieldDecl *fields;
    size_t fields_cap;
    struct ParseEnumVariant *enum_variants;
    size_t enum_variants_cap;
    struct ParseSwitchCase *switch_cases;
    size_t switch_cases_cap;
    uint32_t *lifetimes;
    size_t lifetimes_cap;
    uint32_t *msg_parts;
    size_t msg_parts_cap;
    uint32_t *scratch_ids;
    size_t scratch_ids_cap;
    uint32_t *typedefs;
    size_t typedefs_cap;
    struct ParseLocalTag *local_tags;
    size_t local_tags_cap;

    /* Flat O(1)-stack materialization lookup tables. */
    ScAstType **m_types;
    ScExpr **m_exprs;
    ScStmt **m_stmts;
    ScDecl **m_decls;
    ScDecl **m_local_tags;
} ScParsePoolState;

/* White-box cursor struct kept compatible with tests/parse_wf_test.c. */
typedef struct ScParser {
    ScArena *arena;
    ScInterner *intern;
    ScDiagEngine *diag;
    const ScToken *toks;
    size_t len;
    size_t pos;
    size_t half_closed; /* 1 + the position of a `]]` whose first `]` is already used, or 0. */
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

/* White-box cursor hooks used directly by tests/parse_wf_test.c. */
[[maybe_unused]] static ScToken sc_peek(const ScParser *p) {
    if (p->len == 0 || p->toks == nullptr) {
        return (ScToken){ .kind = SC_TOK_EOF };
    }
    return p->toks[parse_peek_idx(p->len, p->pos)];
}

[[maybe_unused]] static ScToken sc_peek_at(const ScParser *p, size_t offset) {
    if (p->len == 0 || p->toks == nullptr) {
        return (ScToken){ .kind = SC_TOK_EOF };
    }
    return p->toks[parse_peek_at_idx(p->len, p->pos, offset)];
}

[[maybe_unused]] static ScToken sc_advance(ScParser *p) {
    ScToken t = sc_peek(p);
    p->pos = parse_advance_idx(p->len, p->pos);
    return t;
}

[[maybe_unused]] static bool sc_expect(ScParser *p, ScTokKind kind, const char *msg) {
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

static size_t sc_pool_prop(size_t tok_len, size_t div, size_t floor_cap) {
    size_t est = tok_len / div;
    return est > floor_cap ? est : floor_cap;
}

static void sc_pool_ensure_cap(void **buf, size_t *cap, size_t elem_size, size_t need, size_t default_init) {
    size_t init = g_parse_pool_cap_mode != 0 ? 1 : default_init;
    while (*cap < need) {
        sc_parser_grow(buf, cap, elem_size, init);
    }
}

static void sc_pools_init(ScParsePoolState *ps, size_t tok_len) {
    *ps = (ScParsePoolState){};
    if (g_parse_pool_cap_mode == 1) {
        /* Forced initial capacity 0: every pool starts empty and grows on demand. */
        return;
    }
    if (g_parse_pool_cap_mode == 2) {
        /* Forced initial capacity 1: every pool starts at 1 element. */
        sc_pool_ensure_cap((void **)&ps->types, &ps->types_cap, sizeof(*ps->types), 1, 1);
        sc_pool_ensure_cap((void **)&ps->exprs, &ps->exprs_cap, sizeof(*ps->exprs), 1, 1);
        sc_pool_ensure_cap((void **)&ps->stmts, &ps->stmts_cap, sizeof(*ps->stmts), 1, 1);
        sc_pool_ensure_cap((void **)&ps->decls, &ps->decls_cap, sizeof(*ps->decls), 1, 1);
        sc_pool_ensure_cap((void **)&ps->type_ids, &ps->type_ids_cap, sizeof(*ps->type_ids), 1, 1);
        sc_pool_ensure_cap((void **)&ps->expr_ids, &ps->expr_ids_cap, sizeof(*ps->expr_ids), 1, 1);
        sc_pool_ensure_cap((void **)&ps->stmt_ids, &ps->stmt_ids_cap, sizeof(*ps->stmt_ids), 1, 1);
        sc_pool_ensure_cap((void **)&ps->decl_ids, &ps->decl_ids_cap, sizeof(*ps->decl_ids), 1, 1);
        sc_pool_ensure_cap((void **)&ps->params, &ps->params_cap, sizeof(*ps->params), 1, 1);
        sc_pool_ensure_cap((void **)&ps->init_items, &ps->init_items_cap, sizeof(*ps->init_items), 1, 1);
        sc_pool_ensure_cap((void **)&ps->generic_assocs, &ps->generic_assocs_cap, sizeof(*ps->generic_assocs), 1, 1);
        sc_pool_ensure_cap((void **)&ps->fields, &ps->fields_cap, sizeof(*ps->fields), 1, 1);
        sc_pool_ensure_cap((void **)&ps->enum_variants, &ps->enum_variants_cap, sizeof(*ps->enum_variants), 1, 1);
        sc_pool_ensure_cap((void **)&ps->switch_cases, &ps->switch_cases_cap, sizeof(*ps->switch_cases), 1, 1);
        sc_pool_ensure_cap((void **)&ps->lifetimes, &ps->lifetimes_cap, sizeof(*ps->lifetimes), 1, 1);
        sc_pool_ensure_cap((void **)&ps->msg_parts, &ps->msg_parts_cap, sizeof(*ps->msg_parts), 1, 1);
        sc_pool_ensure_cap((void **)&ps->scratch_ids, &ps->scratch_ids_cap, sizeof(*ps->scratch_ids), 1, 1);
        sc_pool_ensure_cap((void **)&ps->typedefs, &ps->typedefs_cap, sizeof(*ps->typedefs), 1, 1);
        sc_pool_ensure_cap((void **)&ps->local_tags, &ps->local_tags_cap, sizeof(*ps->local_tags), 1, 1);
        return;
    }

    size_t c_ty = sc_pool_prop(tok_len, 4, 32);
    size_t c_ex = sc_pool_prop(tok_len, 2, 64);
    size_t c_st = sc_pool_prop(tok_len, 4, 32);
    size_t c_dc = sc_pool_prop(tok_len, 16, 16);
    size_t c_ti = sc_pool_prop(tok_len, 16, 16);
    size_t c_ei = sc_pool_prop(tok_len, 8, 32);
    size_t c_si = sc_pool_prop(tok_len, 4, 32);
    size_t c_di = sc_pool_prop(tok_len, 16, 16);
    size_t c_pa = sc_pool_prop(tok_len, 16, 16);
    size_t c_in = sc_pool_prop(tok_len, 16, 16);
    size_t c_ge = sc_pool_prop(tok_len, 64, 8);
    size_t c_fi = sc_pool_prop(tok_len, 16, 16);
    size_t c_ev = sc_pool_prop(tok_len, 16, 16);
    size_t c_sw = sc_pool_prop(tok_len, 32, 8);
    size_t c_lt = sc_pool_prop(tok_len, 64, 16);
    size_t c_mp = sc_pool_prop(tok_len, 64, 8);
    size_t c_sc = sc_pool_prop(tok_len, 8, 32);
    size_t c_td = sc_pool_prop(tok_len, 32, 16);
    size_t c_tg = sc_pool_prop(tok_len, 64, 8);

    sc_pool_ensure_cap((void **)&ps->types, &ps->types_cap, sizeof(*ps->types), c_ty, c_ty);
    sc_pool_ensure_cap((void **)&ps->exprs, &ps->exprs_cap, sizeof(*ps->exprs), c_ex, c_ex);
    sc_pool_ensure_cap((void **)&ps->stmts, &ps->stmts_cap, sizeof(*ps->stmts), c_st, c_st);
    sc_pool_ensure_cap((void **)&ps->decls, &ps->decls_cap, sizeof(*ps->decls), c_dc, c_dc);
    sc_pool_ensure_cap((void **)&ps->type_ids, &ps->type_ids_cap, sizeof(*ps->type_ids), c_ti, c_ti);
    sc_pool_ensure_cap((void **)&ps->expr_ids, &ps->expr_ids_cap, sizeof(*ps->expr_ids), c_ei, c_ei);
    sc_pool_ensure_cap((void **)&ps->stmt_ids, &ps->stmt_ids_cap, sizeof(*ps->stmt_ids), c_si, c_si);
    sc_pool_ensure_cap((void **)&ps->decl_ids, &ps->decl_ids_cap, sizeof(*ps->decl_ids), c_di, c_di);
    sc_pool_ensure_cap((void **)&ps->params, &ps->params_cap, sizeof(*ps->params), c_pa, c_pa);
    sc_pool_ensure_cap((void **)&ps->init_items, &ps->init_items_cap, sizeof(*ps->init_items), c_in, c_in);
    sc_pool_ensure_cap((void **)&ps->generic_assocs, &ps->generic_assocs_cap, sizeof(*ps->generic_assocs), c_ge, c_ge);
    sc_pool_ensure_cap((void **)&ps->fields, &ps->fields_cap, sizeof(*ps->fields), c_fi, c_fi);
    sc_pool_ensure_cap((void **)&ps->enum_variants, &ps->enum_variants_cap, sizeof(*ps->enum_variants), c_ev, c_ev);
    sc_pool_ensure_cap((void **)&ps->switch_cases, &ps->switch_cases_cap, sizeof(*ps->switch_cases), c_sw, c_sw);
    sc_pool_ensure_cap((void **)&ps->lifetimes, &ps->lifetimes_cap, sizeof(*ps->lifetimes), c_lt, c_lt);
    sc_pool_ensure_cap((void **)&ps->msg_parts, &ps->msg_parts_cap, sizeof(*ps->msg_parts), c_mp, c_mp);
    sc_pool_ensure_cap((void **)&ps->scratch_ids, &ps->scratch_ids_cap, sizeof(*ps->scratch_ids), c_sc, c_sc);
    sc_pool_ensure_cap((void **)&ps->typedefs, &ps->typedefs_cap, sizeof(*ps->typedefs), c_td, c_td);
    sc_pool_ensure_cap((void **)&ps->local_tags, &ps->local_tags_cap, sizeof(*ps->local_tags), c_tg, c_tg);
}

static void sc_pools_destroy(ScParsePoolState *ps) {
    free(ps->types);
    free(ps->exprs);
    free(ps->stmts);
    free(ps->decls);
    free(ps->type_ids);
    free(ps->expr_ids);
    free(ps->stmt_ids);
    free(ps->decl_ids);
    free(ps->params);
    free(ps->init_items);
    free(ps->generic_assocs);
    free(ps->fields);
    free(ps->enum_variants);
    free(ps->switch_cases);
    free(ps->lifetimes);
    free(ps->msg_parts);
    free(ps->scratch_ids);
    free(ps->typedefs);
    free(ps->local_tags);
    free(ps->m_types);
    free(ps->m_exprs);
    free(ps->m_stmts);
    free(ps->m_decls);
    free(ps->m_local_tags);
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
        case PARSE_POOL_STMTS:
            sc_pool_ensure_cap((void **)&ps->stmts, &ps->stmts_cap, sizeof(*ps->stmts), need, 32);
            return;
        case PARSE_POOL_DECLS:
            sc_pool_ensure_cap((void **)&ps->decls, &ps->decls_cap, sizeof(*ps->decls), need, 16);
            return;
        case PARSE_POOL_TYPE_IDS:
            sc_pool_ensure_cap((void **)&ps->type_ids, &ps->type_ids_cap, sizeof(*ps->type_ids), need, 16);
            return;
        case PARSE_POOL_EXPR_IDS:
            sc_pool_ensure_cap((void **)&ps->expr_ids, &ps->expr_ids_cap, sizeof(*ps->expr_ids), need, 32);
            return;
        case PARSE_POOL_STMT_IDS:
            sc_pool_ensure_cap((void **)&ps->stmt_ids, &ps->stmt_ids_cap, sizeof(*ps->stmt_ids), need, 32);
            return;
        case PARSE_POOL_DECL_IDS:
            sc_pool_ensure_cap((void **)&ps->decl_ids, &ps->decl_ids_cap, sizeof(*ps->decl_ids), need, 16);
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
        case PARSE_POOL_FIELDS:
            sc_pool_ensure_cap((void **)&ps->fields, &ps->fields_cap, sizeof(*ps->fields), need, 16);
            return;
        case PARSE_POOL_ENUM_VARIANTS:
            sc_pool_ensure_cap((void **)&ps->enum_variants, &ps->enum_variants_cap, sizeof(*ps->enum_variants), need, 16);
            return;
        case PARSE_POOL_SWITCH_CASES:
            sc_pool_ensure_cap((void **)&ps->switch_cases, &ps->switch_cases_cap, sizeof(*ps->switch_cases), need, 8);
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
        case PARSE_POOL_TYPEDEFS:
            sc_pool_ensure_cap((void **)&ps->typedefs, &ps->typedefs_cap, sizeof(*ps->typedefs), need, 16);
            return;
        case PARSE_POOL_LOCAL_TAGS:
            sc_pool_ensure_cap((void **)&ps->local_tags, &ps->local_tags_cap, sizeof(*ps->local_tags), need, 8);
            return;
        case PARSE_POOL_NONE:
            abort();
    }
    abort();
}

static struct ParsePools sc_make_pools_view(const ScParsePoolState *ps,
                                            const struct ParseTok *ptoks, size_t tok_len) {
    return (struct ParsePools){
        .toks = { .ptr = ptoks, .len = tok_len },
        .types = { .ptr = ps->types, .len = ps->types_cap },
        .exprs = { .ptr = ps->exprs, .len = ps->exprs_cap },
        .stmts = { .ptr = ps->stmts, .len = ps->stmts_cap },
        .decls = { .ptr = ps->decls, .len = ps->decls_cap },
        .type_ids = { .ptr = ps->type_ids, .len = ps->type_ids_cap },
        .expr_ids = { .ptr = ps->expr_ids, .len = ps->expr_ids_cap },
        .stmt_ids = { .ptr = ps->stmt_ids, .len = ps->stmt_ids_cap },
        .decl_ids = { .ptr = ps->decl_ids, .len = ps->decl_ids_cap },
        .params = { .ptr = ps->params, .len = ps->params_cap },
        .init_items = { .ptr = ps->init_items, .len = ps->init_items_cap },
        .generic_assocs = { .ptr = ps->generic_assocs, .len = ps->generic_assocs_cap },
        .fields = { .ptr = ps->fields, .len = ps->fields_cap },
        .enum_variants = { .ptr = ps->enum_variants, .len = ps->enum_variants_cap },
        .switch_cases = { .ptr = ps->switch_cases, .len = ps->switch_cases_cap },
        .lifetimes = { .ptr = ps->lifetimes, .len = ps->lifetimes_cap },
        .msg_parts = { .ptr = ps->msg_parts, .len = ps->msg_parts_cap },
        .scratch_ids = { .ptr = ps->scratch_ids, .len = ps->scratch_ids_cap },
        .typedefs = { .ptr = ps->typedefs, .len = ps->typedefs_cap },
        .local_tags = { .ptr = ps->local_tags, .len = ps->local_tags_cap },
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
        case PARSE_ERR_VAR_NAME:
            code = "SC0116";
            msg = "expected variable name";
            break;
        case PARSE_ERR_VAR_SEMI:
            msg = "expected ';' after variable declaration";
            break;
        case PARSE_ERR_LOCAL_TAG_CONFLICT:
            code = "SC0227";
            msg = "forward declaration conflicts with the kind of this tag";
            break;
        case PARSE_ERR_SA_LPAREN:
            msg = "expected '(' after static_assert";
            break;
        case PARSE_ERR_SA_MSG_STRING:
            msg = "expected a string after ',' in static_assert";
            break;
        case PARSE_ERR_SA_RPAREN:
            msg = "expected ')' after static_assert";
            break;
        case PARSE_ERR_SA_SEMI:
            msg = "expected ';' after static_assert";
            break;
        case PARSE_ERR_ARENA_NAME:
            code = "SC0123";
            msg = "expected arena region name after 'arena'";
            break;
        case PARSE_ERR_ARENA_OP_SEMI:
            msg = "expected ';' after arena operation";
            break;
        case PARSE_ERR_SWITCH_LPAREN:
            msg = "expected '(' after 'switch'";
            break;
        case PARSE_ERR_SWITCH_RPAREN:
            msg = "expected ')' after switch condition";
            break;
        case PARSE_ERR_SWITCH_LBRACE:
            msg = "expected '{' in switch";
            break;
        case PARSE_ERR_CASE_COLON:
            msg = "expected ':' after case label";
            break;
        case PARSE_ERR_DEFAULT_COLON:
            msg = "expected ':' after default";
            break;
        case PARSE_ERR_SWITCH_LABEL:
            code = "SC0125";
            msg = "expected 'case' or 'default' in structured switch";
            break;
        case PARSE_ERR_FALLTHROUGH_SEMI:
            msg = "expected ';' after [[fallthrough]]";
            break;
        case PARSE_ERR_FALLTHROUGH_PLACE:
            code = "SC0124";
            msg = "[[fallthrough]] must precede the next switch label";
            break;
        case PARSE_ERR_SWITCH_RBRACE:
            msg = "expected '}' after switch";
            break;
        case PARSE_ERR_IF_LPAREN:
            msg = "expected '(' after 'if'";
            break;
        case PARSE_ERR_IF_RPAREN:
            msg = "expected ')' after if condition";
            break;
        case PARSE_ERR_DO_WHILE_KW:
            msg = "expected 'while' after 'do' body";
            break;
        case PARSE_ERR_WHILE_LPAREN:
            msg = "expected '(' after 'while'";
            break;
        case PARSE_ERR_DO_WHILE_RPAREN:
            msg = "expected ')' after do-while condition";
            break;
        case PARSE_ERR_DO_WHILE_SEMI:
            msg = "expected ';' after do-while statement";
            break;
        case PARSE_ERR_WHILE_RPAREN:
            msg = "expected ')' after while condition";
            break;
        case PARSE_ERR_FOR_LPAREN:
            msg = "expected '(' after 'for'";
            break;
        case PARSE_ERR_FOR_INIT_SEMI:
            msg = "expected ';' after for init";
            break;
        case PARSE_ERR_FOR_COND_SEMI:
            msg = "expected ';' after for condition";
            break;
        case PARSE_ERR_FOR_RPAREN:
            msg = "expected ')' after for header";
            break;
        case PARSE_ERR_RETURN_SEMI:
            msg = "expected ';' after return";
            break;
        case PARSE_ERR_BREAK_SEMI:
            msg = "expected ';' after break";
            break;
        case PARSE_ERR_CONTINUE_SEMI:
            msg = "expected ';' after continue";
            break;
        case PARSE_ERR_GOTO_LABEL:
            code = "SC0117";
            msg = "expected label name after goto";
            break;
        case PARSE_ERR_GOTO_SEMI:
            msg = "expected ';' after goto";
            break;
        case PARSE_ERR_EXPR_SEMI:
            msg = "expected ';' after expression";
            break;
        case PARSE_ERR_RECORD_NAME:
            code = "SC0118";
            msg = "expected struct/union name";
            break;
        case PARSE_ERR_RECORD_FWD_ATTRS:
            code = "SC0118";
            msg = "record layout, ownership and lifetimes belong on the definition";
            break;
        case PARSE_ERR_RECORD_LBRACE:
            msg = "expected '{' in struct/union definition";
            break;
        case PARSE_ERR_UNION_VARIANT_SEMI:
            msg = "expected ';' after union variant";
            break;
        case PARSE_ERR_UNION_RBRACE:
            msg = "expected '}' after union";
            break;
        case PARSE_ERR_UNION_SEMI:
            msg = "expected ';' after union";
            break;
        case PARSE_ERR_FIELD_NAME:
            code = "SC0119";
            msg = "expected field name";
            break;
        case PARSE_ERR_STRUCT_FIELD_SEMI:
            msg = "expected ';' after struct field";
            break;
        case PARSE_ERR_STRUCT_SEMI:
            msg = "expected ';' after struct definition";
            break;
        case PARSE_ERR_ENUM_INT_LIT:
            code = "SC0128";
            msg = "expected integer literal for enum value";
            break;
        case PARSE_ERR_ENUM_RANGE:
            code = "SC0128";
            msg = "enum value out of signed 64-bit range";
            break;
        case PARSE_ERR_ENUM_DIFF_RANGE:
            code = "SC0128";
            msg = "enum value needs a signed difference in the range of its type";
            break;
        case PARSE_ERR_ENUM_RPAREN:
            msg = "expected ')' after enum value";
            break;
        case PARSE_ERR_ENUM_NAME:
            code = "SC0126";
            msg = "expected enum name";
            break;
        case PARSE_ERR_ENUM_LBRACE:
            msg = "expected '{' in enum definition";
            break;
        case PARSE_ERR_ENUM_VARIANT_NAME:
            code = "SC0127";
            msg = "expected enum enumerator name";
            break;
        case PARSE_ERR_ENUM_IMPLICIT_OVERFLOW:
            code = "SC0128";
            msg = "implicit enum value overflows signed 64-bit range";
            break;
        case PARSE_ERR_ENUM_RBRACE:
            msg = "expected '}' after enum";
            break;
        case PARSE_ERR_ENUM_SEMI:
            msg = "expected ';' after enum";
            break;
        case PARSE_ERR_TYPEDEF_FIELD_SEMI:
            msg = "expected ';' after field";
            break;
        case PARSE_ERR_TYPEDEF_NAME:
            code = "SC0120";
            msg = "expected typedef name";
            break;
        case PARSE_ERR_TYPEDEF_SEMI:
            msg = "expected ';' after typedef";
            break;
        case PARSE_ERR_DECL_NAME:
            code = "SC0121";
            msg = "expected declaration name";
            break;
        case PARSE_ERR_FUNC_ATOMIC_TL:
            msg = "_Atomic and thread_local are not valid on function declarations";
            break;
        case PARSE_ERR_FUNC_PARAMS_RPAREN:
            msg = "expected ')' after parameter list";
            break;
        case PARSE_ERR_FUNC_SIG_END:
            msg = "expected ';' or '{' after function signature";
            break;
        case PARSE_ERR_FILC_EXTERN_STATIC:
            msg = "[[sc::filc_extern]] function declaration cannot be static";
            break;
        case PARSE_ERR_GLOBAL_SEMI:
            msg = "expected ';' after global declaration";
            break;
        case PARSE_ERR_NO_PROGRESS:
            msg = "parser failed to advance token cursor";
            break;
    }
    if (msg != nullptr) {
        sc_diag_error(diag, code, span, msg);
    }
}

static bool sc_handle_parse_status(ScDiagEngine *diag, const struct ParseResult *res,
                                   const char *msg_override) {
    if (res->final_depth != diag->recursion_depth) abort();
    switch (res->status) {
        case PARSE_OK:
            return true;
        case PARSE_RECURSION_LIMIT:
            sc_diag_recursion_limit(diag, sc_span_from_parse(res->err_span));
            return false;
        case PARSE_RECURSION_SUPPRESSED:
            return false;
        case PARSE_ERROR:
            sc_report_parse_err(diag, res->err_kind, sc_span_from_parse(res->err_span), msg_override);
            return false;
        case PARSE_GROW:
            abort();
    }
    abort();
}

static ScSymId sc_parse_intern_msg_parts(ScInterner *intern, const uint32_t *parts,
                                   uint32_t parts_used, uint32_t start, uint32_t count) {
    if (count == 0) return SC_SYM_NONE;
    if (start > parts_used || count > parts_used - start) abort();
    if (count == 1) return parts[start];

    size_t total_len = 0;
    for (uint32_t i = 0; i < count; ++i) {
        size_t part_len = sc_intern_len(intern, parts[start + i]);
        if (part_len > SIZE_MAX - total_len) abort();
        total_len += part_len;
    }
    char *text = malloc(total_len + 1);
    if (text == nullptr) abort();
    size_t off = 0;
    for (uint32_t i = 0; i < count; ++i) {
        size_t part_len = sc_intern_len(intern, parts[start + i]);
        memcpy(text + off, sc_intern_str(intern, parts[start + i]), part_len);
        off += part_len;
    }
    text[total_len] = '\0';
    ScSymId out = sc_intern_n(intern, text, total_len);
    free(text);
    return out;
}

/* White-box hook kept for tests/parse_wf_test.c (constructs ScParser directly). */
[[maybe_unused]] static bool sc_parse_message(ScParser *p, ScSymId *out, const char *expected) {
    struct ParseTok *temp_ptoks = nullptr;
    if (p->len > 0 && p->toks != nullptr) {
        temp_ptoks = sc_build_parse_toks(p->intern, p->toks, p->len);
    }

    uint32_t *temp_parts = nullptr;
    size_t temp_parts_cap = 0;
    struct ParseResult res = {};
    while (true) {
        struct ParsePools pools = {
            .toks = { .ptr = temp_ptoks, .len = p->len },
            .msg_parts = { .ptr = temp_parts, .len = temp_parts_cap },
        };
        struct ParseInput in = {
            .pos = p->pos,
            .half_closed = p->half_closed,
            .recursion_depth = p->diag->recursion_depth,
            .recursion_limit = p->diag->recursion_limit,
            .preset_exceeded = p->diag->recursion_limit_exceeded,
        };
        res = parse_message_parts(&pools, in);
        if (res.status == PARSE_GROW) {
            sc_pool_ensure_cap((void **)&temp_parts, &temp_parts_cap, sizeof(*temp_parts), res.grow_need, 8);
            continue;
        }
        break;
    }

    p->pos = res.end_pos;
    p->half_closed = res.end_half_closed;
    if (!sc_handle_parse_status(p->diag, &res, expected)) {
        free(temp_parts);
        free(temp_ptoks);
        return false;
    }

    *out = sc_parse_intern_msg_parts(p->intern, temp_parts, res.msg_parts_used, 0, res.msg_parts_used);
    free(temp_parts);
    free(temp_ptoks);
    return true;
}

/* ---- Non-recursive, O(1)-stack flat pool materialization ---- */

static void *sc_alloc_lookup(size_t count, size_t elem_size) {
    if (count == 0) return nullptr;
    if (count > SIZE_MAX / elem_size) abort();
    void *ptr = malloc(count * elem_size);
    if (ptr == nullptr) abort();
    return ptr;
}

static void materialize_types(ScArena *arena, const ScParsePoolState *ps, const struct ParseResult *res) {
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
                if (n->is_local_tag) {
                    if (n->local_tag_id >= res->local_tags_used) abort();
                    at->named.name = ps->m_local_tags[n->local_tag_id]->name;
                } else {
                    at->named.name = n->sym;
                }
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
                    at->func_ptr.params = sc_arena_alloc_array(arena, ScAstType *, n->list_count);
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
}

static void materialize_exprs(ScArena *arena, const ScParsePoolState *ps, const struct ParseResult *res) {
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
                    e->call.args = sc_arena_alloc_array(arena, ScExpr *, n->list_count);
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
                    e->init_list.items = sc_arena_alloc_array(arena, ScInitItem, n->list_count);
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
                    e->generic.associations = sc_arena_alloc_array(arena, ScGenericAssociation, n->list_count);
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

static void materialize_stmt(ScArena *arena, ScInterner *intern,
                             const ScParsePoolState *ps, const struct ParseResult *res) {
    for (uint32_t i = 0; i < res->stmts_used; ++i) {
        const struct ParseStmtNode *n = &ps->stmts[i];
        ScStmt *s = ps->m_stmts[i];
        s->kind = (ScStmtKind)n->kind;
        s->span = sc_span_from_parse(n->span);

        switch (n->kind) {
            case PARSE_STMT_BLOCK:
                s->block.count = n->list_count;
                if (n->list_count > 0) {
                    if (n->list_start > res->stmt_ids_used ||
                        n->list_count > res->stmt_ids_used - n->list_start) abort();
                    s->block.stmts = sc_arena_alloc_array(arena, ScStmt *, n->list_count);
                    for (uint32_t k = 0; k < n->list_count; ++k) {
                        uint32_t sid = ps->stmt_ids[n->list_start + k];
                        if (sid >= res->stmts_used) abort();
                        s->block.stmts[k] = ps->m_stmts[sid];
                    }
                }
                break;
            case PARSE_STMT_VAR:
                if (n->type_id >= res->types_used) abort();
                s->var.name = n->sym;
                s->var.type = ps->m_types[n->type_id];
                if (n->expr0 != SC_PARSE_NONE) {
                    if (n->expr0 >= res->exprs_used) abort();
                    s->var.init = ps->m_exprs[n->expr0];
                }
                s->var.is_const = n->flag0;
                s->var.is_static = n->flag1;
                break;
            case PARSE_STMT_EXPR:
                if (n->expr0 >= res->exprs_used) abort();
                s->expr.expr = ps->m_exprs[n->expr0];
                break;
            case PARSE_STMT_IF:
                if (n->expr0 >= res->exprs_used || n->stmt0 >= res->stmts_used) abort();
                s->if_s.cond = ps->m_exprs[n->expr0];
                s->if_s.then_br = ps->m_stmts[n->stmt0];
                if (n->stmt1 != SC_PARSE_NONE) {
                    if (n->stmt1 >= res->stmts_used) abort();
                    s->if_s.else_br = ps->m_stmts[n->stmt1];
                }
                break;
            case PARSE_STMT_WHILE:
            case PARSE_STMT_DO_WHILE:
                if (n->expr0 >= res->exprs_used || n->stmt0 >= res->stmts_used) abort();
                s->while_s.cond = ps->m_exprs[n->expr0];
                s->while_s.body = ps->m_stmts[n->stmt0];
                break;
            case PARSE_STMT_FOR:
                if (n->stmt1 >= res->stmts_used) abort();
                if (n->stmt0 != SC_PARSE_NONE) {
                    if (n->stmt0 >= res->stmts_used) abort();
                    s->for_s.init = ps->m_stmts[n->stmt0];
                }
                if (n->expr0 != SC_PARSE_NONE) {
                    if (n->expr0 >= res->exprs_used) abort();
                    s->for_s.cond = ps->m_exprs[n->expr0];
                }
                if (n->expr1 != SC_PARSE_NONE) {
                    if (n->expr1 >= res->exprs_used) abort();
                    s->for_s.step = ps->m_exprs[n->expr1];
                }
                s->for_s.body = ps->m_stmts[n->stmt1];
                break;
            case PARSE_STMT_RETURN:
                if (n->expr0 != SC_PARSE_NONE) {
                    if (n->expr0 >= res->exprs_used) abort();
                    s->ret.expr = ps->m_exprs[n->expr0];
                }
                break;
            case PARSE_STMT_BREAK:
            case PARSE_STMT_CONTINUE:
                break;
            case PARSE_STMT_GOTO:
                s->goto_s.label = n->sym;
                break;
            case PARSE_STMT_LABEL:
                if (n->stmt0 >= res->stmts_used) abort();
                s->label_s.label = n->sym;
                s->label_s.stmt = ps->m_stmts[n->stmt0];
                break;
            case PARSE_STMT_SWITCH:
                if (n->expr0 >= res->exprs_used) abort();
                s->switch_s.cond = ps->m_exprs[n->expr0];
                s->switch_s.case_count = n->list_count;
                if (n->list_count > 0) {
                    if (n->list_start > res->stmt_ids_used ||
                        n->list_count > res->stmt_ids_used - n->list_start) abort();
                    s->switch_s.cases = sc_arena_alloc_array(arena, ScSwitchCase, n->list_count);
                    for (uint32_t k = 0; k < n->list_count; ++k) {
                        uint32_t cid = ps->stmt_ids[n->list_start + k];
                        if (cid >= res->switch_cases_used) abort();
                        const struct ParseSwitchCase *pc = &ps->switch_cases[cid];
                        ScSwitchCase *sc = &s->switch_s.cases[k];
                        sc->is_default = pc->is_default;
                        sc->fallthrough = pc->fallthrough;
                        sc->span = sc_span_from_parse(pc->span);
                        if (pc->label_expr != SC_PARSE_NONE) {
                            if (pc->label_expr >= res->exprs_used) abort();
                            sc->label = ps->m_exprs[pc->label_expr];
                        }
                        sc->stmt_count = pc->stmt_count;
                        if (pc->stmt_count > 0) {
                            if (pc->stmt_start > res->stmt_ids_used ||
                                pc->stmt_count > res->stmt_ids_used - pc->stmt_start) abort();
                            sc->stmts = sc_arena_alloc_array(arena, ScStmt *, pc->stmt_count);
                            for (uint32_t j = 0; j < pc->stmt_count; ++j) {
                                uint32_t sid = ps->stmt_ids[pc->stmt_start + j];
                                if (sid >= res->stmts_used) abort();
                                sc->stmts[j] = ps->m_stmts[sid];
                            }
                        }
                    }
                }
                break;
            case PARSE_STMT_DEFER:
                if (n->stmt0 >= res->stmts_used) abort();
                s->defer_s.body = ps->m_stmts[n->stmt0];
                break;
            case PARSE_STMT_ARENA:
                if (n->stmt0 >= res->stmts_used) abort();
                s->arena_s.name = n->sym;
                s->arena_s.body = ps->m_stmts[n->stmt0];
                break;
            case PARSE_STMT_ARENA_RESET:
            case PARSE_STMT_ARENA_FREE:
                s->arena_op.name = n->sym;
                break;
            case PARSE_STMT_STATIC_ASSERT:
                if (n->expr0 >= res->exprs_used) abort();
                s->static_assert_s.cond = ps->m_exprs[n->expr0];
                s->static_assert_s.msg = sc_parse_intern_msg_parts(
                    intern, ps->msg_parts, res->msg_parts_used, n->list_start, n->list_count);
                break;
        }
    }
}

static void materialize_decl(ScArena *arena, ScInterner *intern, const ScTokenVec *tokens,
                             ScFileId root_file, const ScParsePoolState *ps, const struct ParseResult *res) {
    for (uint32_t i = 0; i < res->decls_used; ++i) {
        const struct ParseDeclNode *n = &ps->decls[i];
        ScDecl *d = ps->m_decls[i];
        d->kind = (ScDeclKind)n->kind;
        d->name = n->name;
        d->span = sc_span_from_parse(n->span);

        if (n->kind == PARSE_DECL_STRUCT || n->kind == PARSE_DECL_ENUM) {
            if (n->tok_start > tokens->len || n->tok_len > tokens->len - n->tok_start) abort();
            ScToken *definition = sc_arena_alloc_array(arena, ScToken, n->tok_len);
            if (n->tok_len > 0) {
                memcpy(definition, tokens->data + n->tok_start, n->tok_len * sizeof(*definition));
            }
            d->tag_tokens = definition;
            d->tag_token_count = n->tok_len;
            d->tag_input = root_file;
        }

        switch (n->kind) {
            case PARSE_DECL_FUNC:
                if (n->type_id >= res->types_used) abort();
                d->func.ret_type = ps->m_types[n->type_id];
                d->func.param_count = n->list_count;
                if (n->stmt_id != SC_PARSE_NONE) {
                    if (n->stmt_id >= res->stmts_used) abort();
                    d->func.body = ps->m_stmts[n->stmt_id];
                }
                d->func.is_extern = n->flag0;
                d->func.is_filc_extern = n->flag1;
                d->func.is_static = n->flag2;
                d->func.is_variadic = n->flag3;
                if (n->requires_lock_count > SC_MAX_FUNC_LOCKS) abort();
                d->func.requires_lock_count = n->requires_lock_count;
                for (uint8_t li = 0; li < n->requires_lock_count; ++li) {
                    d->func.requires_locks[li] = n->requires_locks[li];
                }
                if (n->list_count > 0) {
                    if (n->list_start > res->type_ids_used ||
                        n->list_count > res->type_ids_used - n->list_start) abort();
                    d->func.params = sc_arena_alloc_array(arena, ScParam, n->list_count);
                    for (uint32_t k = 0; k < n->list_count; ++k) {
                        uint32_t pid = ps->type_ids[n->list_start + k];
                        if (pid >= res->params_used) abort();
                        const struct ParseParamNode *pn = &ps->params[pid];
                        if (pn->type_id >= res->types_used) abort();
                        d->func.params[k] = (ScParam){
                            .name = pn->name,
                            .type = ps->m_types[pn->type_id],
                            .span = sc_span_from_parse(pn->span),
                        };
                    }
                }
                break;
            case PARSE_DECL_STRUCT:
                d->record.is_union = n->flag0;
                d->record.is_forward = n->flag1;
                d->record.is_cell = n->flag2;
                d->record.is_packed = n->flag3;
                d->record.tagged_by = n->sym0;
                d->record.drop_fn = n->sym1;
                d->record.drop_ptr_fn = n->sym2;
                d->record.lifetime_param_count = n->lt_count;
                if (n->lt_count > 0) {
                    if (n->lt_start > res->lifetimes_used ||
                        n->lt_count > res->lifetimes_used - n->lt_start) abort();
                    d->record.lifetime_params = sc_arena_alloc_array(arena, ScSymId, n->lt_count);
                    memcpy(d->record.lifetime_params, ps->lifetimes + n->lt_start,
                           n->lt_count * sizeof(ScSymId));
                }
                d->record.field_count = n->list_count;
                if (n->list_count > 0) {
                    if (n->list_start > res->fields_used ||
                        n->list_count > res->fields_used - n->list_start) abort();
                    d->record.fields = sc_arena_alloc_array(arena, ScFieldDecl, n->list_count);
                    for (uint32_t k = 0; k < n->list_count; ++k) {
                        const struct ParseFieldDecl *pf = &ps->fields[n->list_start + k];
                        if (pf->type_id >= res->types_used) abort();
                        ScExpr *bw = nullptr;
                        if (pf->bit_width_expr != SC_PARSE_NONE) {
                            if (pf->bit_width_expr >= res->exprs_used) abort();
                            bw = ps->m_exprs[pf->bit_width_expr];
                        }
                        d->record.fields[k] = (ScFieldDecl){
                            .name = pf->name,
                            .type = ps->m_types[pf->type_id],
                            .span = sc_span_from_parse(pf->span),
                            .is_union_variant = pf->is_union_variant,
                            .when_variant = pf->when_variant,
                            .counted_by = pf->counted_by,
                            .sized_by = pf->sized_by,
                            .bit_width = bw,
                        };
                    }
                }
                break;
            case PARSE_DECL_ENUM:
                if (n->type_id != SC_PARSE_NONE) {
                    if (n->type_id >= res->types_used) abort();
                    d->enum_d.underlying_type = ps->m_types[n->type_id];
                }
                d->enum_d.variant_count = n->list_count;
                if (n->list_count > 0) {
                    if (n->list_start > res->enum_variants_used ||
                        n->list_count > res->enum_variants_used - n->list_start) abort();
                    d->enum_d.variants = sc_arena_alloc_array(arena, ScEnumVariant, n->list_count);
                    for (uint32_t k = 0; k < n->list_count; ++k) {
                        const struct ParseEnumVariant *pv = &ps->enum_variants[n->list_start + k];
                        d->enum_d.variants[k] = (ScEnumVariant){
                            .name = pv->name,
                            .value = pv->value,
                            .span = sc_span_from_parse(pv->span),
                        };
                    }
                }
                break;
            case PARSE_DECL_TYPEDEF:
                if (n->type_id >= res->types_used) abort();
                d->typedef_d.type = ps->m_types[n->type_id];
                break;
            case PARSE_DECL_GLOBAL:
                if (n->type_id >= res->types_used) abort();
                d->global.type = ps->m_types[n->type_id];
                if (n->expr_id != SC_PARSE_NONE) {
                    if (n->expr_id >= res->exprs_used) abort();
                    d->global.init = ps->m_exprs[n->expr_id];
                }
                d->global.is_const = n->flag0;
                d->global.is_static = n->flag1;
                d->global.is_atomic = n->flag2;
                d->global.is_thread_local = n->flag3;
                d->global.guarded_by = n->sym0;
                break;
            case PARSE_DECL_STATIC_ASSERT:
                if (n->expr_id >= res->exprs_used) abort();
                d->static_assert_d.cond = ps->m_exprs[n->expr_id];
                d->static_assert_d.msg = sc_parse_intern_msg_parts(
                    intern, ps->msg_parts, res->msg_parts_used, n->list_start, n->list_count);
                break;
        }
    }
}

static void sc_materialize_tu(ScArena *arena, ScInterner *intern, const ScTokenVec *tokens,
                              ScParsePoolState *ps, const struct ParseResult *res,
                              ScTranslationUnit *out_tu) {
    const ScFileId root_file = tokens->data[tokens->len - 1].span.file_id;

    ps->m_local_tags = sc_alloc_lookup(res->local_tags_used, sizeof(*ps->m_local_tags));
    ps->m_types = sc_alloc_lookup(res->types_used, sizeof(*ps->m_types));
    ps->m_exprs = sc_alloc_lookup(res->exprs_used, sizeof(*ps->m_exprs));
    ps->m_stmts = sc_alloc_lookup(res->stmts_used, sizeof(*ps->m_stmts));
    ps->m_decls = sc_alloc_lookup(res->decls_used, sizeof(*ps->m_decls));

    /* Pass 1: allocate hoisted local forward tags in exact creation order and
     * all arena AST nodes up front so Pass 2 wires arbitrarily ordered indices. */
    for (uint32_t i = 0; i < res->local_tags_used; ++i) {
        uint8_t unique[80];
        struct ParseFormatResult fmt = parse_format_local_tag(
            root_file, (size_t)i, (sc_slice_uint8_t){ .ptr = unique, .len = sizeof(unique) });
        if (!fmt.ok) abort();
        ScDecl *decl = sc_arena_alloc(arena, ScDecl);
        *decl = (ScDecl){
            .kind = SC_DECL_STRUCT,
            .name = sc_intern_n(intern, (const char *)unique, fmt.len),
            .span = sc_span_from_parse(ps->local_tags[i].span),
            .tag_input = root_file,
            .record = { .is_forward = true, .is_union = ps->local_tags[i].is_union },
        };
        ps->m_local_tags[i] = decl;
    }
    for (uint32_t i = 0; i < res->types_used; ++i) {
        ps->m_types[i] = sc_arena_alloc(arena, ScAstType);
    }
    for (uint32_t i = 0; i < res->exprs_used; ++i) {
        ps->m_exprs[i] = sc_arena_alloc(arena, ScExpr);
    }
    for (uint32_t i = 0; i < res->stmts_used; ++i) {
        ps->m_stmts[i] = sc_arena_alloc(arena, ScStmt);
    }
    for (uint32_t i = 0; i < res->decls_used; ++i) {
        ps->m_decls[i] = sc_arena_alloc(arena, ScDecl);
    }

    /* Pass 2: non-recursive O(1)-stack wiring across all four AST domains. */
    materialize_types(arena, ps, res);
    materialize_exprs(arena, ps, res);
    materialize_stmt(arena, intern, ps, res);
    materialize_decl(arena, intern, tokens, root_file, ps, res);

    /* Pass 3: transactional publication — hoisted local tags first, then top-level decls. */
    if ((size_t)res->local_tags_used > SIZE_MAX - (size_t)res->decl_ids_used) abort();
    const size_t total = (size_t)res->local_tags_used + (size_t)res->decl_ids_used;
    out_tu->decl_count = total;
    if (total > 0) {
        out_tu->decls = sc_arena_alloc_array(arena, ScDecl *, total);
        for (uint32_t i = 0; i < res->local_tags_used; ++i) {
            out_tu->decls[i] = ps->m_local_tags[i];
        }
        for (uint32_t i = 0; i < res->decl_ids_used; ++i) {
            uint32_t did = ps->decl_ids[i];
            if (did >= res->decls_used) abort();
            out_tu->decls[res->local_tags_used + i] = ps->m_decls[did];
        }
    }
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

    if (tokens->data[0].kind == SC_TOK_EOF) {
        return true;
    }

#ifdef __linux__
    if (!diag->recursion_limit_exceeded &&
        (uintptr_t)__builtin_frame_address(0) < diag->recursion_stack_floor) {
        sc_diag_error(diag, "SC0011", tokens->data[0].span,
                      "compiler recursion exhausted the available stack space");
        diag->recursion_limit_exceeded = true;
        return false;
    }
#endif

    struct ParseTok *ptoks = sc_build_parse_toks(intern, tokens->data, tokens->len);
    ScParsePoolState pools = {};
    sc_pools_init(&pools, tokens->len);

    struct ParseResult res = {};
    while (true) {
        struct ParsePools view = sc_make_pools_view(&pools, ptoks, tokens->len);
        struct ParseInput in = {
            .pos = 0,
            .half_closed = 0,
            .recursion_depth = diag->recursion_depth,
            .recursion_limit = diag->recursion_limit,
            .preset_exceeded = diag->recursion_limit_exceeded,
        };
        res = parse_translation_unit(&view, in);
        if (res.status == PARSE_GROW) {
            sc_pools_grow(&pools, res.grow_pool, res.grow_need);
            continue;
        }
        break;
    }

    bool ok = sc_handle_parse_status(diag, &res, nullptr);
    if (ok && !sc_diag_has_errors(diag)) {
        sc_materialize_tu(arena, intern, tokens, &pools, &res, out_tu);
    } else {
        ok = false;
    }

    free(ptoks);
    sc_pools_destroy(&pools);
    return ok && !sc_diag_has_errors(diag);
}

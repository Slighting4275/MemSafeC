/* See selfhost_parse.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_parse.h"
#include "front/parse.h"
#include "front/pp.h"
#include "parse_sc.h"
#include "test_process.h"

#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define sc_parse stage0_parse
#include "front/parse.c"
#undef sc_parse

typedef bool (*ParseRunFn)(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                           const ScTokenVec *tokens, ScTranslationUnit *out_tu);

/* Caller-owned outcome struct initialized strictly in place (never returned by
 * value so ScArena/ScInterner/ScDiagEngine/open_memstream pointers stay valid
 * under both glibc and musl Fil-C). */
typedef struct ParseOutcome {
    bool ok;
    uint32_t error_count;
    uint32_t warning_count;
    bool recursion_limit_exceeded;
    uint32_t recursion_depth;
    char *diag_bytes;
    size_t diag_len;
    ScArena arena;
    ScSourceManager srcmgr;
    ScInterner intern;
    ScTokenVec tokens;
    ScTranslationUnit tu;
} ParseOutcome;

static void parse_outcome_free(ParseOutcome *o) {
    free(o->diag_bytes);
    sc_tokvec_destroy(&o->tokens);
    sc_srcmgr_destroy(&o->srcmgr);
    sc_intern_destroy(&o->intern);
    sc_arena_destroy(&o->arena);
}

typedef struct ParseRunConfig {
    const char *src;
    const ScTokenVec *raw_tokens; /* Optional prebuilt token stream (for malformed stream tests). */
    bool null_tokens;
    uint32_t recursion_limit;
    bool preset_exceeded;
    bool force_stack_floor;
} ParseRunConfig;

static void run_parse(ParseRunFn fn, const ParseRunConfig *cfg, ParseOutcome *o) {
    *o = (ParseOutcome){};
    sc_arena_init(&o->arena, 16384);
    sc_srcmgr_init(&o->srcmgr);
    sc_intern_init(&o->intern, &o->arena, 128);
    sc_tokvec_init(&o->tokens);

    FILE *fp = open_memstream(&o->diag_bytes, &o->diag_len);
    REQUIRE(fp != nullptr);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &o->srcmgr, fp);

    const ScTokenVec *input = nullptr;
    if (cfg->null_tokens) {
        input = nullptr;
    } else if (cfg->raw_tokens != nullptr) {
        for (size_t i = 0; i < cfg->raw_tokens->len; ++i) {
            sc_tokvec_push(&o->tokens, cfg->raw_tokens->data[i]);
        }
        input = &o->tokens;
    } else {
        ScFileId fid = sc_srcmgr_add_buffer(&o->srcmgr, "<parse-qual>", cfg->src, strlen(cfg->src));
        REQUIRE(fid != SC_FILE_NONE);
        bool pp_ok = sc_preprocess_file(&o->arena, &o->srcmgr, &o->intern, &diag, fid, nullptr, &o->tokens);
        REQUIRE(pp_ok);
        input = &o->tokens;
    }

    if (cfg->recursion_limit != 0) diag.recursion_limit = cfg->recursion_limit;
    if (cfg->preset_exceeded) diag.recursion_limit_exceeded = true;
#ifdef __linux__
    if (cfg->force_stack_floor) diag.recursion_stack_floor = (uintptr_t)__builtin_frame_address(0) + 64;
#endif

    o->tu = (ScTranslationUnit){ .decls = (ScDecl **)0x1, .decl_count = 777 };
    o->ok = fn(&o->arena, &o->intern, &diag, input, &o->tu);
    REQUIRE(fclose(fp) == 0);
    o->error_count = diag.error_count;
    o->warning_count = diag.warning_count;
    o->recursion_limit_exceeded = diag.recursion_limit_exceeded;
    o->recursion_depth = diag.recursion_depth;
}

/* ---- Deep AST structural comparator ---- */

static bool same_span(ScSpan a, ScSpan b) {
    return a.file_id == b.file_id && a.offset == b.offset &&
           a.len == b.len && a.macro_origin == b.macro_origin;
}

static bool same_sym(const ScInterner *ia, ScSymId a, const ScInterner *ib, ScSymId b) {
    if (a == SC_SYM_NONE || b == SC_SYM_NONE) return a == b;
    size_t la = sc_intern_len(ia, a);
    size_t lb = sc_intern_len(ib, b);
    if (la != lb) return false;
    return memcmp(sc_intern_str(ia, a), sc_intern_str(ib, b), la) == 0;
}

static bool same_expr(const ScInterner *ia, const ScExpr *a, const ScInterner *ib, const ScExpr *b);
static bool same_stmt(const ScInterner *ia, const ScStmt *a, const ScInterner *ib, const ScStmt *b);

static bool same_ast_type(const ScInterner *ia, const ScAstType *a, const ScInterner *ib, const ScAstType *b) {
    if (a == nullptr || b == nullptr) return a == b;
    if (a->kind != b->kind || !same_span(a->span, b->span)) return false;
    if (a->is_const != b->is_const || a->is_constexpr != b->is_constexpr ||
        a->is_volatile != b->is_volatile || a->is_restrict != b->is_restrict ||
        a->is_owned != b->is_owned || a->is_nullable != b->is_nullable ||
        a->is_noescape != b->is_noescape || a->is_static_lt != b->is_static_lt) return false;
    if (!same_sym(ia, a->lifetime, ib, b->lifetime)) return false;
    switch (a->kind) {
        case SC_AST_TY_PRIM:
            return a->prim == b->prim;
        case SC_AST_TY_NAMED:
            return same_sym(ia, a->named.name, ib, b->named.name) &&
                   a->named.is_struct_tag == b->named.is_struct_tag &&
                   a->named.is_union_tag == b->named.is_union_tag &&
                   a->named.is_enum_tag == b->named.is_enum_tag;
        case SC_AST_TY_PTR:
            return same_ast_type(ia, a->ptr.inner, ib, b->ptr.inner);
        case SC_AST_TY_ARRAY:
            return same_ast_type(ia, a->array.elem, ib, b->array.elem) &&
                   same_expr(ia, a->array.len_expr, ib, b->array.len_expr);
        case SC_AST_TY_SLICE:
            return same_ast_type(ia, a->slice.elem, ib, b->slice.elem);
        case SC_AST_TY_AUTO:
            return true;
        case SC_AST_TY_TYPEOF:
            return a->typeof_t.unqual == b->typeof_t.unqual &&
                   same_ast_type(ia, a->typeof_t.type, ib, b->typeof_t.type) &&
                   same_expr(ia, a->typeof_t.expr, ib, b->typeof_t.expr);
        case SC_AST_TY_BITINT:
            return a->bitint.bits == b->bitint.bits && a->bitint.is_unsigned == b->bitint.is_unsigned;
        case SC_AST_TY_FUNC_PTR:
            if (!same_ast_type(ia, a->func_ptr.ret, ib, b->func_ptr.ret)) return false;
            if (a->func_ptr.param_count != b->func_ptr.param_count) return false;
            for (size_t i = 0; i < a->func_ptr.param_count; ++i) {
                if (!same_ast_type(ia, a->func_ptr.params[i], ib, b->func_ptr.params[i])) return false;
            }
            return true;
    }
    return false;
}

static bool same_expr(const ScInterner *ia, const ScExpr *a, const ScInterner *ib, const ScExpr *b) {
    if (a == nullptr || b == nullptr) return a == b;
    if (a->kind != b->kind || !same_span(a->span, b->span)) return false;
    switch (a->kind) {
        case SC_EXPR_INT:
            return a->int_lit.val == b->int_lit.val &&
                   a->int_lit.is_unsigned == b->int_lit.is_unsigned &&
                   a->int_lit.long_count == b->int_lit.long_count &&
                   a->int_lit.is_decimal == b->int_lit.is_decimal;
        case SC_EXPR_FLOAT:
            if (a->float_is_f32 != b->float_is_f32) return false;
            if (isnan(a->float_val) != isnan(b->float_val)) return false;
            return isnan(a->float_val) || a->float_val == b->float_val;
        case SC_EXPR_BOOL:
            return a->bool_val == b->bool_val;
        case SC_EXPR_CHAR:
            return a->char_val == b->char_val;
        case SC_EXPR_STR:
            return a->str_inexact == b->str_inexact && same_sym(ia, a->str_sym, ib, b->str_sym);
        case SC_EXPR_NULLPTR:
            return true;
        case SC_EXPR_IDENT:
            return same_sym(ia, a->ident, ib, b->ident);
        case SC_EXPR_UNARY:
            return a->unary.op == b->unary.op && a->unary.is_postfix == b->unary.is_postfix &&
                   same_expr(ia, a->unary.operand, ib, b->unary.operand);
        case SC_EXPR_BINARY:
            return a->binary.op == b->binary.op &&
                   same_expr(ia, a->binary.lhs, ib, b->binary.lhs) &&
                   same_expr(ia, a->binary.rhs, ib, b->binary.rhs);
        case SC_EXPR_TERNARY:
            return same_expr(ia, a->ternary.cond, ib, b->ternary.cond) &&
                   same_expr(ia, a->ternary.then_expr, ib, b->ternary.then_expr) &&
                   same_expr(ia, a->ternary.else_expr, ib, b->ternary.else_expr);
        case SC_EXPR_CALL:
            if (!same_expr(ia, a->call.callee, ib, b->call.callee)) return false;
            if (a->call.arg_count != b->call.arg_count) return false;
            for (size_t i = 0; i < a->call.arg_count; ++i) {
                if (!same_expr(ia, a->call.args[i], ib, b->call.args[i])) return false;
            }
            return true;
        case SC_EXPR_MEMBER:
            return a->member.is_arrow == b->member.is_arrow &&
                   same_sym(ia, a->member.field, ib, b->member.field) &&
                   same_expr(ia, a->member.base, ib, b->member.base);
        case SC_EXPR_INDEX:
            return same_expr(ia, a->index.base, ib, b->index.base) &&
                   same_expr(ia, a->index.index, ib, b->index.index);
        case SC_EXPR_SUBSLICE:
            return same_expr(ia, a->subslice.base, ib, b->subslice.base) &&
                   same_expr(ia, a->subslice.lo, ib, b->subslice.lo) &&
                   same_expr(ia, a->subslice.hi, ib, b->subslice.hi);
        case SC_EXPR_TAKE:
            return same_expr(ia, a->take.place, ib, b->take.place);
        case SC_EXPR_BIT_CAST:
        case SC_EXPR_CAST:
            return same_ast_type(ia, a->cast.target_type, ib, b->cast.target_type) &&
                   same_expr(ia, a->cast.expr, ib, b->cast.expr);
        case SC_EXPR_TYPE_QUERY:
            return a->type_query.alignment == b->type_query.alignment &&
                   same_ast_type(ia, a->type_query.target_type, ib, b->type_query.target_type);
        case SC_EXPR_SIZEOF_EXPR:
            return same_expr(ia, a->sizeof_expr.expr, ib, b->sizeof_expr.expr);
        case SC_EXPR_INIT_LIST:
            if (!same_ast_type(ia, a->init_list.type, ib, b->init_list.type)) return false;
            if (a->init_list.count != b->init_list.count) return false;
            for (size_t i = 0; i < a->init_list.count; ++i) {
                if (!same_sym(ia, a->init_list.items[i].field_name, ib, b->init_list.items[i].field_name)) return false;
                if (!same_span(a->init_list.items[i].span, b->init_list.items[i].span)) return false;
                if (!same_expr(ia, a->init_list.items[i].value, ib, b->init_list.items[i].value)) return false;
            }
            return true;
        case SC_EXPR_ARENA_ALLOC:
            return same_sym(ia, a->arena_alloc.arena_name, ib, b->arena_alloc.arena_name) &&
                   same_ast_type(ia, a->arena_alloc.alloc_type, ib, b->arena_alloc.alloc_type);
        case SC_EXPR_DROP_FREE:
            return same_expr(ia, a->drop_free.place, ib, b->drop_free.place);
        case SC_EXPR_GENERIC:
            if (!same_expr(ia, a->generic.control, ib, b->generic.control)) return false;
            if (a->generic.count != b->generic.count) return false;
            for (size_t i = 0; i < a->generic.count; ++i) {
                if (!same_span(a->generic.associations[i].span, b->generic.associations[i].span)) return false;
                if (!same_ast_type(ia, a->generic.associations[i].type, ib, b->generic.associations[i].type)) return false;
                if (!same_expr(ia, a->generic.associations[i].expr, ib, b->generic.associations[i].expr)) return false;
            }
            return true;
    }
    return false;
}

static bool same_stmt(const ScInterner *ia, const ScStmt *a, const ScInterner *ib, const ScStmt *b) {
    if (a == nullptr || b == nullptr) return a == b;
    if (a->kind != b->kind || !same_span(a->span, b->span)) return false;
    switch (a->kind) {
        case SC_STMT_BLOCK:
            if (a->block.count != b->block.count || a->block.is_unsafe != b->block.is_unsafe) return false;
            for (size_t i = 0; i < a->block.count; ++i) {
                if (!same_stmt(ia, a->block.stmts[i], ib, b->block.stmts[i])) return false;
            }
            return true;
        case SC_STMT_VAR:
            return same_sym(ia, a->var.name, ib, b->var.name) &&
                   a->var.is_const == b->var.is_const && a->var.is_static == b->var.is_static &&
                   same_ast_type(ia, a->var.type, ib, b->var.type) &&
                   same_expr(ia, a->var.init, ib, b->var.init);
        case SC_STMT_EXPR:
            return same_expr(ia, a->expr.expr, ib, b->expr.expr);
        case SC_STMT_IF:
            return same_expr(ia, a->if_s.cond, ib, b->if_s.cond) &&
                   same_stmt(ia, a->if_s.then_br, ib, b->if_s.then_br) &&
                   same_stmt(ia, a->if_s.else_br, ib, b->if_s.else_br);
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE:
            return same_expr(ia, a->while_s.cond, ib, b->while_s.cond) &&
                   same_stmt(ia, a->while_s.body, ib, b->while_s.body);
        case SC_STMT_FOR:
            return same_stmt(ia, a->for_s.init, ib, b->for_s.init) &&
                   same_expr(ia, a->for_s.cond, ib, b->for_s.cond) &&
                   same_expr(ia, a->for_s.step, ib, b->for_s.step) &&
                   same_stmt(ia, a->for_s.body, ib, b->for_s.body);
        case SC_STMT_RETURN:
            return same_expr(ia, a->ret.expr, ib, b->ret.expr);
        case SC_STMT_BREAK:
        case SC_STMT_CONTINUE:
            return true;
        case SC_STMT_GOTO:
            return same_sym(ia, a->goto_s.label, ib, b->goto_s.label);
        case SC_STMT_LABEL:
            return same_sym(ia, a->label_s.label, ib, b->label_s.label) &&
                   same_stmt(ia, a->label_s.stmt, ib, b->label_s.stmt);
        case SC_STMT_SWITCH:
            if (!same_expr(ia, a->switch_s.cond, ib, b->switch_s.cond)) return false;
            if (a->switch_s.case_count != b->switch_s.case_count) return false;
            for (size_t i = 0; i < a->switch_s.case_count; ++i) {
                const ScSwitchCase *ca = &a->switch_s.cases[i];
                const ScSwitchCase *cb = &b->switch_s.cases[i];
                if (ca->is_default != cb->is_default || ca->fallthrough != cb->fallthrough ||
                    !same_span(ca->span, cb->span) || !same_expr(ia, ca->label, ib, cb->label) ||
                    ca->stmt_count != cb->stmt_count) return false;
                for (size_t j = 0; j < ca->stmt_count; ++j) {
                    if (!same_stmt(ia, ca->stmts[j], ib, cb->stmts[j])) return false;
                }
            }
            return true;
        case SC_STMT_DEFER:
            return same_stmt(ia, a->defer_s.body, ib, b->defer_s.body);
        case SC_STMT_ARENA:
            return same_sym(ia, a->arena_s.name, ib, b->arena_s.name) &&
                   same_stmt(ia, a->arena_s.body, ib, b->arena_s.body);
        case SC_STMT_ARENA_RESET:
        case SC_STMT_ARENA_FREE:
            return same_sym(ia, a->arena_op.name, ib, b->arena_op.name);
        case SC_STMT_STATIC_ASSERT:
            return same_expr(ia, a->static_assert_s.cond, ib, b->static_assert_s.cond) &&
                   same_sym(ia, a->static_assert_s.msg, ib, b->static_assert_s.msg);
    }
    return false;
}

static bool same_decl(const ScInterner *ia, const ScDecl *a, const ScInterner *ib, const ScDecl *b) {
    if (a == nullptr || b == nullptr) return a == b;
    if (a->kind != b->kind || !same_span(a->span, b->span)) return false;
    if (!same_sym(ia, a->name, ib, b->name)) return false;
    if (a->tag_token_count != b->tag_token_count || a->tag_input != b->tag_input) return false;
    switch (a->kind) {
        case SC_DECL_FUNC:
            if (!same_ast_type(ia, a->func.ret_type, ib, b->func.ret_type)) return false;
            if (a->func.param_count != b->func.param_count ||
                a->func.is_extern != b->func.is_extern ||
                a->func.is_filc_extern != b->func.is_filc_extern ||
                a->func.is_static != b->func.is_static ||
                a->func.is_variadic != b->func.is_variadic ||
                a->func.requires_lock_count != b->func.requires_lock_count) return false;
            for (uint8_t i = 0; i < a->func.requires_lock_count; ++i) {
                if (!same_sym(ia, a->func.requires_locks[i], ib, b->func.requires_locks[i])) return false;
            }
            for (size_t i = 0; i < a->func.param_count; ++i) {
                if (!same_sym(ia, a->func.params[i].name, ib, b->func.params[i].name) ||
                    !same_span(a->func.params[i].span, b->func.params[i].span) ||
                    !same_ast_type(ia, a->func.params[i].type, ib, b->func.params[i].type)) return false;
            }
            return same_stmt(ia, a->func.body, ib, b->func.body);
        case SC_DECL_STRUCT:
            if (a->record.is_union != b->record.is_union ||
                a->record.is_forward != b->record.is_forward ||
                a->record.is_cell != b->record.is_cell ||
                a->record.is_packed != b->record.is_packed ||
                !same_sym(ia, a->record.tagged_by, ib, b->record.tagged_by) ||
                !same_sym(ia, a->record.drop_fn, ib, b->record.drop_fn) ||
                !same_sym(ia, a->record.drop_ptr_fn, ib, b->record.drop_ptr_fn) ||
                a->record.lifetime_param_count != b->record.lifetime_param_count ||
                a->record.field_count != b->record.field_count) return false;
            for (size_t i = 0; i < a->record.lifetime_param_count; ++i) {
                if (!same_sym(ia, a->record.lifetime_params[i], ib, b->record.lifetime_params[i])) return false;
            }
            for (size_t i = 0; i < a->record.field_count; ++i) {
                const ScFieldDecl *fa = &a->record.fields[i];
                const ScFieldDecl *fb = &b->record.fields[i];
                if (!same_sym(ia, fa->name, ib, fb->name) || !same_span(fa->span, fb->span) ||
                    !same_ast_type(ia, fa->type, ib, fb->type) ||
                    fa->is_union_variant != fb->is_union_variant ||
                    !same_sym(ia, fa->when_variant, ib, fb->when_variant) ||
                    !same_sym(ia, fa->counted_by, ib, fb->counted_by) ||
                    !same_sym(ia, fa->sized_by, ib, fb->sized_by) ||
                    !same_expr(ia, fa->bit_width, ib, fb->bit_width)) return false;
            }
            return true;
        case SC_DECL_ENUM:
            if (!same_ast_type(ia, a->enum_d.underlying_type, ib, b->enum_d.underlying_type)) return false;
            if (a->enum_d.variant_count != b->enum_d.variant_count) return false;
            for (size_t i = 0; i < a->enum_d.variant_count; ++i) {
                if (!same_sym(ia, a->enum_d.variants[i].name, ib, b->enum_d.variants[i].name) ||
                    a->enum_d.variants[i].value != b->enum_d.variants[i].value ||
                    !same_span(a->enum_d.variants[i].span, b->enum_d.variants[i].span)) return false;
            }
            return true;
        case SC_DECL_TYPEDEF:
            return same_ast_type(ia, a->typedef_d.type, ib, b->typedef_d.type);
        case SC_DECL_GLOBAL:
            return a->global.is_const == b->global.is_const &&
                   a->global.is_static == b->global.is_static &&
                   a->global.is_atomic == b->global.is_atomic &&
                   a->global.is_thread_local == b->global.is_thread_local &&
                   same_sym(ia, a->global.guarded_by, ib, b->global.guarded_by) &&
                   same_ast_type(ia, a->global.type, ib, b->global.type) &&
                   same_expr(ia, a->global.init, ib, b->global.init);
        case SC_DECL_STATIC_ASSERT:
            return same_expr(ia, a->static_assert_d.cond, ib, b->static_assert_d.cond) &&
                   same_sym(ia, a->static_assert_d.msg, ib, b->static_assert_d.msg);
    }
    return false;
}

static bool same_outcome(const ParseOutcome *a, const ParseOutcome *b) {
    if (a->ok != b->ok) return false;
    if (a->error_count != b->error_count || a->warning_count != b->warning_count) return false;
    if (a->recursion_limit_exceeded != b->recursion_limit_exceeded) return false;
    if (a->recursion_depth != b->recursion_depth || a->recursion_depth != 0) return false;
    if (a->diag_len != b->diag_len ||
        (a->diag_len != 0 && memcmp(a->diag_bytes, b->diag_bytes, a->diag_len) != 0)) return false;
    if (!a->ok) {
        if (a->tu.decls != nullptr || a->tu.decl_count != 0) return false;
        if (b->tu.decls != nullptr || b->tu.decl_count != 0) return false;
        return true;
    }
    if (a->tu.decl_count != b->tu.decl_count) return false;
    for (size_t i = 0; i < a->tu.decl_count; ++i) {
        if (!same_decl(&a->intern, a->tu.decls[i], &b->intern, b->tu.decls[i])) return false;
    }
    return true;
}

static size_t check_one(ParseRunFn a, ParseRunFn b, const ParseRunConfig *cfg,
                        bool expect_ok, const char *expect_diag, size_t *total) {
    ParseOutcome oa, ob;
    run_parse(a, cfg, &oa);
    run_parse(b, cfg, &ob);
    bool match = same_outcome(&oa, &ob);
    if (expect_ok && !oa.ok) match = false;
    if (!expect_ok && oa.ok) match = false;
    if (expect_diag != nullptr && (oa.diag_bytes == nullptr || strstr(oa.diag_bytes, expect_diag) == nullptr)) {
        match = false;
    }
    if (!match && a == stage0_parse && b == sc_parse) {
        fprintf(stderr, "parse mismatch case #%zu: ok=(%d,%d expect %d) decls=(%zu,%zu) diag_a=[%s] diag_b=[%s]\n",
                *total, oa.ok, ob.ok, expect_ok, oa.tu.decl_count, ob.tu.decl_count,
                oa.diag_bytes ? oa.diag_bytes : "", ob.diag_bytes ? ob.diag_bytes : "");
    }
    parse_outcome_free(&oa);
    parse_outcome_free(&ob);
    ++*total;
    return match ? 0 : 1;
}

static size_t check_src(ParseRunFn a, ParseRunFn b, const char *src,
                        bool expect_ok, const char *expect_diag, size_t *total) {
    const ParseRunConfig cfg = { .src = src };
    return check_one(a, b, &cfg, expect_ok, expect_diag, total);
}

static size_t compare_parse(ParseRunFn a, ParseRunFn b, size_t *total) {
    size_t failed = 0;

    /* ==== Family 1: Strict trailing commas before ')' vs legal trailing commas ==== */
    {
        static const struct { const char *src; bool ok; const char *code; } CASES[] = {
            { "int f(int a); int g(void) { return f(0,); }\n", false, "SC0114" },
            { "int f(int a, int b); int g(void) { return f(0, 1,); }\n", false, "SC0114" },
            { "int f(int a,) { return a; }\n", false, "SC0112" },
            { "int f(int a, int b,);\n", false, "SC0112" },
            { "int f(int (*g)(int,));\n", false, "SC0112" },
            { "typedef int (*Fn)(int a, int b,);\n", false, "SC0112" },
            { "enum E { A, B, };\n", true, nullptr },
            { "int g(void) { int a[2] = { 0, 1, }; return a[0]; }\n", true, nullptr },
            { "struct S { int x; int y; }; int g(void) { struct S s = { .x = 1, .y = 2, }; return s.x; }\n", true, nullptr },
            { "[[deprecated, nodiscard(\"msg\"), ]] int f(void);\n", true, nullptr },
        };
        for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) {
            failed += check_src(a, b, CASES[i].src, CASES[i].ok, CASES[i].code, total);
        }
    }

    /* ==== Family 2: Expression precedence, casts, sizeof/alignof, designated init, _Generic, joined ]] ==== */
    {
        static const struct { const char *src; bool ok; const char *code; } CASES[] = {
            /* All 10 binary precedence tiers + left associativity */
            { "int f(int a, int b, int c) { return a || b && c | a ^ b & c == a != b < c <= a > b >= c << 1 >> 2 + a - b * c / 3 % 4; }\n", true, nullptr },
            { "int f(int a, int b, int c) { return a - b - c + a * b / c % 2; }\n", true, nullptr },
            /* Ternary & all 11 assignment operators */
            { "int f(int a, int b) {\n"
              "  a = b; a += 1; a -= 2; a *= 3; a /= 4; a %= 5;\n"
              "  a &= 6; a |= 7; a ^= 8; a <<= 1; a >>= 1;\n"
              "  return a ? b ? 1 : 2 : 3;\n"
              "}\n", true, nullptr },
            /* Casts vs parens vs compound literals, sizeof/alignof */
            { "struct P { int x; int y; };\n"
              "size_t f(int a) {\n"
              "  int b = (int)(a + 1);\n"
              "  struct P p = (struct P){ .x = b, .y = 2 };\n"
              "  return sizeof(int) + sizeof b + sizeof(struct P){ .x = 1, .y = 2 } + alignof(struct P) + (size_t)p.x;\n"
              "}\n", true, nullptr },
            { "int f(int x) { return (int)alignof x; }\n", false, "SC0110" },
            { "struct P { int x; }; int f(void) { struct P p = { .1 = 2 }; return p.x; }\n", false, "SC0113" },
            { "struct P { int x; }; int f(void) { struct P p = { .x 2 }; return p.x; }\n", false, "SC0110" },
            /* _Generic valid and bare {} rejection */
            { "int f(int x) { return _Generic(x, int: 1, default: 2); }\n", true, nullptr },
            { "int f(void) { return _Generic({}, int: 1, default: 2); }\n", false, "SC0114" },
            { "int f(int x) { return _Generic(x, int: {}, default: 2); }\n", false, "SC0114" },
            /* Joined ]] across nested subscripts, digraphs, line splices, open sub-slices */
            { "int f(void) { return a[b[0]] + a[b[c[0]]] + a[b[0]..c[1]].len + a[b[0]..].len + a[..b[0]].len; }\n", true, nullptr },
            { "int f(void) { return a[b[0]:> + a[b[0:>] + a[b[0:>:> + a[b[0]\\\n]; }\n", true, nullptr },
            { "int f(void) { return a[0]]; }\n", false, "SC0110" },
            { "int f(void) { return a[b[0]]]; }\n", false, "SC0110" },
            /* Unary prefix & postfix operators */
            { "int f(int *p) { int x = +1 + -2 + !0 + ~3; ++x; --x; x++; x--; return *p + (&x != nullptr); }\n", true, nullptr },
        };
        for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) {
            failed += check_src(a, b, CASES[i].src, CASES[i].ok, CASES[i].code, total);
        }
    }

    /* ==== Family 3: C23 & Safe C23 dialect syntax, attributes, enum arithmetic ==== */
    {
        static const struct { const char *src; bool ok; const char *code; } CASES[] = {
            /* C23 core: nullptr, constexpr, auto, typeof, typeof_unqual, stdint/typedef builtins */
            { "int f(ScMutex *m, ScLockGuard *g, ScJoinHandle *j, ScThreadScope *ts) {\n"
              "  constexpr int32_t c = 7;\n"
              "  auto x = c;\n"
              "  typeof(x) y = x;\n"
              "  typeof_unqual(const uint64_t) z = (uintptr_t)0;\n"
              "  int8_t a8 = 0; uint8_t b8 = 0; int16_t a16 = 0; uint16_t b16 = 0;\n"
              "  uint32_t b32 = 0; int64_t a64 = 0; size_t sz = 0; ssize_t ssz = 0;\n"
              "  ptrdiff_t pd = 0; intptr_t ip = 0;\n"
              "  return (m != nullptr) + (g != nullptr) + (j != nullptr) + (ts != nullptr) + y + (int)(z + a8 + b8 + a16 + b16 + b32 + a64 + sz + ssz + pd + ip);\n"
              "}\n", true, nullptr },
            /* Primitive specifier matrix */
            { "void f(bool b, char c, signed char sc, unsigned char uc, short s, unsigned short us, int i, signed si, unsigned u, long l, unsigned long ul, long long ll, unsigned long long ull, float fl, double d) { (void)b; (void)c; (void)sc; (void)uc; (void)s; (void)us; (void)i; (void)si; (void)u; (void)l; (void)ul; (void)ll; (void)ull; (void)fl; (void)d; }\n", true, nullptr },
            /* _BitInt boundaries & alignas rejection */
            { "unsigned _BitInt(1) u1; _BitInt(2) s2; unsigned _BitInt(4294967295) umax;\n", true, nullptr },
            { "_BitInt(1) bad_s1;\n", false, "SC0129" },
            { "unsigned _BitInt(0) bad_u0;\n", false, "SC0129" },
            { "_BitInt(4294967296) bad_big;\n", false, "SC0129" },
            { "_BitInt(N) bad_ident;\n", false, "SC0129" },
            { "alignas(8) int bad_align;\n", false, "SC0112" },
            /* static_assert & standard attributes + __name__ forms */
            { "static_assert(1, u8\"a\" L\"b\" u\"c\" U\"d\");\n"
              "[[deprecated(u8\"old\"), __nodiscard__(\"use\" \" it\"), maybe_unused, __maybe_unused__, noreturn, _Noreturn, __noreturn__, unsequenced, reproducible]] void f(void);\n", true, nullptr },
            { "static_assert(1, u8 \"spaced\");\n", false, "SC0110" },
            { "[[__noreturn__(1)]] void f(void);\n", false, "SC0110" },
            { "[[deprecated()]] void f(void);\n", false, "SC0110" },
            /* Safe C23 types, _Take, sc_bit_cast, arena, defer, local forward tags */
            { "struct Ref<'a> { const int32_t *'a _Nullable _Noescape ptr; int32_t *_Owned owned; int32_t *_Static st; };\n"
              "int32_t f(const int32_t[_Slice] _Owned s) {\n"
              "  struct Fwd;\n"
              "  union UFwd;\n"
              "  arena A {\n"
              "    int32_t *p = arena_alloc(A, int32_t);\n"
              "    *p = sc_bit_cast(int32_t, s[0]);\n"
              "    arena reset A;\n"
              "    arena free A;\n"
              "  }\n"
              "  defer { (void)_Take(s); }\n"
              "  return 0;\n"
              "}\n", true, nullptr },
            { "int f(void) { struct T; union T; return 0; }\n", false, "SC0227" },
            /* [[sc::*]] attributes, lock limit 8/9, lifetime limit 16/17, misplaced attrs */
            { "[[sc::cell]] struct C { int x; };\n"
              "[[sc::packed]] struct P { int x; };\n"
              "[[sc::filc_extern]] void ext_fn(void);\n"
              "[[sc::guarded_by(mtx)]] int g_val;\n"
              "[[sc::requires_lock(m1), sc::requires_lock(m2), sc::requires_lock(m3), sc::requires_lock(m4), sc::requires_lock(m5), sc::requires_lock(m6), sc::requires_lock(m7), sc::requires_lock(m8)]] void locked8(void);\n"
              "[[sc::drop(d1), sc::drop_ptr(d2), sc::tagged_by(t)]] struct R<'a,'b,'c,'d,'e,'f,'g,'h,'i,'j,'k,'l,'m,'n,'o,'p> {\n"
              "  int t;\n"
              "  [[sc::counted_by(t)]] int *p;\n"
              "  [[sc::sized_by(t)]] uint8_t *q;\n"
              "  union { [[sc::when(A)]] int v; };\n"
              "};\n", true, nullptr },
            { "[[sc::requires_lock(m1), sc::requires_lock(m2), sc::requires_lock(m3), sc::requires_lock(m4), sc::requires_lock(m5), sc::requires_lock(m6), sc::requires_lock(m7), sc::requires_lock(m8), sc::requires_lock(m9)]] void locked9(void);\n", false, "SC0110" },
            { "[[sc::requires_lock(m1), sc::requires_lock(m1)]] void dup_lock(void);\n", false, "SC0110" },
            { "struct TooMany<'a,'b,'c,'d,'e,'f,'g,'h,'i,'j,'k,'l,'m,'n,'o,'p,'q> { int x; };\n", false, "SC0110" },
            { "[[sc::cell]] int bad_cell;\n", false, "SC0110" },
            { "[[sc::guarded_by(m)]] void bad_guard(void);\n", false, "SC0110" },
            { "[[sc::requires_lock(m)]] int bad_reqlock;\n", false, "SC0110" },
            { "[[sc::filc_extern]] void bad_body(void) {}\n", false, "SC0110" },
            { "[[sc::packed]] int bad_packed;\n", false, "SC0245" },
            { "[[sc::packed]] struct FwdBad;\n", false, "SC0118" },
            { "int f(int x) { switch (x) { case 0: [[fallthrough]]; } return 0; }\n", false, "SC0124" },
            { "int _sc_hidden(void) { return 0; }\n", false, "SC0240" },
            { "__unsafe int bad_unsafe(void) { return 0; }\n", false, "SC0241" },
            /* Signed 64-bit enum arithmetic */
            { "enum Bounds : int64_t { LO = -9223372036854775808, LO2 = (-9223372036854775807LL - 1), I32MIN = (-2147483647 - 1), HI = 9223372036854775807 };\n", true, nullptr },
            { "enum Over { A = 9223372036854775807, B };\n", false, "SC0128" },
            { "enum Big { A = 9223372036854775808 };\n", false, "SC0128" },
            { "enum Small { A = -9223372036854775809 };\n", false, "SC0128" },
            { "enum UnsigDiff { A = (10U - 1) };\n", false, "SC0128" },
            { "enum Int32Under { A = (-2147483647 - 2) };\n", false, "SC0128" },
            { "enum Int64Under { A = (-9223372036854775808 - 1) };\n", false, "SC0128" },
        };
        for (size_t i = 0; i < sizeof CASES / sizeof *CASES; ++i) {
            failed += check_src(a, b, CASES[i].src, CASES[i].ok, CASES[i].code, total);
        }
    }

    /* ==== Family 4: Deep nesting & recursion limits ==== */
    {
        const char *deep_parens = "int f(void) { return ((((((((((((((((((((0)))))))))))))))))))); }\n";
        ParseRunConfig ok_cfg = { .src = deep_parens, .recursion_limit = 64 };
        failed += check_one(a, b, &ok_cfg, true, nullptr, total);

        ParseRunConfig lim_cfg = { .src = deep_parens, .recursion_limit = 8 };
        failed += check_one(a, b, &lim_cfg, false, "SC0011", total);

        ParseRunConfig pre_cfg = { .src = "int f(void) { return 1; }\n", .preset_exceeded = true };
        failed += check_one(a, b, &pre_cfg, false, nullptr, total);

#ifdef __linux__
        ParseRunConfig floor_cfg = { .src = "int f(void) { return (1 + 2); }\n", .force_stack_floor = true };
        failed += check_one(a, b, &floor_cfg, false, "SC0011", total);
#endif
    }

    /* ==== Family 5: Malformed streams, truncated prefixes & rollback ==== */
    {
        /* Null ScTokenVec */
        ParseRunConfig null_cfg = { .null_tokens = true };
        failed += check_one(a, b, &null_cfg, false, "SC0110", total);

        /* Empty ScTokenVec */
        ScTokenVec empty = {};
        ParseRunConfig empty_cfg = { .raw_tokens = &empty };
        failed += check_one(a, b, &empty_cfg, false, "SC0110", total);

        /* Missing SC_TOK_EOF sentinel */
        ScToken no_eof_data[2] = { { .kind = SC_TOK_KW_INT }, { .kind = SC_TOK_SEMI } };
        ScTokenVec no_eof = { .data = no_eof_data, .len = 2, .cap = 2 };
        ParseRunConfig no_eof_cfg = { .raw_tokens = &no_eof };
        failed += check_one(a, b, &no_eof_cfg, false, "SC0110", total);

        /* Truncated prefixes + EOF of a multi-feature TU */
        const char *sample =
            "enum E : uint8_t { A = 1, B = (-2147483647 - 1) };\n"
            "[[sc::cell]] struct S { int x; };\n"
            "int f(int a) { struct L; return a ? (int)a + 1 : 0; }\n";
        ScArena la = {};
        sc_arena_init(&la, 8192);
        ScSourceManager lsm = {};
        sc_srcmgr_init(&lsm);
        ScInterner lin = {};
        sc_intern_init(&lin, &la, 64);
        ScDiagEngine ld = {};
        sc_diag_init(&ld, &lsm, nullptr);
        ScFileId fid = sc_srcmgr_add_buffer(&lsm, "<trunc>", sample, strlen(sample));
        ScTokenVec full = {};
        sc_tokvec_init(&full);
        REQUIRE(sc_preprocess_file(&la, &lsm, &lin, &ld, fid, nullptr, &full));
        REQUIRE(full.len > 20);

        for (size_t k = 0; k < full.len; ++k) {
            ScTokenVec pref = {};
            sc_tokvec_init(&pref);
            for (size_t j = 0; j < k; ++j) sc_tokvec_push(&pref, full.data[j]);
            sc_tokvec_push(&pref, full.data[full.len - 1]);
            ParseOutcome oa, ob;
            ParseRunConfig pcfg = { .raw_tokens = &pref };
            run_parse(a, &pcfg, &oa);
            run_parse(b, &pcfg, &ob);
            bool match = same_outcome(&oa, &ob);
            if (!match && a == stage0_parse && b == sc_parse) {
                fprintf(stderr, "parse truncation mismatch at k=%zu\n", k);
            }
            if (!match) ++failed;
            parse_outcome_free(&oa);
            parse_outcome_free(&ob);
            sc_tokvec_destroy(&pref);
            ++*total;
        }
        sc_tokvec_destroy(&full);
        sc_intern_destroy(&lin);
        sc_srcmgr_destroy(&lsm);
        sc_arena_destroy(&la);
    }

    return failed;
}

/* Direct unit checks on parse.sc pure helpers (including overflow guards). */
static void check_direct_parse_sc(void) {
    /* Overflow refusal in parse_plan_grow without UB */
    struct ParseGrowPlan g0 = parse_plan_grow(0, 8, 4);
    REQUIRE(g0.ok && g0.new_cap == 4 && g0.bytes == 32);
    struct ParseGrowPlan g1 = parse_plan_grow(4, 8, 4);
    REQUIRE(g1.ok && g1.new_cap == 8 && g1.bytes == 64);
    REQUIRE(!parse_plan_grow(0, 0, 4).ok);
    REQUIRE(!parse_plan_grow(0, 8, 0).ok);
    REQUIRE(!parse_plan_grow(SIZE_MAX / 2 + 1, 1, 4).ok);
    REQUIRE(!parse_plan_grow(SIZE_MAX / 8, 8, 4).ok);
    REQUIRE(!parse_plan_grow(0, SIZE_MAX / 2 + 1, 4).ok);

    /* Local tag buffer bounds */
    uint8_t small[17] = {};
    REQUIRE(!parse_format_local_tag(1, 0, (sc_slice_uint8_t){ small, 17 }).ok);
    uint8_t exact[18] = {};
    struct ParseFormatResult r = parse_format_local_tag(1, 0, (sc_slice_uint8_t){ exact, 18 });
    REQUIRE(r.ok && r.len == 17 && strcmp((const char *)exact, "_sc_local_tag_1_0") == 0);
}

/* ---- Planted-fault detectors ---- */

static bool fault_skip_empty_tu_clear(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                                      const ScTokenVec *tokens, ScTranslationUnit *out_tu) {
    bool ok = sc_parse(arena, intern, diag, tokens, out_tu);
    if (!ok) out_tu->decl_count = 1;
    return ok;
}

static bool fault_raise_recursion_limit(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                                        const ScTokenVec *tokens, ScTranslationUnit *out_tu) {
    if (diag->recursion_limit < 64) diag->recursion_limit = 64;
    return sc_parse(arena, intern, diag, tokens, out_tu);
}

static bool fault_clear_exceeded(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                                 const ScTokenVec *tokens, ScTranslationUnit *out_tu) {
    diag->recursion_limit_exceeded = false;
    return sc_parse(arena, intern, diag, tokens, out_tu);
}

static bool fault_clear_stack_floor(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                                    const ScTokenVec *tokens, ScTranslationUnit *out_tu) {
    diag->recursion_stack_floor = 0;
    return sc_parse(arena, intern, diag, tokens, out_tu);
}

static bool fault_flip_enum_value(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                                  const ScTokenVec *tokens, ScTranslationUnit *out_tu) {
    bool ok = sc_parse(arena, intern, diag, tokens, out_tu);
    if (ok) {
        for (size_t i = 0; i < out_tu->decl_count; ++i) {
            if (out_tu->decls[i]->kind == SC_DECL_ENUM && out_tu->decls[i]->enum_d.variant_count > 0) {
                out_tu->decls[i]->enum_d.variants[0].value ^= 1;
                break;
            }
        }
    }
    return ok;
}

static bool fault_flip_bitint_signed(ScArena *arena, ScInterner *intern, ScDiagEngine *diag,
                                     const ScTokenVec *tokens, ScTranslationUnit *out_tu) {
    bool ok = sc_parse(arena, intern, diag, tokens, out_tu);
    if (ok) {
        for (size_t i = 0; i < out_tu->decl_count; ++i) {
            if (out_tu->decls[i]->kind == SC_DECL_GLOBAL &&
                out_tu->decls[i]->global.type != nullptr &&
                out_tu->decls[i]->global.type->kind == SC_AST_TY_BITINT) {
                out_tu->decls[i]->global.type->bitint.is_unsigned = !out_tu->decls[i]->global.type->bitint.is_unsigned;
                break;
            }
        }
    }
    return ok;
}

static size_t find_faults(void) {
    static const ParseRunFn FAULTS[] = {
        fault_skip_empty_tu_clear,
        fault_raise_recursion_limit,
        fault_clear_exceeded,
        fault_clear_stack_floor,
        fault_flip_enum_value,
        fault_flip_bitint_signed,
    };
    for (size_t i = 0; i < sizeof FAULTS / sizeof *FAULTS; ++i) {
        size_t total = 0;
        size_t found = compare_parse(stage0_parse, FAULTS[i], &total);
        if (found == 0) fprintf(stderr, "parse fault %zu was not detected\n", i);
        REQUIRE(found > 0 && found < total);
    }
    return sizeof FAULTS / sizeof *FAULTS;
}

/* ---- Harness query and expected-answer generation ---- */

static void write_hex(FILE *out, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) fprintf(out, "%02x", (unsigned)data[i]);
}

static size_t emit_harness_cases(FILE *q, FILE *a) {
    size_t count = 0;

    /* C: cursor & sentinel validation */
    {
        static const struct { int has; size_t len; enum ParseTokKind last; size_t pos, off; } C_CASES[] = {
            { 0, 0, PARSE_TOK_EOF, 0, 0 },
            { 1, 0, PARSE_TOK_EOF, 0, SIZE_MAX },
            { 1, 2, PARSE_TOK_IDENT, 0, 1 },
            { 1, 2, PARSE_TOK_EOF, 0, 0 },
            { 1, 2, PARSE_TOK_EOF, 0, 1 },
            { 1, 2, PARSE_TOK_EOF, 0, SIZE_MAX },
            { 1, 2, PARSE_TOK_EOF, 1, 0 },
            { 1, 5, PARSE_TOK_EOF, 5, 2 },
        };
        for (size_t i = 0; i < sizeof C_CASES / sizeof *C_CASES; ++i) {
            const auto *c = &C_CASES[i];
            fprintf(q, "C %d %zu %u %zu %zu\n", c->has, c->len, (unsigned)c->last, c->pos, c->off);
            fprintf(a, "C %d %zu %zu %zu\n",
                    parse_stream_valid(c->has != 0, c->len, c->last) ? 1 : 0,
                    parse_peek_idx(c->len, c->pos),
                    parse_peek_at_idx(c->len, c->pos, c->off),
                    parse_advance_idx(c->len, c->pos));
            ++count;
        }
    }

    /* T: parse_check_stream_tail */
    {
        const enum ParseTokKind k1[2] = { PARSE_TOK_IDENT, PARSE_TOK_EOF };
        const enum ParseTokKind k2[2] = { PARSE_TOK_IDENT, PARSE_TOK_SEMI };
        fprintf(q, "T 2 2\n%u %u\n", (unsigned)k1[0], (unsigned)k1[1]);
        fprintf(a, "T %d\n", parse_check_stream_tail((sc_slice_c_enum_ParseTokKind){ k1, 2 }, 2) ? 1 : 0);
        ++count;
        fprintf(q, "T 2 2\n%u %u\n", (unsigned)k2[0], (unsigned)k2[1]);
        fprintf(a, "T %d\n", parse_check_stream_tail((sc_slice_c_enum_ParseTokKind){ k2, 2 }, 2) ? 1 : 0);
        ++count;
        fprintf(q, "T 2 0\n%u %u\n", (unsigned)k1[0], (unsigned)k1[1]);
        fprintf(a, "T %d\n", parse_check_stream_tail((sc_slice_c_enum_ParseTokKind){ k1, 2 }, 0) ? 1 : 0);
        ++count;
    }

    /* B: parse_split_rbracket */
    {
        static const struct { uint32_t off, len; uint64_t fval; size_t pos, hc; } B_CASES[] = {
            { 0, 2, 1, 0, 0 },
            { 0, 2, 1, 0, 1 },
            { 10, 3, 2, 4, 0 },
            { 10, 3, 2, 4, 5 },
            { 0, 4, 1, 2, 0 },
            { 0, 4, 1, 2, 3 },
            { 0, 1, 1, 1, 0 },
            { 0, 1, 1, 1, 2 },
        };
        for (size_t i = 0; i < sizeof B_CASES / sizeof *B_CASES; ++i) {
            const auto *c = &B_CASES[i];
            fprintf(q, "B %" PRIu32 " %" PRIu32 " %" PRIu64 " %zu %zu\n", c->off, c->len, c->fval, c->pos, c->hc);
            struct ParseRBracketSplit s = parse_split_rbracket(c->off, c->len, c->fval, c->pos, c->hc);
            fprintf(a, "B %" PRIu32 " %" PRIu32 " %zu %d\n", s.span_offset, s.span_len, s.next_half_closed, s.advance ? 1 : 0);
            ++count;
        }
    }

    /* G: parse_plan_grow */
    {
        static const struct { size_t cap, esz, init; } G_CASES[] = {
            { 0, 8, 4 }, { 4, 8, 4 }, { 0, 0, 4 }, { 0, 8, 0 },
            { SIZE_MAX / 2 + 1, 1, 4 }, { SIZE_MAX / 8, 8, 4 },
        };
        for (size_t i = 0; i < sizeof G_CASES / sizeof *G_CASES; ++i) {
            const auto *c = &G_CASES[i];
            fprintf(q, "G %zu %zu %zu\n", c->cap, c->esz, c->init);
            struct ParseGrowPlan g = parse_plan_grow(c->cap, c->esz, c->init);
            fprintf(a, "G %d %zu %zu\n", g.ok ? 1 : 0, g.new_cap, g.bytes);
            ++count;
        }
    }

    /* O: operator precedence, assignment, unary prefix, starts_type_tok */
    {
        static const enum ParseTokKind O_CASES[] = {
            PARSE_TOK_EOF, PARSE_TOK_IDENT, PARSE_TOK_KW_AUTO, PARSE_TOK_KW_BITINT,
            PARSE_TOK_KW_ATOMIC, PARSE_TOK_STAR, PARSE_TOK_SLASH, PARSE_TOK_PERCENT,
            PARSE_TOK_PLUS, PARSE_TOK_MINUS, PARSE_TOK_LSHIFT, PARSE_TOK_RSHIFT,
            PARSE_TOK_LT, PARSE_TOK_LT_EQ, PARSE_TOK_GT, PARSE_TOK_GT_EQ,
            PARSE_TOK_EQEQ, PARSE_TOK_BANG_EQ, PARSE_TOK_AMP, PARSE_TOK_CARET,
            PARSE_TOK_PIPE, PARSE_TOK_AMPAMP, PARSE_TOK_PIPEPIPE,
            PARSE_TOK_EQ, PARSE_TOK_PLUS_EQ, PARSE_TOK_MINUS_EQ, PARSE_TOK_STAR_EQ,
            PARSE_TOK_SLASH_EQ, PARSE_TOK_PERCENT_EQ, PARSE_TOK_AMP_EQ, PARSE_TOK_PIPE_EQ,
            PARSE_TOK_CARET_EQ, PARSE_TOK_LSHIFT_EQ, PARSE_TOK_RSHIFT_EQ,
            PARSE_TOK_BANG, PARSE_TOK_TILDE, PARSE_TOK_PLUSPLUS, PARSE_TOK_MINUSMINUS,
        };
        for (size_t i = 0; i < sizeof O_CASES / sizeof *O_CASES; ++i) {
            enum ParseTokKind k = O_CASES[i];
            fprintf(q, "O %u\n", (unsigned)k);
            fprintf(a, "O %" PRId32 " %d %d %d\n",
                    parse_binop_prec(k), parse_is_assign_tok(k) ? 1 : 0,
                    parse_is_unary_prefix_tok(k) ? 1 : 0, parse_starts_type_tok(k) ? 1 : 0);
            ++count;
        }
    }

    /* N: builtin type, builtin typedef, string prefix, std attr args, sc:: attr kind */
    {
        static const char *const NAMES[] = {
            "int8_t", "uint8_t", "int16_t", "uint16_t", "int32_t", "uint32_t",
            "int64_t", "uint64_t", "size_t", "ssize_t", "ptrdiff_t", "uintptr_t", "intptr_t",
            "ScMutex", "ScLockGuard", "ScJoinHandle", "ScThreadScope",
            "u8", "u", "U", "L", "R",
            "deprecated", "__deprecated__", "nodiscard", "__nodiscard__",
            "maybe_unused", "__maybe_unused__", "noreturn", "_Noreturn", "__noreturn__",
            "fallthrough", "unsequenced", "reproducible", "____", "custom",
            "cell", "packed", "filc_extern", "guarded_by", "requires_lock",
            "drop", "drop_ptr", "tagged_by", "when", "counted_by", "sized_by",
        };
        for (size_t i = 0; i < sizeof NAMES / sizeof *NAMES; ++i) {
            size_t len = strlen(NAMES[i]);
            sc_slice_c_uint8_t s = { (const uint8_t *)NAMES[i], len };
            struct ParsePrimResult bp = parse_builtin_type_name(s);
            fprintf(q, "N %zu\n", len);
            REQUIRE(fwrite(NAMES[i], 1, len, q) == len);
            fprintf(a, "N %d %u %d %d %u %u\n",
                    bp.found ? 1 : 0, (unsigned)bp.prim,
                    parse_builtin_typedef_name(s) ? 1 : 0,
                    parse_starts_string_prefix(s) ? 1 : 0,
                    (unsigned)parse_attr_arguments(s),
                    (unsigned)parse_sc_attr_kind(s));
            ++count;
        }
    }

    /* P: parse_resolve_prim */
    {
        static const struct ParsePrimFlags PF[] = {
            { .saw_void = true }, { .saw_bool = true }, { .saw_float = true }, { .saw_double = true },
            { .saw_char = true }, { .saw_char = true, .saw_signed = true }, { .saw_char = true, .saw_unsigned = true },
            { .saw_short = true }, { .saw_short = true, .saw_unsigned = true },
            { .long_count = 1 }, { .long_count = 1, .saw_unsigned = true },
            { .long_count = 2 }, { .long_count = 2, .saw_unsigned = true },
            { .saw_unsigned = true }, { .saw_int = true }, { .saw_signed = true },
            {},
        };
        for (size_t i = 0; i < sizeof PF / sizeof *PF; ++i) {
            const struct ParsePrimFlags f = PF[i];
            fprintf(q, "P %u %d %d %d %d %d %d %d %d %d\n",
                    (unsigned)f.long_count, f.saw_void, f.saw_bool, f.saw_float, f.saw_double,
                    f.saw_char, f.saw_short, f.saw_int, f.saw_signed, f.saw_unsigned);
            struct ParsePrimResult r = parse_resolve_prim(f);
            fprintf(a, "P %d %u\n", r.found ? 1 : 0, (unsigned)r.prim);
            ++count;
        }
    }

    /* W: parse_bitint_valid */
    {
        static const struct { uint64_t w; int u; } W_CASES[] = {
            { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 2, 0 }, { 2, 1 },
            { 4294967295ULL, 0 }, { 4294967295ULL, 1 }, { 4294967296ULL, 0 }, { 4294967296ULL, 1 },
        };
        for (size_t i = 0; i < sizeof W_CASES / sizeof *W_CASES; ++i) {
            fprintf(q, "W %" PRIu64 " %d\n", W_CASES[i].w, W_CASES[i].u);
            fprintf(a, "W %d\n", parse_bitint_valid(W_CASES[i].w, W_CASES[i].u != 0) ? 1 : 0);
            ++count;
        }
    }

    /* M: misplaced attrs, lock limit, lifetime limit */
    {
        static const struct { int hc, hg; uint8_t rlc; int hf, ac, ag, ar, af; size_t ltc; } M_CASES[] = {
            { 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { 1, 0, 0, 0, 0, 0, 0, 0, 15 },
            { 1, 0, 0, 0, 1, 0, 0, 0, 16 },
            { 0, 1, 0, 0, 0, 0, 0, 0, 17 },
            { 0, 0, 7, 0, 0, 0, 0, 0, 1 },
            { 0, 0, 8, 1, 0, 0, 1, 0, 1 },
        };
        for (size_t i = 0; i < sizeof M_CASES / sizeof *M_CASES; ++i) {
            const auto *c = &M_CASES[i];
            fprintf(q, "M %d %d %u %d %d %d %d %d %zu\n",
                    c->hc, c->hg, (unsigned)c->rlc, c->hf, c->ac, c->ag, c->ar, c->af, c->ltc);
            fprintf(a, "M %u %d %d\n",
                    (unsigned)parse_check_misplaced_attrs(c->hc != 0, c->hg != 0, c->rlc, c->hf != 0,
                                                          c->ac != 0, c->ag != 0, c->ar != 0, c->af != 0),
                    parse_check_lock_limit(c->rlc) ? 1 : 0,
                    parse_check_lifetime_limit(c->ltc) ? 1 : 0);
            ++count;
        }
    }

    /* L: lock & typedef list lookup */
    {
        const uint32_t ids[3] = { 11U, 22U, 33U };
        fprintf(q, "L 22 3 3\n11 22 33\n");
        fprintf(a, "L %d %d\n",
                parse_lock_list_contains((sc_slice_c_uint32_t){ ids, 3 }, 3, 22) ? 1 : 0,
                parse_typedef_list_contains((sc_slice_c_uint32_t){ ids, 3 }, 3, 22) ? 1 : 0);
        ++count;
        fprintf(q, "L 33 3 2\n11 22 33\n");
        fprintf(a, "L %d %d\n",
                parse_lock_list_contains((sc_slice_c_uint32_t){ ids, 3 }, 2, 33) ? 1 : 0,
                parse_typedef_list_contains((sc_slice_c_uint32_t){ ids, 3 }, 2, 33) ? 1 : 0);
        ++count;
    }

    /* E: signed 64-bit enum arithmetic */
    {
        static const struct { uint64_t m; int neg; uint64_t rm; int rneg; uint8_t llc; int lu; uint8_t rlc; int ru; } E_CASES[] = {
            { 9223372036854775807ULL, 0, 1ULL, 0, 2, 0, 0, 0 },
            { 9223372036854775808ULL, 0, 1ULL, 0, 2, 0, 0, 0 },
            { 9223372036854775808ULL, 1, 1ULL, 0, 2, 0, 0, 0 },
            { 9223372036854775809ULL, 1, 1ULL, 0, 2, 0, 0, 0 },
            { 9223372036854775807ULL, 1, 1ULL, 0, 2, 0, 0, 0 },
            { 2147483647ULL, 1, 1ULL, 0, 0, 0, 0, 0 },
            { 2147483647ULL, 1, 2ULL, 0, 0, 0, 0, 0 },
            { 2147483647ULL, 1, 2ULL, 0, 2, 0, 0, 0 },
            { 10ULL, 0, 1ULL, 0, 0, 1, 0, 0 },
            { 1ULL, 1, 9223372036854775808ULL, 1, 2, 0, 2, 0 },
        };
        for (size_t i = 0; i < sizeof E_CASES / sizeof *E_CASES; ++i) {
            const auto *c = &E_CASES[i];
            fprintf(q, "E %" PRIu64 " %d %" PRIu64 " %d %u %d %u %d\n",
                    c->m, c->neg, c->rm, c->rneg, (unsigned)c->llc, c->lu, (unsigned)c->rlc, c->ru);
            struct ParseEnumVal lv = parse_enum_literal_val(c->m, c->neg != 0);
            struct ParseEnumVal rv = parse_enum_literal_val(c->rm, c->rneg != 0);
            struct ParseEnumVal dv = {};
            struct ParseEnumVal nv = {};
            if (lv.ok && rv.ok) {
                dv = parse_enum_diff_val(lv.value, c->m, c->llc, c->lu != 0,
                                         rv.value, c->rm, c->rlc, c->ru != 0);
            }
            if (lv.ok) nv = parse_enum_next_val(lv.value);
            fprintf(a, "E %d %" PRId64 " %d %" PRId64 " %d %" PRId64 "\n",
                    lv.ok ? 1 : 0, lv.value, dv.ok ? 1 : 0, dv.value, nv.ok ? 1 : 0, nv.value);
            ++count;
        }
    }

    /* D: trailing comma, _Generic bare init, record & enum start predicates */
    {
        static const struct { enum ParseTokKind t0, t1, t2, t3; int ic, ii, hc, c, p, tb, df, dpf; size_t lt; } D_CASES[] = {
            { PARSE_TOK_RPAREN, PARSE_TOK_IDENT, PARSE_TOK_SEMI, PARSE_TOK_EOF, 1, 1, 0, 0, 0, 0, 0, 0, 0 },
            { PARSE_TOK_RPAREN, PARSE_TOK_IDENT, PARSE_TOK_SEMI, PARSE_TOK_EOF, 0, 1, 1, 1, 0, 0, 0, 0, 0 },
            { PARSE_TOK_KW_STRUCT, PARSE_TOK_IDENT, PARSE_TOK_SEMI, PARSE_TOK_EOF, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { PARSE_TOK_KW_UNION, PARSE_TOK_IDENT, PARSE_TOK_LT, PARSE_TOK_LIFETIME, 0, 0, 0, 0, 1, 0, 0, 0, 1 },
            { PARSE_TOK_KW_ENUM, PARSE_TOK_IDENT, PARSE_TOK_COLON, PARSE_TOK_EOF, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        };
        for (size_t i = 0; i < sizeof D_CASES / sizeof *D_CASES; ++i) {
            const auto *c = &D_CASES[i];
            fprintf(q, "D %u %u %u %u %d %d %d %d %d %d %d %d %zu\n",
                    (unsigned)c->t0, (unsigned)c->t1, (unsigned)c->t2, (unsigned)c->t3,
                    c->ic, c->ii, c->hc, c->c, c->p, c->tb, c->df, c->dpf, c->lt);
            fprintf(a, "D %u %d %d %d %d %d\n",
                    (unsigned)parse_check_trailing_comma(c->t0, c->ic != 0),
                    parse_generic_bare_init_rejected(c->ii != 0, c->hc != 0) ? 1 : 0,
                    parse_is_local_record_fwd(c->t0, c->t1, c->t2) ? 1 : 0,
                    parse_is_top_record_start(c->t0, c->t1, c->t2, c->t3) ? 1 : 0,
                    parse_record_fwd_attrs_ok(c->c != 0, c->p != 0, c->tb != 0, c->df != 0, c->dpf != 0, c->lt) ? 1 : 0,
                    parse_is_standalone_enum_start(c->t0, c->t1, c->t2) ? 1 : 0);
            ++count;
        }
    }

    /* F: parse_format_local_tag */
    {
        static const struct { size_t cap; uint32_t fid; size_t cnt; } F_CASES[] = {
            { 17, 1, 0 }, { 18, 1, 0 }, { 80, 0, 0 }, { 80, 4294967295U, 1234567890U },
        };
        uint8_t buf[80];
        for (size_t i = 0; i < sizeof F_CASES / sizeof *F_CASES; ++i) {
            const auto *c = &F_CASES[i];
            fprintf(q, "F %zu %" PRIu32 " %zu\n", c->cap, c->fid, c->cnt);
            struct ParseFormatResult r = parse_format_local_tag(c->fid, c->cnt, (sc_slice_uint8_t){ buf, c->cap });
            fprintf(a, "F %d %zu", r.ok ? 1 : 0, r.len);
            if (r.ok) {
                fprintf(a, " %u ", (unsigned)buf[r.len]);
                write_hex(a, buf, r.len);
            }
            fputc('\n', a);
            ++count;
        }
    }

    return count;
}

ParseCounts selfhost_parse_cases(FILE *queries, FILE *answers) {
    ParseCounts counts = { .families = 5 };
    REQUIRE(compare_parse(stage0_parse, sc_parse, &counts.comparisons) == 0);
    check_direct_parse_sc();
    counts.faults = find_faults();
    counts.queries = emit_harness_cases(queries, answers);
    return counts;
}

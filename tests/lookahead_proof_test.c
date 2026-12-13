/* Lookahead proofs in range analysis: after a remaining-length guard
 * (`s.len - c >= k`, `s.len - c > k - 1`, or a rejecting `s.len - c < k`), a
 * checked s[c] that has already run proves s[c + j] for each j < k, because
 * its check established c < s.len and the unsigned subtraction no longer
 * wraps. That holds only for operands that run after s[c], so the proof is
 * the native-only `bounds_after_check`; `bounds_elided`, which Backend A also
 * reads, stays false. Every probe that breaks one link of the argument gets
 * neither mark. */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "backend/lir.h"
#include "driver/frontend.h"

static const char SOURCE[] =
    "#include <stddef.h>\n"
    "#include <stdint.h>\n"
    "int fixed_array(void) { int data[2] = {5, 9}; return data[1]; }\n"
    "int guarded_slice(const int[_Slice] s, size_t i) {\n"
    "    if (i >= s.len) return 0;\n"
    "    return s[i];\n"
    "}\n"
    "int ordered_slice(const int[_Slice] s, size_t i) {\n"
    "    if (s.len - i < 2) return 0;\n"
    "    return s[i] + s[i + 1];\n"
    "}\n"
    "uint64_t vectorized_slice(const uint32_t[_Slice] s, uint64_t sum) {\n"
    "    for (size_t i = 0; i < s.len; ++i) sum += s[i];\n"
    "    return sum;\n"
    "}\n"
    "size_t byte_window(const uint8_t[_Slice] s, size_t a, size_t b, size_t count) {\n"
    "    size_t i = 0;\n"
    "    while (i < count && s[a + i] == s[b + i]) ++i;\n"
    "    return i;\n"
    "}\n"
    "uint16_t ok_while(const uint8_t[_Slice] bytes, size_t pos) {\n"
    "    while (bytes.len - pos >= 2) { uint16_t w = (uint16_t)bytes[pos] | ((uint16_t)bytes[pos + 1] << 8); return w; }\n"
    "    return 0;\n"
    "}\n"
    "uint32_t ok_if(const uint8_t[_Slice] bytes, size_t pos) {\n"
    "    if (bytes.len - pos < 4) return 0;\n"
    "    uint32_t w = (uint32_t)bytes[pos] | ((uint32_t)bytes[pos + 1] << 8) |\n"
    "                 ((uint32_t)bytes[pos + 2] << 16) | ((uint32_t)bytes[pos + 3] << 24);\n"
    "    return w;\n"
    "}\n"
    "uint16_t ok_greater(const uint8_t[_Slice] bytes, size_t pos) {\n"
    "    if (bytes.len - pos > 1) { uint16_t w = (uint16_t)bytes[pos] | ((uint16_t)bytes[pos + 1] << 8); return w; }\n"
    "    return 0;\n"
    "}\n"
    "uint32_t off_by_one(const uint8_t[_Slice] bytes, size_t pos) {\n"
    "    if (bytes.len - pos < 2) return 0;\n"
    "    uint32_t w = (uint32_t)bytes[pos] | ((uint32_t)bytes[pos + 2] << 8);\n"
    "    return w;\n"
    "}\n"
    "uint16_t mutated_in_guard(const uint8_t[_Slice] bytes, size_t pos) {\n"
    "    if (bytes.len - pos < 2 || (pos = 5) == 0) return 0;\n"
    "    uint16_t w = (uint16_t)bytes[pos] | ((uint16_t)bytes[pos + 1] << 8);\n"
    "    return w;\n"
    "}\n"
    "uint16_t mutated_after_guard(const uint8_t[_Slice] bytes, size_t pos) {\n"
    "    if (bytes.len - pos < 2) return 0;\n"
    "    pos = pos * 2;\n"
    "    uint16_t w = (uint16_t)bytes[pos] | ((uint16_t)bytes[pos + 1] << 8);\n"
    "    return w;\n"
    "}\n"
    "uint16_t slice_reassigned(const uint8_t[_Slice] bytes, const uint8_t[_Slice] other, size_t pos) {\n"
    "    const uint8_t[_Slice] s = bytes;\n"
    "    if (s.len - pos < 2) return 0;\n"
    "    s = other;\n"
    "    uint16_t w = (uint16_t)s[pos] | ((uint16_t)s[pos + 1] << 8);\n"
    "    return w;\n"
    "}\n"
    "uint16_t other_slice(const uint8_t[_Slice] bytes, const uint8_t[_Slice] other, size_t pos) {\n"
    "    if (bytes.len - pos < 2) return 0;\n"
    "    uint16_t w = (uint16_t)other[pos] | ((uint16_t)other[pos + 1] << 8);\n"
    "    return w;\n"
    "}\n"
    "uint16_t one_branch(const uint8_t[_Slice] bytes, size_t pos, bool flag) {\n"
    "    if (flag) { if (bytes.len - pos < 2) return 0; }\n"
    "    uint16_t w = (uint16_t)bytes[pos] | ((uint16_t)bytes[pos + 1] << 8);\n"
    "    return w;\n"
    "}\n"
    "uint16_t later_first(const uint8_t[_Slice] bytes, size_t pos) {\n"
    "    if (bytes.len - pos < 2) return 0;\n"
    "    uint16_t w = ((uint16_t)bytes[pos + 1] << 8) | (uint16_t)bytes[pos];\n"
    "    return w;\n"
    "}\n"
    "uint16_t conditional_first(const uint8_t[_Slice] bytes, size_t pos, bool flag) {\n"
    "    if (bytes.len - pos < 2) return 0;\n"
    "    uint16_t w = (uint16_t)(flag ? bytes[pos] : 0) | ((uint16_t)bytes[pos + 1] << 8);\n"
    "    return w;\n"
    "}\n";

typedef struct Expect {
    const char *function;
    const char *subscript; /* `s[c+j]` as the walker spells it */
    bool after_check;
    bool elided;
} Expect;

static const Expect EXPECT[] = {
    { "ok_while", "bytes[pos+1]", true, false },
    { "ok_if", "bytes[pos+1]", true, false },
    { "ok_if", "bytes[pos+2]", true, false },
    { "ok_if", "bytes[pos+3]", true, false },
    { "ok_greater", "bytes[pos+1]", true, false },
    { "off_by_one", "bytes[pos+2]", false, false },
    { "mutated_in_guard", "bytes[pos+1]", false, false },
    { "mutated_after_guard", "bytes[pos+1]", false, false },
    { "slice_reassigned", "s[pos+1]", false, false },
    { "other_slice", "other[pos+1]", false, false },
    { "one_branch", "bytes[pos+1]", false, false },
    { "later_first", "bytes[pos+1]", false, false },
    { "conditional_first", "bytes[pos+1]", false, false },
};

typedef struct Found {
    char subscript[64];
    bool after_check, elided;
} Found;

static const ScInterner *intern;
static Found found[64];
static size_t found_count;

static void walk_expr(const ScExpr *e);

static void note_index(const ScExpr *e) {
    const ScExpr *base = e->index.base, *ix = e->index.index;
    if (base->kind != SC_EXPR_IDENT || found_count == sizeof found / sizeof *found) return;
    char text[64];
    if (ix->kind == SC_EXPR_IDENT) {
        snprintf(text, sizeof text, "%s[%s]", sc_intern_str(intern, base->ident), sc_intern_str(intern, ix->ident));
    } else if (ix->kind == SC_EXPR_BINARY && ix->binary.op == SC_TOK_PLUS && ix->binary.lhs->kind == SC_EXPR_IDENT &&
               ix->binary.rhs->kind == SC_EXPR_INT) {
        snprintf(text, sizeof text, "%s[%s+%llu]", sc_intern_str(intern, base->ident),
                 sc_intern_str(intern, ix->binary.lhs->ident), (unsigned long long)ix->binary.rhs->int_lit.val);
    } else return;
    Found *f = &found[found_count++];
    snprintf(f->subscript, sizeof f->subscript, "%s", text);
    f->after_check = e->index.bounds_after_check;
    f->elided = e->index.bounds_elided;
}

static void walk_expr(const ScExpr *e) {
    if (e == nullptr) return;
    switch (e->kind) {
        case SC_EXPR_INDEX: note_index(e); walk_expr(e->index.base); walk_expr(e->index.index); break;
        case SC_EXPR_UNARY: walk_expr(e->unary.operand); break;
        case SC_EXPR_BINARY: walk_expr(e->binary.lhs); walk_expr(e->binary.rhs); break;
        case SC_EXPR_TERNARY:
            walk_expr(e->ternary.cond); walk_expr(e->ternary.then_expr); walk_expr(e->ternary.else_expr); break;
        case SC_EXPR_CAST: walk_expr(e->cast.expr); break;
        case SC_EXPR_CALL: for (size_t i = 0; i < e->call.arg_count; ++i) walk_expr(e->call.args[i]); break;
        default: break;
    }
}

static void walk_stmt(const ScStmt *s) {
    if (s == nullptr) return;
    switch (s->kind) {
        case SC_STMT_BLOCK: for (size_t i = 0; i < s->block.count; ++i) walk_stmt(s->block.stmts[i]); break;
        case SC_STMT_VAR: walk_expr(s->var.init); break;
        case SC_STMT_EXPR: walk_expr(s->expr.expr); break;
        case SC_STMT_IF: walk_expr(s->if_s.cond); walk_stmt(s->if_s.then_br); walk_stmt(s->if_s.else_br); break;
        case SC_STMT_WHILE: walk_expr(s->while_s.cond); walk_stmt(s->while_s.body); break;
        case SC_STMT_RETURN: walk_expr(s->ret.expr); break;
        default: break;
    }
}

static unsigned check_lowered_bounds(ScFrontend *fe, const ScTargetInfo *target, bool retain) {
    static const struct { const char *function; size_t optimized, retained; ScLirOp fast_path; } expected[] = {
        { "fixed_array", 0, 1, LIR_NOP },
        { "guarded_slice", 0, 1, LIR_NOP },
        { "ordered_slice", 1, 2, LIR_NOP },
        { "vectorized_slice", 0, 1, LIR_VLOAD },
        { "byte_window", 2, 2, LIR_MIN_I64 },
    };
    ScLirProgram program = { .retain_bounds_checks = retain };
    unsigned failures = 0;
    if (!sc_lir_lower(&fe->arena, &fe->intern, &fe->diag, target, &fe->sema, &fe->tu, &program)) {
        fputs("FAIL lowering the bounds-check probes\n", stderr);
        sc_lir_destroy(&program);
        return 1;
    }
    for (size_t e = 0; e < sizeof expected / sizeof *expected; ++e) {
        const ScLirFunc *function = nullptr;
        for (size_t f = 0; f < program.func_count; ++f) {
            if (strcmp(sc_intern_str(&fe->intern, program.funcs[f].name), expected[e].function) == 0) {
                function = &program.funcs[f];
                break;
            }
        }
        size_t traps = 0;
        bool found_fast_path = false;
        if (function != nullptr) {
            for (size_t b = 0; b < function->block_count; ++b) {
                const ScLirBlock *block = &function->blocks[b];
                for (size_t i = 0; i < block->inst_count; ++i) {
                    traps += block->insts[i].op == LIR_TRAP;
                    found_fast_path |= expected[e].fast_path != LIR_NOP && block->insts[i].op == expected[e].fast_path;
                }
            }
        }
        size_t want = retain ? expected[e].retained : expected[e].optimized;
        bool want_fast_path = !retain && expected[e].fast_path != LIR_NOP;
        if (function == nullptr || traps != want || found_fast_path != want_fast_path) {
            fprintf(stderr, "FAIL [%s checks] %s has %zu traps and fast path=%d, expected %zu and %d\n",
                    retain ? "retained" : "optimized", expected[e].function, traps, found_fast_path,
                    want, want_fast_path);
            ++failures;
        }
    }
    sc_lir_destroy(&program);
    return failures;
}

int main(void) {
    ScTargetInfo target = {};
    if (!sc_target_parse("x86_64-linux-gnu", &target)) {
        fputs("FAIL cannot parse the target\n", stderr);
        return 1;
    }
    const ScFrontendSource source = { .path = "lookahead.sc", .text = SOURCE, .length = sizeof SOURCE - 1 };
    const ScFrontendOptions options = { .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr };
    ScFrontend fe;
    sc_frontend_init(&fe, &options);
    if (sc_frontend_run(&fe, SC_STAGE_CHECKED) != SC_STAGE_CHECKED) {
        fputs("FAIL the fixture does not pass the checks\n", stderr);
        sc_frontend_destroy(&fe);
        return 1;
    }
    intern = &fe.intern;
    unsigned failures = 0;
    for (size_t k = 0; k < sizeof EXPECT / sizeof *EXPECT; ++k) {
        const Expect *x = &EXPECT[k];
        const ScDecl *fn = nullptr;
        for (size_t i = 0; i < fe.tu.decl_count && fn == nullptr; ++i) {
            const ScDecl *d = fe.tu.decls[i];
            if (d->kind == SC_DECL_FUNC && d->func.body != nullptr &&
                strcmp(sc_intern_str(&fe.intern, d->name), x->function) == 0) fn = d;
        }
        found_count = 0;
        if (fn != nullptr) walk_stmt(fn->func.body);
        const Found *f = nullptr;
        for (size_t i = 0; i < found_count; ++i) {
            if (strcmp(found[i].subscript, x->subscript) == 0) f = &found[i];
        }
        if (f == nullptr) {
            fprintf(stderr, "FAIL [lookahead] %s: no subscript %s\n", x->function, x->subscript);
            ++failures;
        } else if (f->after_check != x->after_check || f->elided != x->elided) {
            fprintf(stderr, "FAIL [lookahead] %s %s: after_check=%d elided=%d, want after_check=%d elided=%d\n",
                    x->function, x->subscript, f->after_check, f->elided, x->after_check, x->elided);
            ++failures;
        }
    }
    failures += check_lowered_bounds(&fe, &target, false);
    failures += check_lowered_bounds(&fe, &target, true);
    sc_frontend_destroy(&fe);
    if (failures != 0) return 1;
    puts("PASS range analysis proves lookahead subscripts after their first checked read, and only then");
    puts("PASS reference native lowering retains fixed array, guarded slice, ordered lookahead and scalar loop checks");
    return 0;
}

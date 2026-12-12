/* Drop glue (ADR 0001), checked on the C Backend A emits for it: every owned
 * thing is released, in reverse declaration order, a pointee before the
 * pointer that owns it and slice elements last first before their buffer,
 * with each release behind its null check. Neither Fil-C nor native code
 * reports a leak, so this is where a missing release is caught. */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "codegen/emit_c23.h"
#include "driver/frontend.h"

/* A 250-character tag prefix, past any fixed-size name buffer. */
#define L10 "LLLLLLLLLL"
#define L50 L10 L10 L10 L10 L10
#define LONG_TAG L50 L50 L50 L50 L50

static const char SOURCE[] =
    "#include <stddef.h>\n"
    "#include <stdint.h>\n"
    "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
    "static void tok_drop(struct Tok *t) { (void)t; }\n"
    "[[sc::drop_ptr(res_close)]] struct Res { int64_t id; };\n"
    "static void res_close(struct Res *r) { (void)r; }\n"
    "struct Node { struct Tok tok; struct Node *_Owned _Nullable next; };\n"
    "struct Bag { int64_t *_Owned _Nullable raw; struct Tok[_Slice] _Owned toks; };\n"
    "struct Hold { struct Res *_Owned _Nullable r; };\n"
    "struct Rows { struct Tok *_Owned _Nullable cells[2][2]; struct Tok parts[2][_Slice] _Owned; };\n"
    "void own_rows(struct Rows rows) { (void)rows.cells[0][0]; }\n"
    "struct FreeOnly { int64_t *_Owned _Nullable cells[2]; };\n"
    "void own_free_only(struct FreeOnly value) { (void)value.cells[0]; }\n"
    "enum Kind : uint8_t { K_NUM = 0, K_TOK = 1 };\n"
    "[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_TOK)]] struct Tok t; }; };\n"
    "struct A { struct B *_Owned _Nullable b; };\n"
    "struct B { struct A *_Owned _Nullable a; };\n"
    "static void use(struct Node *_Owned _Nullable n, struct Bag g, struct Val v, struct A a) {\n"
    "    (void)n; (void)g.raw; (void)v.tag; (void)a.b;\n"
    "}\n"
    "void take_one(struct Hold h) { struct Res *_Owned _Nullable t = _Take(h.r); (void)t; }\n"
    "void hold(struct Tok *_Owned _Nullable p) { (void)p; }\n"
    "static void consume_slice(struct Tok[_Slice] _Owned s) { (void)s.len; }\n"
    "static void drop_slice(struct Tok[_Slice] _Owned s, bool move) {\n"
    "    if (move) consume_slice(s);\n"
    "}\n"
    "static void take_flagged(struct Res *_Owned _Nullable p, bool move) {\n"
    "    struct Res *_Owned _Nullable t = _Take(p);\n"
    "    if (move) { struct Res *_Owned _Nullable q = p; (void)q; }\n"
    "    (void)t;\n"
    "}\n"
    "static void consume_tok(struct Tok t) { (void)t.v; }\n"
    "static void refresh_flagged(bool move) {\n"
    "    struct Tok t;\n"
    "    t = (struct Tok){ .v = 1 };\n"
    "    t = (struct Tok){ .v = 2 };\n"
    "    if (move) consume_tok(t);\n"
    "}\n"
    "struct " LONG_TAG "A { int64_t *_Owned _Nullable x; };\n"
    "struct " LONG_TAG "B { int64_t *_Owned _Nullable y; };\n"
    "void longs(struct " LONG_TAG "A a, struct " LONG_TAG "B b) { (void)a.x; (void)b.y; }\n";

static unsigned failures;

static void fail(const char *what, const char *detail) {
    fprintf(stderr, "FAIL [drop glue] %s%s%s\n", what, detail[0] != '\0' ? ": " : "", detail);
    ++failures;
}

/* The body of `static void name(...)\n{ ... \n}`: the definition, not the
 * prototype. Returns a heap copy, or nullptr. */
static char *body_of(const char *code, const char *name) {
    char head[128];
    snprintf(head, sizeof head, "static void %s(", name);
    for (const char *at = strstr(code, head); at != nullptr; at = strstr(at + 1, head)) {
        const char *close = strchr(at, ')');
        if (close == nullptr || strncmp(close, ")\n{", 3) != 0) continue;
        const char *end = strstr(close, "\n}\n");
        if (end == nullptr) return nullptr;
        size_t len = (size_t)(end - close);
        char *copy = malloc(len + 1);
        memcpy(copy, close, len);
        copy[len] = '\0';
        return copy;
    }
    return nullptr;
}

/* Every string of `want` occurs in `text`, each after the one before it. */
static void expect_in_order(const char *what, const char *text, const char *const want[]) {
    if (text == nullptr) {
        fail(what, "no such function");
        return;
    }
    const char *at = text;
    for (size_t i = 0; want[i] != nullptr; ++i) {
        const char *found = strstr(at, want[i]);
        if (found == nullptr) {
            fail(what, want[i]);
            return;
        }
        at = found + strlen(want[i]);
    }
}

static void expect_absent(const char *what, const char *text, const char *unwanted) {
    if (text != nullptr && strstr(text, unwanted) != nullptr) fail(what, unwanted);
}

static const ScDropGlue *glue_for(const ScSemaContext *sema, const ScInterner *intern, const char *name) {
    for (size_t i = 0; i < sema->glue_count; ++i) {
        if (strcmp(sc_intern_str(intern, sema->glue[i].record->name), name) == 0) return &sema->glue[i];
    }
    return nullptr;
}

int main(void) {
    ScTargetInfo target = {};
    if (!sc_target_parse("x86_64-linux-gnu", &target)) {
        fputs("FAIL cannot parse the target\n", stderr);
        return 1;
    }
    const ScFrontendSource source = { .path = "drop_glue.sc", .text = SOURCE, .length = sizeof SOURCE - 1 };
    const ScFrontendOptions options = { .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr };
    ScFrontend fe;
    sc_frontend_init(&fe, &options);
    if (sc_frontend_run(&fe, SC_STAGE_CHECKED) != SC_STAGE_CHECKED) {
        fputs("FAIL the fixture does not pass the front end\n", stderr);
        sc_frontend_destroy(&fe);
        return 1;
    }
    char *code = nullptr;
    size_t code_len = 0;
    FILE *out = open_memstream(&code, &code_len);
    const ScEmitOptions emit = {};
    bool emitted = out != nullptr && sc_emit_c23(&fe.intern, &fe.sema, &fe.tu, &emit, out);
    if (out != nullptr) fclose(out);
    if (!emitted) {
        fputs("FAIL Backend A did not emit the fixture\n", stderr);
        free(code);
        sc_frontend_destroy(&fe);
        return 1;
    }

    /* Prototypes for every glue function come before any body, so A and B,
     * which drop each other, compile in either order. */
    const char *proto_b = strstr(code, "static void _sc_drop_struct_B([[maybe_unused]] struct B *restrict _sc_self);");
    const char *first_body = strstr(code, "_sc_self)\n{");
    if (proto_b == nullptr || first_body == nullptr || proto_b > first_body) {
        fail("every glue prototype precedes the first glue body", "");
    }

    char *node = body_of(code, "_sc_drop_struct_Node");
    expect_in_order("a node drops its successor before freeing it, then its own token", node,
                    (const char *const[]){ "_sc_self->next != nullptr", "_sc_drop_struct_Node(_sc_self->next)",
                                           "SC_FREE_SIZED(_sc_self->next, sizeof(*_sc_self->next))",
                                           "tok_drop((&_sc_self->tok))", nullptr });

    char *bag = body_of(code, "_sc_drop_struct_Bag");
    expect_in_order("a bag drops its slice elements last first, frees the slice, then frees raw", bag,
                    (const char *const[]){ "_sc_self->toks.ptr != nullptr", "size_t _sc_i0 = _sc_self->toks.len;",
                                           "while", "_sc_i0", "- _sc_b", "tok_drop((&_sc_self->toks.ptr[_sc_i0]))",
                                           "free(_sc_self->toks.ptr)", "_sc_self->raw != nullptr",
                                           "SC_FREE_SIZED(_sc_self->raw, sizeof(*_sc_self->raw))", nullptr });

    char *hold = body_of(code, "_sc_drop_struct_Hold");
    expect_in_order("a handle field goes to its handle destructor, behind the null check _Take relies on", hold,
                    (const char *const[]){ "_sc_self->r != nullptr", "res_close(_sc_self->r)", nullptr });
    expect_absent("a handle destructor releases the memory itself", hold, "SC_FREE_SIZED(_sc_self->r");

    char *rows = body_of(code, "_sc_drop_struct_Rows");
    expect_in_order("an array drops each owned slice before its buffer, then the pointer grid in reverse", rows,
                    (const char *const[]){ "size_t _sc_i0 = 2U;", "_sc_self->parts[_sc_i0].ptr != nullptr",
                        "size_t _sc_i1 = _sc_self->parts[_sc_i0].len;",
                        "tok_drop((&_sc_self->parts[_sc_i0].ptr[_sc_i1]))", "free(_sc_self->parts[_sc_i0].ptr)",
                        "size_t _sc_i0 = 2U;", "size_t _sc_i1 = 2U;",
                        "_sc_self->cells[_sc_i0][_sc_i1] != nullptr",
                        "tok_drop(_sc_self->cells[_sc_i0][_sc_i1])",
                        "SC_FREE_SIZED(_sc_self->cells[_sc_i0][_sc_i1]", nullptr });
    const ScDropGlue *free_only = glue_for(&fe.sema, &fe.intern, "FreeOnly");
    if (free_only == nullptr || free_only->with_frees == nullptr || free_only->destructors_only != nullptr) {
        fail("a free-only array needs no native destructor loop", "");
    }

    char *val = body_of(code, "_sc_drop_struct_Val");
    expect_in_order("a tagged union drops only its active variant", val,
                    (const char *const[]){ "+(_sc_self->tag)", "+(1)", "_sc_cmp_x == _sc_cmp_y",
                                           "tok_drop((&_sc_self->t))", nullptr });
    expect_absent("an inactive scalar variant has nothing to drop", val, "_sc_self->n");

    char *a = body_of(code, "_sc_drop_struct_A");
    expect_in_order("mutually recursive glue: A drops its B through B's glue", a,
                    (const char *const[]){ "_sc_self->b != nullptr", "_sc_drop_struct_B(_sc_self->b)",
                                           "SC_FREE_SIZED(_sc_self->b", nullptr });

    /* A by-value parameter is dropped at the end of its function, newest
     * first; an owned pointer is passed to its glue, not moved, then freed. */
    char *use = body_of(code, "use");
    expect_in_order("parameters drop newest first, a pointee before its pointer", use,
                    (const char *const[]){ "_sc_drop_struct_A((&a))", "_sc_drop_struct_Val((&v))",
                                           "_sc_drop_struct_Bag((&g))", "n != nullptr", "_sc_drop_struct_Node(n)",
                                           "SC_FREE_SIZED(n, sizeof(*n))", nullptr });
    expect_absent("the glue borrows the pointer it frees afterwards", use, "_Take(n)");

    /* Safe C23 has no owned-slice constructor. Check the guarded release of
     * a nonempty slice through the emitted C, including the buffer free. */
    char *slice = body_of(code, "drop_slice");
    expect_in_order("a conditionally moved owned slice drops only on its owning path", slice,
                    (const char *const[]){ "bool _sc_live_s = true;", "(_sc_live_s = false, s)",
                                           "if (_sc_live_s)", "s.ptr != nullptr", "size_t _sc_i0 = s.len;",
                                           "while", "tok_drop((&s.ptr[_sc_i0]))", "free(s.ptr)", nullptr });
    expect_absent("a parameter always owned at exit needs no flag", use, "bool _sc_live_");

    char *taken = body_of(code, "take_flagged");
    expect_in_order("_Take leaves the flag alone and the ordinary move clears it", taken,
                    (const char *const[]){ "bool _sc_live_p = true;", "*t = _Take(p);",
                                           "*q = (_sc_live_p = false, _Take(p));", "if (_sc_live_p)",
                                           "p != nullptr", nullptr });

    char *refresh = body_of(code, "refresh_flagged");
    expect_in_order("both initialization and a known-live overwrite set the flag", refresh,
                    (const char *const[]){ "bool _sc_live_t = false;", "_sc_live_t = true, t",
                                           "(t = _sc_new), _sc_live_t = true, t", "tok_drop(&_sc_old);",
                                           "(_sc_live_t = false, t)", "if (_sc_live_t)", nullptr });

    /* Native code runs only destructor calls: a type gets a native glue
     * function exactly when dropping it reaches a destructor. */
    const struct { const char *name; bool native; } natives[] = {
        { "Node", true }, { "Bag", true }, { "Hold", true }, { "Val", true }, { "A", false }, { "B", false },
    };
    for (size_t i = 0; i < sizeof natives / sizeof natives[0]; ++i) {
        const ScDropGlue *g = glue_for(&fe.sema, &fe.intern, natives[i].name);
        char what[96];
        snprintf(what, sizeof what, "%s: glue built, native glue %s", natives[i].name,
                 natives[i].native ? "present" : "absent");
        if (g == nullptr || g->with_frees == nullptr || (g->destructors_only != nullptr) != natives[i].native) {
            fail(what, "");
        }
    }


    /* ADR 0001 decision 7: native code calls a value destructor through an
     * owned pointer (and frees nothing). Its exit plan carries that call. */
    bool native_call = false;
    for (size_t i = 0; i < fe.tu.decl_count; ++i) {
        const ScDecl *d = fe.tu.decls[i];
        if (d->kind != SC_DECL_FUNC || d->func.body == nullptr ||
            strcmp(sc_intern_str(&fe.intern, d->name), "hold") != 0) continue;
        const ScExitPlan *plan = &d->func.body->exit;
        for (uint32_t k = 0; k < plan->count; ++k) {
            const ScExpr *g = plan->actions[k].glue;
            native_call |= plan->actions[k].kind == SC_EXIT_DROP && g != nullptr && g->kind == SC_EXPR_CALL &&
                           strcmp(sc_intern_str(&fe.intern, g->call.callee->ident), "tok_drop") == 0;
        }
    }
    if (!native_call) fail("native code calls the value destructor through an owned pointer", "");

    /* Two tags that differ only past a long shared prefix keep apart glue. */
    const ScDropGlue *long_a = glue_for(&fe.sema, &fe.intern, LONG_TAG "A");
    const ScDropGlue *long_b = glue_for(&fe.sema, &fe.intern, LONG_TAG "B");
    if (long_a == nullptr || long_b == nullptr || long_a->record->glue_name == long_b->record->glue_name ||
        strstr(code, "void _sc_drop_struct_" LONG_TAG "B(") == nullptr) {
        fail("long tags that share a prefix get distinct glue functions", "");
    }
    free(node);
    free(bag);
    free(hold);
    free(rows);
    free(val);
    free(a);
    free(use);
    free(slice);
    free(taken);
    free(refresh);
    free(code);
    sc_frontend_destroy(&fe);
    if (failures != 0) return 1;
    puts("PASS drop glue releases every owned thing in order");
    return 0;
}

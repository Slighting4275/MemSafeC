/* Drop on overwrite (ADR 0002), checked on the C Backend A emits for it: the
 * right-hand side is evaluated first, then the old value is read out of the
 * place (through a slot pointer when the place is behind a pointer or an
 * index), then the new value is stored, and only then is the old one
 * dropped. A place that owns nothing when it is written (a variable the
 * program moved from, or one assigned to itself) is a plain store that drops
 * nothing. */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "codegen/emit_c23.h"
#include "driver/frontend.h"
#include "test_check.h"

static const char SOURCE[] =
    "#include <stddef.h>\n"
    "#include <stdint.h>\n"
    "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
    "static void tok_drop(struct Tok *t) { (void)t; }\n"
    "static struct Tok mk(int64_t v) { return (struct Tok){ .v = v }; }\n"
    "static void eat(struct Tok t) { (void)t.v; }\n"
    "struct Bag { struct Tok[_Slice] _Owned toks; };\n"
    "void ow_local(void) { struct Tok t = { .v = 1 }; t = mk(2); }\n"
    "void ow_moved(bool move) { struct Tok t = mk(1); if (move) eat(t); t = mk(2); }\n"
    "void ow_unset(bool set) { struct Tok t; if (set) t = mk(1); t = mk(2); }\n"
    "void ow_dead(void) { struct Tok t = { .v = 1 }; eat(t); t = mk(2); }\n"
    "void ow_self(struct Tok s) { s = s; }\n"
    "void ow_deref(struct Tok *p) { *p = mk(3); }\n"
    "void ow_elem(struct Bag *b) { b->toks[0] = mk(4); }\n"
    "void ow_heap(int64_t *_Owned _Nullable p, int64_t *_Owned _Nullable q) { p = _Take(q); (void)p; }\n";

static unsigned failures;

static void fail(const char *what, const char *detail) {
    fprintf(stderr, "FAIL [drop on overwrite] %s%s%s\n", what, detail[0] != '\0' ? ": " : "", detail);
    ++failures;
}

int main(void) {
    ScTargetInfo target = {};
    if (!sc_target_parse("x86_64-linux-gnu", &target)) {
        fputs("FAIL cannot parse the target\n", stderr);
        return 1;
    }
    const ScFrontendSource source = { .path = "drop_overwrite.sc", .text = SOURCE, .length = sizeof SOURCE - 1 };
    const ScFrontendOptions options = { .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr };
    ScFrontend fe;
    sc_frontend_init(&fe, &options);
    if (!sc_frontend_complete(&fe)) {
        fputs("FAIL the fixture does not pass the checks\n", stderr);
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

    char *local = c_function_body(code, "void", "ow_local");
    expect_in_order("a live variable: new value, old value, store, drop, then the scope's drop", local,
                    (const char *const[]){ "struct Tok _sc_new = mk(2);", "struct Tok _sc_old = t;",
                                           "(t = _sc_new)", "tok_drop(&_sc_old);", "tok_drop(&t);", nullptr });
    expect_absent("a known-live overwrite does not save a flag", local, "_sc_was_live");
    expect_absent("an always-live local has no flag", local, "_sc_live_t");

    char *moved = c_function_body(code, "void", "ow_moved");
    const char *const guarded_store[] = {
        "struct Tok _sc_new = mk(2);", "bool _sc_was_live = _sc_live_t;", "struct Tok _sc_old = t;",
        "(t = _sc_new), _sc_live_t = true", "if (_sc_was_live)", "tok_drop(&_sc_old);", "tok_drop(&t);", nullptr,
    };
    expect_in_order("a conditional overwrite saves the flag after the RHS and sets it before the drop", moved, guarded_store);
    expect_absent("the scope exit after the overwrite is known live", moved, "if (_sc_live_t)");

    char *unset = c_function_body(code, "void", "ow_unset");
    expect_in_order("a declaration without a value starts zeroed and its first write sets the flag", unset,
                    (const char *const[]){ "struct Tok t = {};", "bool _sc_live_t = false;",
                                           "(t = mk(1)), _sc_live_t = true", nullptr });
    expect_in_order("a write over a possibly unset variable drops only its live old value", unset, guarded_store);

    char *dead = c_function_body(code, "void", "ow_dead");
    expect_in_order("a variable moved from is a plain store", dead,
                    (const char *const[]){ "eat(t)", "(t = mk(2))", "tok_drop(&t);", nullptr });
    expect_absent("a variable moved from drops nothing when written", dead, "_sc_old");

    char *self = c_function_body(code, "void", "ow_self");
    expect_in_order("a variable assigned to itself is a plain store", self,
                    (const char *const[]){ "(s = *&s)", "tok_drop(&s);", nullptr });
    expect_absent("a variable assigned to itself drops nothing when written", self, "_sc_old");

    char *deref = c_function_body(code, "void", "ow_deref");
    expect_in_order("through a pointer: new value, slot, old value, store through the slot, drop", deref,
                    (const char *const[]){ "struct Tok _sc_new = mk(3);", "struct Tok *_sc_slot = (&(*p));",
                                           "struct Tok _sc_old = (*_sc_slot);", "((*_sc_slot) = _sc_new)",
                                           "tok_drop(&_sc_old);", nullptr });

    char *elem = c_function_body(code, "void", "ow_elem");
    expect_in_order("an owned slice element: new value, bounds-checked slot, old value, store, drop", elem,
                    (const char *const[]){ "struct Tok _sc_new = mk(4);", "struct Tok *_sc_slot =",
                                           "if (_sc_i >= _sc_s.len) SC_TRAP();", "struct Tok _sc_old = (*_sc_slot);",
                                           "((*_sc_slot) = _sc_new)", "tok_drop(&_sc_old);", nullptr });

    char *heap = c_function_body(code, "void", "ow_heap");
    expect_in_order("an owned pointer: the old pointee is freed after the store, behind its null check", heap,
                    (const char *const[]){ "int64_t *_sc_new = _Take(q);", "int64_t *_sc_old =", "(p = ",
                                           "if (_sc_old != nullptr) { SC_FREE_SIZED(_sc_old, sizeof(*_sc_old));",
                                           nullptr });

    /* Native code runs the block's exit plan: the overwrite's drop calls the
     * destructor on `_sc_old`, by address, as a scope exit drops a variable. */
    bool native_call = false;
    for (size_t i = 0; i < fe.tu.decl_count; ++i) {
        const ScDecl *d = fe.tu.decls[i];
        if (d->kind != SC_DECL_FUNC || d->func.body == nullptr ||
            strcmp(sc_intern_str(&fe.intern, d->name), "ow_local") != 0) continue;
        const ScStmt *body = d->func.body;
        for (size_t k = 0; k < body->block.count; ++k) {
            const ScStmt *s = body->block.stmts[k];
            if (s->kind != SC_STMT_EXPR) continue;
            const ScStmt *overwrite = sc_overwrite_body(s);
            if (overwrite == nullptr) continue;
            const ScExitAction *a = &overwrite->exit.actions[0];
            const ScExpr *g = a->glue;
            native_call |= a->kind == SC_EXIT_DROP && a->overwrite &&
                           strcmp(sc_intern_str(&fe.intern, a->name), "_sc_old") == 0 && g != nullptr &&
                           g->kind == SC_EXPR_CALL &&
                           strcmp(sc_intern_str(&fe.intern, g->call.callee->ident), "tok_drop") == 0;
        }
    }
    if (!native_call) fail("native code drops the old value through the destructor on _sc_old", "");

    free(local);
    free(moved);
    free(unset);
    free(dead);
    free(self);
    free(deref);
    free(elem);
    free(heap);
    free(code);
    sc_frontend_destroy(&fe);
    if (failures != 0) return 1;
    puts("PASS drop on overwrite stores before it drops, and only where a value is owned");
    return 0;
}

/* Range analysis publishes ScLoopFacts on the counted loops the backend's loop
 * idioms start from, and on no other loop. */
#include <stdio.h>
#include <string.h>

#include "driver/frontend.h"

static const char SOURCE[] =
    "#include <stddef.h>\n"
    "#include <stdint.h>\n"
    "int64_t counted(const int64_t[_Slice] s) {\n"
    "    int64_t t = 0;\n"
    "    for (size_t i = 0; i < s.len; ++i) t += s[i];\n"
    "    return t;\n"
    "}\n"
    "int64_t inclusive(const int64_t[_Slice] s) {\n"
    "    int64_t t = 0;\n"
    "    for (size_t i = 0; i <= s.len; ++i) t += 1;\n"
    "    return t;\n"
    "}\n"
    "int64_t from_one(const int64_t[_Slice] s) {\n"
    "    int64_t t = 0;\n"
    "    for (size_t i = 1; i < s.len; ++i) t += s[i];\n"
    "    return t;\n"
    "}\n"
    "int64_t by_two(const int64_t[_Slice] s) {\n"
    "    int64_t t = 0;\n"
    "    for (size_t i = 0; i < s.len; i += 2) t += s[i];\n"
    "    return t;\n"
    "}\n"
    "int64_t signed_index(const int64_t[_Slice] s, int64_t n) {\n"
    "    int64_t t = 0;\n"
    "    for (int64_t i = 0; i < n; ++i) t += 1;\n"
    "    return t;\n"
    "}\n"
    "int64_t constant_bound(void) {\n"
    "    int64_t t = 0;\n"
    "    for (size_t i = 0; i < 8; ++i) t += 1;\n"
    "    return t;\n"
    "}\n";

static unsigned failures;

static void expect(bool ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", what);
        ++failures;
    }
}

static const ScStmt *first_for(const ScStmt *s) {
    if (s == nullptr) return nullptr;
    if (s->kind == SC_STMT_FOR) return s;
    if (s->kind != SC_STMT_BLOCK) return nullptr;
    for (size_t i = 0; i < s->block.count; ++i) {
        const ScStmt *found = first_for(s->block.stmts[i]);
        if (found != nullptr) return found;
    }
    return nullptr;
}

static const ScStmt *loop_of(ScFrontend *fe, const char *name) {
    for (size_t i = 0; i < fe->tu.decl_count; ++i) {
        const ScDecl *d = fe->tu.decls[i];
        if (d->kind == SC_DECL_FUNC && d->func.body != nullptr && strcmp(sc_intern_str(&fe->intern, d->name), name) == 0)
            return first_for(d->func.body);
    }
    return nullptr;
}

int main(void) {
    ScTargetInfo target = {};
    if (!sc_target_parse("x86_64-linux-gnu", &target)) {
        fputs("FAIL cannot parse the target\n", stderr);
        return 1;
    }
    const ScFrontendSource source = { .path = "loop_facts.sc", .text = SOURCE, .length = sizeof SOURCE - 1 };
    const ScFrontendOptions options = { .sources = &source, .source_count = 1, .target = &target, .diagnostics = stderr };
    ScFrontend fe;
    sc_frontend_init(&fe, &options);
    if (sc_frontend_run(&fe, SC_STAGE_ANALYZED) != SC_STAGE_ANALYZED) {
        fputs("FAIL the fixture does not analyze\n", stderr);
        sc_frontend_destroy(&fe);
        return 1;
    }

    const ScStmt *loop = loop_of(&fe, "counted");
    expect(loop != nullptr, "counted: has a for loop");
    if (loop != nullptr) {
        const ScLoopFacts *f = &loop->for_s.facts;
        const ScStmt *init = loop->for_s.init;
        expect(f->induction != nullptr && f->induction == init->var.vrp_binding,
               "counted: the induction is the loop's i");
        expect(f->index == loop->for_s.cond->binary.lhs, "counted: index is the i the condition reads");
        expect(f->bound == loop->for_s.cond->binary.rhs, "counted: the bound is s.len");
        expect(f->slice != nullptr && f->slice == f->bound->member.base, "counted: the slice is s");
    }
    const char *const others[] = { "inclusive", "from_one", "by_two", "signed_index", "constant_bound" };
    for (size_t k = 0; k < sizeof others / sizeof others[0]; ++k) {
        const ScStmt *other = loop_of(&fe, others[k]);
        char what[96];
        snprintf(what, sizeof what, "%s: not a counted loop, so no facts", others[k]);
        expect(other != nullptr && other->for_s.facts.induction == nullptr && other->for_s.facts.bound == nullptr,
               what);
    }
    sc_frontend_destroy(&fe);
    if (failures != 0) return 1;
    puts("PASS range analysis publishes counted-loop facts");
    return 0;
}

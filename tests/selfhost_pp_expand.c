/* See selfhost_pp_expand.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_pp_expand.h"
#include "front/lex.h"
#include "front/pp_expand_host.h"
#include "test_process.h"

#include <dirent.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ==== Stage 0's expander ==== */

typedef struct Stage0Expander Stage0Expander;

/* The last error of pp_expand.c. Its text goes on to the diagnostic engine. */
static struct { ScSpan span; const char *message; } heard;
static constexpr char TOO_DEEP[] = "too deep";

static void hear_error(ScDiagEngine *diag, const char *code, ScSpan span, const char *message) {
    heard.span = span;
    heard.message = message;
    sc_diag_error(diag, code, span, message);
}

static bool hear_recursion(ScDiagEngine *diag, ScSpan span) {
    if (sc_recursion_enter(diag, span)) return true;
    heard.span = span;
    heard.message = TOO_DEEP;
    return false;
}

#define ScPpExpander Stage0Expander
#define sc_diag_error hear_error
#define sc_recursion_enter hear_recursion
#define sc_pp_define stage0_define
#define sc_pp_define_int stage0_define_int
#define sc_pp_expand_line stage0_expand_line
#define sc_pp_expander_free stage0_expander_free
#define sc_pp_expander_new stage0_expander_new
#define sc_pp_expansion_work stage0_expansion_work
#define sc_pp_is_defined stage0_is_defined
#define sc_pp_macro_error stage0_macro_error
#define sc_pp_push stage0_push
#define sc_pp_undef stage0_undef
#include "front/pp_expand.c"
#undef ScPpExpander
#undef sc_diag_error
#undef sc_recursion_enter
#undef sc_pp_define
#undef sc_pp_define_int
#undef sc_pp_expand_line
#undef sc_pp_expander_free
#undef sc_pp_expander_new
#undef sc_pp_expansion_work
#undef sc_pp_is_defined
#undef sc_pp_macro_error
#undef sc_pp_push
#undef sc_pp_undef

/* ==== Both expanders ==== */

static PpExpandCounts counts;
static FILE *query_file, *answer_file; /* Null while the harness is not asked. */

/* What the harness is told of a table: each #define and #undef, with numbers for names. */
typedef struct Tape {
    ScToken *tokens;
    size_t token_count;
    ScSymId *params;
    size_t param_count;
    ScPpMacro *ops; /* An #undef has no tokens and `body` is null. */
    size_t *first_param, *first_token;
    size_t op_count;
} Tape;

typedef struct Pair {
    Stage0Expander *stage0;
    ScPpExpander *shipped;
    ScDiagEngine *diag; /* The shipped one reports here. */
    ScDiagEngine stage0_diag;
    ScInterner *names;
    bool shipped_first; /* They take turns, so each interns names before the other. */
    Tape tape;
} Pair;

static void *more(void *old, size_t count, size_t size) {
    void *data = realloc(old, (count + 1) * size);
    REQUIRE(data != nullptr);
    return data;
}

static Pair *pair_new(const ScSourceManager *sources, ScInterner *names, ScDiagEngine *diag) {
    Pair *p = malloc(sizeof *p);
    REQUIRE(p != nullptr);
    *p = (Pair){ .diag = diag, .stage0_diag = *diag, .names = names };
    p->stage0 = stage0_expander_new(sources, names, &p->stage0_diag);
    p->shipped = sc_pp_expander_new(sources, names, diag);
    return p;
}

static void pair_free(Pair *p) {
    stage0_expander_free(p->stage0);
    sc_pp_expander_free(p->shipped);
    free(p->tape.tokens);
    free(p->tape.params);
    free(p->tape.ops);
    free(p->tape.first_param);
    free(p->tape.first_token);
    free(p);
}

static bool pair_is_defined(const Pair *p, ScSymId name) {
    const bool stage0 = stage0_is_defined(p->stage0, name);
    REQUIRE(sc_pp_is_defined(p->shipped, name) == stage0);
    return stage0;
}

static void note(Pair *p, const ScPpMacro *macro) {
    Tape *t = &p->tape;
    t->ops = more(t->ops, t->op_count, sizeof *t->ops);
    t->first_param = more(t->first_param, t->op_count, sizeof *t->first_param);
    t->first_token = more(t->first_token, t->op_count, sizeof *t->first_token);
    t->ops[t->op_count] = *macro;
    t->first_param[t->op_count] = t->param_count;
    t->first_token[t->op_count++] = t->token_count;
    for (size_t i = 0; i < macro->param_count; ++i) {
        t->params = more(t->params, t->param_count, sizeof *t->params);
        t->params[t->param_count++] = macro->params[2 * i].sym;
    }
    for (size_t i = 0; i < macro->body_len; ++i) {
        t->tokens = more(t->tokens, t->token_count, sizeof *t->tokens);
        t->tokens[t->token_count++] = macro->body[i];
    }
}

/* pp.c refuses a body that breaks the rules of `#` and __VA_OPT__, so the expanders see one only
 * from here: in a body, HASH stands for `#` and OPT for __VA_OPT__, which pp.c cannot know. */
static bool has_unchecked_body; /* This source has such a body. */

/* The body with these replaced, for the caller to free. */
static ScToken *unchecked_body(const Pair *p, const ScPpMacro *macro) {
    ScToken *body = more(nullptr, macro->body_len, sizeof *body);
    for (size_t i = 0; i < macro->body_len; ++i) {
        body[i] = macro->body[i];
        if (body[i].kind != SC_TOK_IDENT) continue;
        const char *name = sc_intern_str(p->names, body[i].sym);
        const bool hash = strcmp(name, "HASH") == 0, opt = strcmp(name, "OPT") == 0;
        has_unchecked_body |= hash || opt;
        if (hash) body[i].kind = SC_TOK_HASH;
        if (hash) body[i].sym = SC_SYM_NONE;
        if (opt) body[i].sym = p->stage0->va_opt;
    }
    return body;
}

static void pair_define(Pair *p, const ScPpMacro *macro) {
    ScToken *body = unchecked_body(p, macro);
    ScPpMacro changed = *macro;
    changed.body = body;
    macro = &changed;
    stage0_define(p->stage0, macro);
    sc_pp_define(p->shipped, macro);
    REQUIRE(pair_is_defined(p, macro->name));
    if (query_file != nullptr) note(p, macro);
    free(body);
}

static void pair_define_int(Pair *p, const char *name, uint64_t value) {
    REQUIRE(query_file == nullptr); /* The harness has no such tokens. */
    stage0_define_int(p->stage0, name, value);
    sc_pp_define_int(p->shipped, name, value);
}

static void pair_undef(Pair *p, ScSymId name) {
    stage0_undef(p->stage0, name);
    sc_pp_undef(p->shipped, name);
    REQUIRE(!pair_is_defined(p, name));
    if (query_file != nullptr) note(p, &(ScPpMacro){ .name = name });
}

static bool same_span(ScSpan a, ScSpan b) {
    return a.file_id == b.file_id && a.offset == b.offset && a.len == b.len && a.macro_origin == b.macro_origin;
}

static bool same_token(ScToken a, ScToken b) {
    return a.kind == b.kind && same_span(a.span, b.span) && a.sym == b.sym && a.int_val == b.int_val &&
           a.spelling_offset_hi == b.spelling_offset_hi && a.spelling_len_hi == b.spelling_len_hi &&
           a.float_is_f32 == b.float_is_f32 && a.int_is_unsigned == b.int_is_unsigned && a.int_long_count == b.int_long_count &&
           a.int_is_decimal == b.int_is_decimal && a.str_inexact == b.str_inexact && a.at_bol == b.at_bol &&
           a.has_leading_space == b.has_leading_space;
}

static void require_same_tokens(const ScSourceManager *sources, ScPpTokens stage0, ScPpTokens shipped) {
    REQUIRE(stage0.len == shipped.len);
    for (size_t i = 0; i < stage0.len; ++i) {
        const ScPpToken *a = &stage0.data[i], *b = &shipped.data[i];
        REQUIRE(same_token(a->token, b->token));
        REQUIRE(same_span(a->spelling, b->spelling) && a->from_paste == b->from_paste);
        REQUIRE((a->generated.data == nullptr) == (b->generated.data == nullptr));
        const ScPpSlice x = sc_pp_text(sources, a), y = sc_pp_text(sources, b);
        REQUIRE(x.len == y.len && (x.len == 0 || memcmp(x.data, y.data, x.len) == 0));
        if (b->generated.data != nullptr) REQUIRE(b->generated.data[b->generated.len] == '\0');
    }
    counts.tokens += stage0.len;
}

static void write_query(Pair *p, const ScToken *line, size_t count);

static const char *const MESSAGES[] = {
    [PM_PASTE] = "'##' must produce a single valid token",
    [PM_TOO_DEEP] = TOO_DEEP,
    [PM_TOO_MUCH_WORK] = "macro expansion exceeds the preprocessing token limit",
    [PM_ARGUMENT_COUNT] = "wrong number of macro arguments",
    [PM_OPEN_CALL] = "unterminated function-like macro invocation",
    [PM_NO_NEIGHBOR] = "'##' requires tokens on both sides",
    [PM_NO_PARAMETER] = "'#' requires a macro parameter",
    [PM_OPT_NO_PAREN] = "expected '(' after __VA_OPT__",
    [PM_OPT_NESTED] = "__VA_OPT__ cannot contain another __VA_OPT__",
    [PM_OPT_OPEN] = "unterminated __VA_OPT__",
    /* These three are errors of the C side, so the module has no number for them. */
    "token pasting exceeds the generated spelling limit",
    "stringification exceeds the generated spelling limit",
    "macro expansion exceeds the generated text limit",
};
static constexpr size_t MESSAGE_COUNT = sizeof MESSAGES / sizeof *MESSAGES;
static bool seen[MESSAGE_COUNT];

static size_t message_heard(void) {
    for (size_t i = 0; i < MESSAGE_COUNT; ++i) {
        if (MESSAGES[i] != nullptr && strcmp(MESSAGES[i], heard.message) == 0) return i;
    }
    REQUIRE(false);
}

static bool pair_expand_line(Pair *p, const ScToken *line, size_t count, ScPpTokens *out) {
    if (query_file != nullptr) write_query(p, line, count);

    Blob said[2] = {};
    FILE *files[2];
    for (size_t i = 0; i < 2; ++i) {
        files[i] = open_memstream(&said[i].data, &said[i].size);
        REQUIRE(files[i] != nullptr);
    }
    FILE *const report = p->diag->out;
    p->stage0_diag = *p->diag;
    p->stage0_diag.out = files[0];
    p->diag->out = files[1];
    const uint32_t errors_before = p->diag->error_count;

    ScPpTokens stage0 = {}, shipped = {};
    bool stage0_ok = false, shipped_ok = false;
    if (p->shipped_first) shipped_ok = sc_pp_expand_line(p->shipped, line, count, &shipped);
    const uint32_t names_before = p->names->count;
    stage0_ok = stage0_expand_line(p->stage0, line, count, &stage0);
    if (p->shipped_first) {
        REQUIRE(p->names->count == names_before);
    } else {
        const uint32_t names = p->names->count;
        shipped_ok = sc_pp_expand_line(p->shipped, line, count, &shipped);
        REQUIRE(p->names->count == names);
    }
    p->shipped_first = !p->shipped_first;
    REQUIRE(fclose(files[0]) == 0 && fclose(files[1]) == 0);
    p->diag->out = report;

    if (said[0].size != said[1].size || memcmp(said[0].data, said[1].data, said[0].size) != 0) {
        fprintf(stderr, "stage 0 says:\n%sshipped:\n%s", said[0].data, said[1].data);
        REQUIRE(false);
    }
    REQUIRE(stage0_ok == shipped_ok && stage0_expansion_work(p->stage0) == sc_pp_expansion_work(p->shipped));
    REQUIRE(p->stage0_diag.error_count == p->diag->error_count && p->diag->error_count - errors_before == !stage0_ok);
    REQUIRE(p->stage0_diag.recursion_limit_exceeded == p->diag->recursion_limit_exceeded);
    REQUIRE(stage0_ok || (stage0.len == 0 && shipped.len == 0));
    require_same_tokens(p->diag->srcmgr, stage0, shipped);
    ++counts.lines;
    if (!stage0_ok) {
        ++counts.errors;
        const size_t message = message_heard();
        REQUIRE(has_unchecked_body || (message != PM_NO_PARAMETER && message != PM_OPT_NO_PAREN && message != PM_OPT_NESTED &&
                              message != PM_OPT_OPEN));
        seen[message] = true;
        if (report != nullptr) fputs(said[1].data, report);
    }
    for (size_t i = 0; i < shipped.len; ++i) sc_pp_push(out, shipped.data[i]);
    free(stage0.data);
    free(shipped.data);
    free(said[0].data);
    free(said[1].data);
    return shipped_ok;
}

/* pp.c itself, which calls the pair here. */
#define ScPpExpander Pair
#define sc_pp_define pair_define
#define sc_pp_define_int pair_define_int
#define sc_pp_expand_line pair_expand_line
#define sc_pp_expander_free pair_free
#define sc_pp_expander_new pair_new
#define sc_pp_is_defined pair_is_defined
#define sc_pp_undef pair_undef
#define sc_preprocess_file pair_preprocess_file
#include "front/pp.c"
#undef ScPpExpander
#undef sc_pp_define
#undef sc_pp_define_int
#undef sc_pp_expand_line
#undef sc_pp_expander_free
#undef sc_pp_expander_new
#undef sc_pp_is_defined
#undef sc_pp_undef
#undef sc_preprocess_file

/* ==== For the harness ==== */

static size_t place_of(ScSpan span, const ScToken *tokens, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (same_span(tokens[i].span, span)) return i;
    }
    return count;
}

static void put_tokens(const ScToken *tokens, size_t count) {
    fprintf(query_file, "%zu", count);
    for (size_t i = 0; i < count; ++i) fprintf(query_file, " %d %" PRIu32 " %d", tokens[i].kind, tokens[i].sym, tokens[i].has_leading_space);
    fputc('\n', query_file);
}

/* What stage 0 makes of the line with this much work left and this depth allowed. */
static size_t answer(Pair *p, const ScToken *line, size_t count, uint32_t max_depth, size_t work_left) {
    const Tape *t = &p->tape;
    const size_t work = p->stage0->expansion_work, made = t->token_count + count;
    p->stage0_diag = *p->diag;
    p->stage0_diag.out = nullptr;
    p->stage0_diag.recursion_limit = max_depth;
    p->stage0->expansion_work = SC_PP_MAX_EXPANSION_WORK - work_left;
    ScPpTokens out = {};
    const bool ok = stage0_expand_line(p->stage0, line, count, &out);
    const size_t used = p->stage0->expansion_work - (SC_PP_MAX_EXPANSION_WORK - work_left);
    p->stage0->expansion_work = work;
    if (ok) {
        fprintf(answer_file, "%d 0 %zu %zu", PM_DONE, work_left - used, out.len);
        for (size_t i = 0; i < out.len; ++i) {
            const ScToken token = out.data[i].token;
            size_t what = made;
            if (out.data[i].generated.data == nullptr) {
                what = place_of(out.data[i].spelling, t->tokens, t->token_count);
                if (what == t->token_count) what += place_of(out.data[i].spelling, line, count);
                REQUIRE(what < made);
            }
            fprintf(answer_file, " %zu %zu %d %" PRIu32 " %d", what, t->token_count + place_of(token.span, line, count), token.kind,
                    token.sym, token.has_leading_space);
        }
        fputc('\n', answer_file);
    } else {
        const size_t status = message_heard();
        REQUIRE(status <= PM_OPT_OPEN);
        fprintf(answer_file, "%zu %zu %zu 0\n", status, t->token_count + place_of(heard.span, line, count), work_left - used);
    }
    free(out.data);
    ++counts.runs;
    return used;
}

/* The macros and the line, what each `#` and `##` in it makes, and limits to run it with. */
static void write_query(Pair *p, const ScToken *line, size_t count) {
    const Tape *t = &p->tape;
    put_tokens(t->tokens, t->token_count);
    fprintf(query_file, "%zu", t->param_count);
    for (size_t i = 0; i < t->param_count; ++i) fprintf(query_file, " %" PRIu32, t->params[i]);
    fprintf(query_file, "\n%zu", t->op_count);
    for (size_t i = 0; i < t->op_count; ++i) {
        const ScPpMacro *m = &t->ops[i];
        fprintf(query_file, " %d %" PRIu32 " %zu %zu %zu %zu %d %d", m->body != nullptr, m->name, t->first_param[i], m->param_count,
                t->first_token[i], m->body_len, m->function_like, m->variadic);
    }
    fprintf(query_file, "\n%" PRIu32 " %" PRIu32 "\n", p->stage0->va_args, p->stage0->va_opt);
    put_tokens(line, count);

    /* The items that the shipped expander makes for the line are what `#` and `##` spelled. */
    ScDiagEngine quiet = *p->diag;
    p->diag->out = nullptr;
    ScPpTokens out = {};
    ScPpExpander *fresh = sc_pp_expander_new(p->diag->srcmgr, p->names, p->diag);
    for (size_t i = 0; i < t->op_count; ++i) {
        ScPpMacro m = t->ops[i];
        if (m.body == nullptr) {
            sc_pp_undef(fresh, m.name);
        } else {
            m.body = t->tokens + t->first_token[i];
            sc_pp_define(fresh, &m);
        }
    }
    (void)sc_pp_expand_line(fresh, line, count, &out);
    free(out.data);
    *p->diag = quiet;
    size_t made = t->token_count + count;
    while (sc_pp_expander_item(fresh, made) != nullptr) ++made;
    fprintf(query_file, "%zu", made - t->token_count - count);
    for (size_t i = t->token_count + count; i < made; ++i) {
        const ScPpToken *item = sc_pp_expander_item(fresh, i);
        fprintf(query_file, " %d %" PRIu32, item->token.kind, item->token.sym);
    }
    sc_pp_expander_free(fresh);
    fputc('\n', query_file);

    /* Every smaller budget stops it at another token. */
    static constexpr size_t ENOUGH = 100000;
    const size_t cost = answer(p, line, count, SC_DEFAULT_RECURSION_LIMIT, ENOUGH);
    const size_t budgets = cost < 48 ? cost : 48, depths = 4;
    fprintf(query_file, "%zu %d %zu", 2 + budgets + depths, SC_DEFAULT_RECURSION_LIMIT, ENOUGH);
    (void)answer(p, line, count, SC_DEFAULT_RECURSION_LIMIT, cost);
    fprintf(query_file, " %d %zu", SC_DEFAULT_RECURSION_LIMIT, cost);
    for (size_t left = 0; left < budgets; ++left) {
        (void)answer(p, line, count, SC_DEFAULT_RECURSION_LIMIT, left);
        fprintf(query_file, " %d %zu", SC_DEFAULT_RECURSION_LIMIT, left);
    }
    for (uint32_t depth = 0; depth < depths; ++depth) {
        (void)answer(p, line, count, depth, ENOUGH);
        fprintf(query_file, " %" PRIu32 " %zu", depth, ENOUGH);
    }
    fputc('\n', query_file);
    ++counts.queries;
}

/* ==== Sources ==== */

typedef struct World {
    ScArena arena;
    ScSourceManager sources;
    ScInterner names;
    ScDiagEngine diag;
    ScPpState pp;
    ScTokenVec tokens;
} World;

static void begin(World *w, const char *text, FILE *errors) {
    *w = (World){};
    has_unchecked_body = false;
    sc_arena_init(&w->arena, 1 << 12);
    sc_srcmgr_init(&w->sources);
    sc_intern_init(&w->names, &w->arena, 64);
    sc_diag_init(&w->diag, &w->sources, errors);
    w->diag.out = errors; /* None is stderr to sc_diag_init. */
    w->pp = (ScPpState){
        .srcmgr = &w->sources,
        .intern = &w->names,
        .diag = &w->diag,
        .defined = sc_intern(&w->names, "defined"),
        .va_args = sc_intern(&w->names, "__VA_ARGS__"),
        .va_opt = sc_intern(&w->names, "__VA_OPT__"),
    };
    w->pp.macros = pair_new(&w->sources, &w->names, &w->diag);
    const ScFileId file = sc_srcmgr_add_buffer(&w->sources, "text", text, strlen(text));
    REQUIRE(sc_lex_file(&w->sources, &w->names, &w->diag, file, &w->tokens));
}

static void end(World *w) {
    pair_free(w->pp.macros);
    sc_tokvec_destroy(&w->tokens);
    sc_intern_destroy(&w->names);
    sc_srcmgr_destroy(&w->sources);
    sc_arena_destroy(&w->arena);
}

/* Follows the directives and writes the other lines, expanded, with a space where a token
 * has one before it. The lines between two directives are one, as in pp.c. */
static bool run(World *w, FILE *out) {
    ScPpCondStack conditions = {};
    const ScToken *tokens = w->tokens.data;
    for (size_t at = 0; tokens[at].kind != SC_TOK_EOF;) {
        const bool directive = tokens[at].kind == SC_TOK_HASH && tokens[at].at_bol;
        const size_t first = directive ? ++at : at;
        do ++at;
        while (tokens[at].kind != SC_TOK_EOF && !(tokens[at].at_bol && (directive || tokens[at].kind == SC_TOK_HASH)));
        if (directive) {
            if (!sc_pp_process_directive(&w->pp, tokens[first].span.file_id, &conditions, tokens + first, at - first, nullptr)) return false;
            continue;
        }
        ScPpTokens expanded = {};
        const bool ok = pair_expand_line(w->pp.macros, tokens + first, at - first, &expanded);
        for (size_t i = 0; out != nullptr && i < expanded.len; ++i) {
            const ScPpSlice text = sc_pp_text(&w->sources, &expanded.data[i]);
            if (i != 0 && expanded.data[i].token.has_leading_space) fputc(' ', out);
            char *joined = malloc(text.len + 1);
            REQUIRE(joined != nullptr);
            fwrite(joined, 1, sc_pp_copy_text(joined, text), out);
            free(joined);
        }
        free(expanded.data);
        if (!ok) return false;
    }
    return true;
}

/* ==== Written cases ==== */

typedef struct Case {
    const char *source;
    const char *want; /* The expansion, or `!` and the message. */
} Case;

#define D "#define "
static const Case CASES[] = {
    /* Objects and functions. */
    { D "A 1\nA A;A", "1 1;1" }, { D "A\n<A> A;", "<> ;" }, { D "A (1 + 2)\nA*A", "(1 + 2)*(1 + 2)" },
    { D "A B\n" D "B C\n" D "C 7\nA", "7" }, { D "F() 1\nF() F( ) F", "1 1 F" }, { D "F(x) [x]\nF(1) F( 2 ) F (3) F", "[1] [2] [3] F" },
    { D "F(x) [x]\nF() F( )", "[] []" }, { D "F(x, y) y x\nF(1, 2) F(, 3) F(4, ) F(,)", "2 1 3 4" }, { D "F (x)\nF(1)", "(x)(1)" },
    { D "F(x) x\nF((1, 2)) F([) F(])", "(1, 2) [ ]" }, { D "F(x, y) x|y\nF((a, b), (c, (d, e)))", "(a, b)|(c, (d, e))" },
    { D "F(x) x x\nF(F(a))", "a a a a" }, { D "F(x) <x>\nF(\n1\n)\n2", "<1> 2" }, { D "int long\n" D "if(x) x\nint if(for)", "long for" },
    { D "A 1\n#undef A\nA", "A" }, { D "A 1\n" D "A 2\nA", "2" }, { D "A 1\n" D "B 2\n" D "C 3\n#undef A\nA B C", "A 2 3" },
    { D "A 1\n" D "B A\n#undef A\n" D "A 2\nB", "2" }, { "#undef A\nA", "A" }, { D "F(x) x\n" D "F x\nF(1)", "x(1)" },
    { D "A 1\n" D "B 2\n#undef B\n" D "A 3\nA B", "3 B" }, { D "auto 1\n" D "sc_bit_cast(x) <x>\nauto sc_bit_cast(int)", "1 <int>" },
    /* Rescanning. */
    { D "F(x) x+G\n" D "G(y) y-\nF(1)(2)", "1+2-" }, { D "F(x) x\n" D "G F\nG(5) G", "5 F" }, { D "E\n" D "F(x) x\nF E (1)", "F (1)" },
    { D "E\n" D "F(x) x\n" D "I(x) x\nI(F E (1))", "1" }, { D "F(x) x\n" D "L (\nF L 1)", "F ( 1)" }, { D "F(x) G x\n" D "G(y) y\nF((1))", "1" },
    { D "F(x) <x>\n" D "C a,b\nF(C)", "<a,b>" }, { D "F(x, y) <x|y>\n" D "C a,b\n" D "H(z) F(z)\nH(C)", "<a|b>" },
    /* Hide sets. */
    { D "A A\nA", "A" }, { D "A A + A\nA", "A + A" }, { D "A B\n" D "B A\nA B", "A B" }, { D "A B C\n" D "B A C\n" D "C A B\nA", "A A B A A C" },
    { D "F(x) F(x)\nF(F(1))", "F(F(1))" }, { D "F(x) x F\nF(1)(2)", "1 F(2)" }, { D "F(x) G(x)\n" D "G(x) F(x)\nF(1)", "F(1)" },
    { D "F(a) a*G\n" D "G(a) F(a)\nF(2)(9)", "2*9*G" }, { D "F(x) x\nF(F)(1)", "F(1)" }, { D "NIL(xxx) xxx\n" D "G_0(arg) NIL(G_1)(arg)\n" D "G_1(arg) NIL(arg)\nG_0(42)", "42" },
    { D "A(x) x\n" D "B A\n" D "C B\nC(C)(1)", "A(1)" }, { D "I(x) x\n" D "P Q\n" D "Q P\nI(P I(Q)) P", "P Q P" },
    { D "I(x) x\n" D "O o\n" D "S S\nI(O S O S O)", "o S o S o" }, { D "I(x, y) x y x\n" D "S S\nI(S, 1) I(S S, S) S", "S 1 S S S S S S S" },
    /* `#`. */
    { D "S(x) #x\nS(a) S( a  b ) S() S(\"q\\n\") S('\\\\')", "\"a\" \"a b\" \"\" \"\\\"q\\\\n\\\"\" \"'\\\\\\\\'\"" },
    { D "S(x) #x\n" D "A 1\nS(A) S(a,b)", "!wrong number of macro arguments" }, { D "S(x) # x\n" D "X(x) S(x)\n" D "A 1 + 2\nS(A) X(A)", "\"A\" \"1 + 2\"" },
    { D "S(...) #__VA_ARGS__\nS(a,b , c) S()", "\"a,b , c\" \"\"" }, { D "S(x) L#x\nS(a)", "L\"a\"" }, { D "A #x\nA", "#x" }, { D "F(x) #x#x\nF(1)", "\"1\"\"1\"" },
    { D "S(x) #x\n" D "E\n" D "X(x) S(x)\nS(a E b) X(a E b) X(a E) X(E a)", "\"a E b\" \"a b\" \"a\" \"a\"" },
    { D "S(x) #x\n" D "E\n" D "X(x) S(x)\nX(a E+E b)", "\"a + b\"" },
    /* `##`. */
    { D "C(a, b) a##b\nC(x, y) C(1, 2) C(, z) C(z, ) C(,)", "xy 12 z z" }, { D "C(a, b) a ## b\nC(<, <=) C(-, >) C(1, .5e3)", "<<= -> 1.5e3" },
    { D "C(a, b, c) a##b##c\nC(1, 2, 3) C(, 2, 3) C(1, , 3) C(, , 3) C(., ., .)", "123 23 13 3 ..." },
    { D "C(a, b) a##b\nC(., .)", ".." }, { D "C(a, b) a##b\nC(/, /)", "!'##' must produce a single valid token" },
    { D "C(a, b) a##b\nC(+, ;) 1", "!'##' must produce a single valid token" }, { D "C(a, b) a##b\n" D "AB 9\n" D "A x\nC(A, B) C(A c, d A)", "9 x cd x" },
    { D "O a ## b\nO", "ab" }, { D "O a ## b ## c d ## e\nO", "abc de" }, { D "H # ## #\nH", "##" }, { D "C(a, b) a##b\n" D "H C(#, #)\n" D "K(x) 1 x 2\nK(H)", "1 ## 2" },
    { D "C(a) a ## ## a\nC(1)", "!'##' requires tokens on both sides" }, { D "C(a) a ## __VA\nC(x)", "x__VA" }, { D "C(a, b) a##b\n" D "xy C(x, y)\nxy", "xy" },
    { D "C(a, b) a##b\n" D "X C(1e, +)\n" D "Y(x) Z(x)\n" D "Z(x) #x\nY(X)", "\"1e+\"" }, { D "C(a, b) a##b\nC(C, C)(1, 2) C(C (1, 2) 4, 3)", "CC(1, 2) C (1, 2) 43" },
    { D "I(x) x\n" D "S S x\n" D "C(a, b) a##b\nI(C(S, S)) I(I(C(I, )(2)))", "SS 2" }, { D "C(a, b) <a##b>\nC( x , y ) C(a b, c d)", "<xy> <a bc d>" },
    /* The hide set of a joined token has the names that both sides have. */
    { D "C(a, b) a##b\n" D "JK(x) x C(J,\nJK(1) K)(2) K)", "1 2 JK" }, { D "C(a, b) a##b\n" D "M C(J,\n" D "N M K)\n" D "JK N 1\nN", "N 1" },
    { D "C(a, c, b, d) a##b c##d\n" D "M C(J, J,\n" D "N M K, K)\nN", "JK JK" },
    /* `...` and __VA_OPT__. */
    { D "V(...) <__VA_ARGS__>\nV() V(1) V(1,2 , 3) V((a, b))", "<> <1> <1,2 , 3> <(a, b)>" }, { D "V(x, ...) x:__VA_ARGS__;\nV(1) V(1,) V(1, 2, 3)", "1:; 1:; 1:2, 3;" },
    { D "V(f, ...) f(1 __VA_OPT__(,) __VA_ARGS__)\nV(p) V(p,) V(p, 2) V(p, 2, 3)", "p(1 ) p(1 ) p(1 , 2) p(1 , 2, 3)" }, { D "V(...) a __VA_OPT__(b)c\nV() V(1)", "a c a bc" },
    { D "V(...) __VA_OPT__(__VA_ARGS__ + __VA_ARGS__)\n" D "A 5\nV(A)", "5 + 5" }, { D "E\n" D "V(...) <__VA_OPT__(x)>\nV(E) V(E E) V(E 1)", "<> <> <x>" },
    { D "V(...) a##__VA_OPT__(b)\nV() V(1)", "a ab" }, { D "V(...) __VA_OPT__(b)##a\nV() V(1)", "a ba" }, { D "V(x, ...) x##__VA_OPT__(b c)##x\nV(1) V(1, 2)", "11 1b c1" },
    { D "V(x, ...) x##__VA_OPT__(b c)##x\nV(p) V(p, 2)", "pp pb cp" }, { D "V(...) __VA_OPT__(a##b)\nV(1)", "ab" }, { D "V(...) __VA_OPT__(a##)\nV(1)", "!'##' requires tokens on both sides" },
    { D "V(...) __VA_OPT__(## a)\nV(1)", "!'##' requires tokens on both sides" }, { D "V(x, ...) __VA_OPT__(x##x)\nV(, 1) V(2, 1)", "22" },
    { D "V(...) #__VA_OPT__(a  __VA_ARGS__ b)\nV() V(1 , 2)", "\"\" \"a 1 , 2 b\"" }, { D "V(...) # __VA_OPT__()\nV() V(1)", "\"\" \"\"" },
    { D "V(x, ...) __VA_OPT__(#x #__VA_ARGS__)\nV(a, b, c)", "\"a\" \"b, c\"" }, { D "V(x, ...) #__VA_OPT__(#x x##x)\nV(a, b)", "\"\\\"a\\\" aa\"" },
    { D "E\n" D "V(...) #__VA_OPT__(a __VA_ARGS__ E b) <__VA_OPT__( )>\nV(1 E)", "\"a 1 E b\" <>" }, { D "V(...) __VA_OPT__((a)(b))\nV(1)", "(a)(b)" },
    { D "V(...) #__VA_ARGS__ ## 1\nV(a)", "!'##' must produce a single valid token" }, { D "V(x, ...) V2(__VA_ARGS__)\n" D "V2(x, ...) x __VA_OPT__(V(__VA_ARGS__))\nV(1, 2, 3, 4)", "2 V(3, 4)" },
    { D "V(...) __VA_OPT__(a)\n" D "B(x, y) x##y\nV(B(+, ;))", "!'##' must produce a single valid token" },
    { D "V(...) a __VA_OPT__(## b)\nV(1)", "!'##' requires tokens on both sides" },
    /* Space after an ending that is empty. */
    { D "E\n" D "F(x) x\n" D "S(x) #x\n" D "X(x) S(x)\nX(<F()  b>) X(<F() E E b>) X(<E>) X(< E>)", "\"< b>\" \"< b>\" \"<>\" \"< >\"" },
    { D "E\n" D "F(x) x E\n[F(1)] [F(1) 2] [F() 3] [ F()4]", "[1 ] [1 2] [ 3] [ 4]" }, { D "V(...) a __VA_OPT__()\n[V(1)] [V()]", "[a ] [a ]" },
    /* Calls that are wrong or never end. The first error is the one reported. */
    { D "F(x) x\nF(1", "!unterminated function-like macro invocation" }, { D "F(x) x\nF(", "!unterminated function-like macro invocation" }, { D "F(x) x\nF((1)", "!unterminated function-like macro invocation" },
    { D "F(x) x\n" D "G F(1\nG) G", "!unterminated function-like macro invocation" }, { D "F(x) x\n" D "G F(1\nG)", "1" }, { D "F(x) x\nF(1, 2)", "!wrong number of macro arguments" }, { D "F(x, y) x\nF(1)", "!wrong number of macro arguments" },
    { D "F(x, y) x\nF()", "!wrong number of macro arguments" }, { D "F() 1\nF(1)", "!wrong number of macro arguments" }, { D "F() 1\nF(,)", "!wrong number of macro arguments" },
    { D "V(x, y, ...) x\nV(1)", "!wrong number of macro arguments" }, { D "F(x) x\nF(1, 2", "!wrong number of macro arguments" }, { D "F() 1\nF(1", "!unterminated function-like macro invocation" },
    { D "C(a, b) a##b\n" D "F(x) x x HASH z\nF(C(+, ;))", "!'##' must produce a single valid token" }, { D "C(a, b) a##b\n" D "F(x, y) x x\nF(1, C(+, ;))", "1 1" },
    { D "C(a, b) a##b\n" D "F(x) 1\nF(C(+, ;)) F(F(1, 2))", "1 1" }, { D "C(a, b) a##b\n" D "F(x) #x\nF(C(+, ;))", "\"C(+, ;)\"" },
    { D "F(x) HASH z x\n" D "G(y) y\nF(G())", "!'#' requires a macro parameter" }, { D "F(x) x HASH z\n" D "G(y) y\nF(G(1, 2))", "!wrong number of macro arguments" },
    /* A body that breaks a rule is refused where it is defined, used or not. */
    { D "F(x) # y\n1", "!'#' requires a macro parameter" }, { D "F(x) x #\n1", "!'#' requires a macro parameter" }, { D "F() #x\n1", "!'#' requires a macro parameter" },
    { D "F(x) # \"x\"\n1", "!'#' requires a macro parameter" }, { D "F(x) x ## # y\n1", "!'#' requires a macro parameter" }, { D "F(x) ## #x\n1", "!'##' requires tokens on both sides" },
    { D "V(...) __VA_OPT__(#)\n1", "!'#' requires a macro parameter" }, { D "V(...) __VA_OPT__(a #b)\n1", "!'#' requires a macro parameter" },
    { D "V(...) __VA_OPT__ a\n1", "!expected '(' after __VA_OPT__" }, { D "V(...) __VA_OPT__\n1", "!expected '(' after __VA_OPT__" }, { D "V(...) #__VA_OPT__\n1", "!expected '(' after __VA_OPT__" },
    { D "V(...) __VA_OPT__((a)\n1", "!unterminated __VA_OPT__" }, { D "V(...) __VA_OPT__(a) __VA_OPT__(\n1", "!unterminated __VA_OPT__" },
    { D "V(...) __VA_OPT__(__VA_OPT__(a))\n1", "!__VA_OPT__ cannot contain another __VA_OPT__" }, { D "V(...) __VA_OPT__(a (#__VA_OPT__()))\n1", "!__VA_OPT__ cannot contain another __VA_OPT__" },
    { D "V(...) __VA_OPT__(## a)\n1", "!'##' requires tokens on both sides" }, { D "V(...) __VA_OPT__(a ##)\n1", "!'##' requires tokens on both sides" }, { D "V(...) __VA_OPT__(##)\n1", "!'##' requires tokens on both sides" },
    { D "F(x) x\n" D "F(x) #y\nF(1)", "!'#' requires a macro parameter" }, { "#if 0\n" D "F(x) #y\n#endif\n1", "1" },
    /* Digraphs keep their spelling. */
    { "%:define S(x) %:x\nS(<: :> %:%: #)", "\"<: :> %:%: #\"" }, { "%:define C(a, b) a%:%:b\nC(<, :) C(%:, %:) C(x, y)", "<: %:%: xy" }, { D "F(x) %:y\n1", "!'#' requires a macro parameter" },
    /* An operator goes on after a line splice, which `#` does not spell. */
    { D "C(a, b) a#\\\n#b\nC(x, y)", "xy" }, { "%\\\n:define C(a, b) a%:\\\n%\\\n\\\n:b\nC(1, 2)", "12" }, { D "F(x) #\\\n\\\nx\nF(1)", "\"1\"" },
    { D "S(x) #x\nS(a&\\\n&b <\\\n: +\\\n = -\\\n)", "\"a&&b <: + = -\"" }, { D "S(x) #x\nS(\"a\\\nb\")", "\"\\\"ab\\\"\"" },
    { D "C(a, b) a##b\n" D "S(x) #x\n" D "X(x) S(x)\nX(C(<\\\n<, =))", "\"<<=\"" },
    /* So do names, numbers, strings, characters and comments, also where lines end in CR LF. */
    { "#def\\\nine A\\\nB 1\\\n2\nA\\\nB AB", "12 12" }, { D "S(x) #x\nS(a\\\nb 1\\\n.\\\n5 'c\\\n' \"\\\\\nn\")", "\"ab 1.5 'c' \\\"\\\\n\\\"\"" },
    { D "C(a, b) a##b\nC(1\\\n2, 3\\\n4) C(x\\\ny, z)", "1234 xyz" }, { D "C(a, b) a##b\nC(1e\\\n, +\\\n1)", "1e+1" },
    { D "C(a, b) a##b\n" D "S(x) #x\n" D "X(x) S(x)\nX(C(0\\\nx, \\\n1\\\n.))", "\"0x1.\"" },
    { "// a \\\nb\nc", "c" }, { "/\\\n/ a\nb /\\\n* c *\\\n/ d", "b d" },
    { D "A \\\r\n 1\\\r\n2\r\nA", "12" }, { D "S(x) #x\r\nS(a\\\r\nb \"c\\\r\nd\")\r\n", "\"ab \\\"cd\\\"\"" },
    /* C has no token of two brackets. */
    { D "C(a, b) a##b\nC([, [)", "!'##' must produce a single valid token" }, { D "C(a, b) a##b\nC(], :>)", "!'##' must produce a single valid token" },
    { D "C(a, b) a##b\nC(<:, <:)", "!'##' must produce a single valid token" }, { D "C(a, b) a##b\nC([[, ) C(, ]])", "[[ ]]" },
    /* What looks like such a body and is not. */
    { D "A # b #\nA", "# b #" }, { D "F(int) #int\nF(1)", "\"1\"" }, { D "V(...) __VA_OPT__(a) __VA_OPT__(b) ## __VA_OPT__(c)\nV(1)", "a bc" },
    { D "V(...) __VA_OPT__((a ## b) (## c))\nV(1)", "!'##' must produce a single valid token" }, { D "V(...) [__VA_OPT__()##__VA_OPT__()]\nV(1)", "[]" },
    /* The expander has the same rules, which it finds in this order. */
    { D "F(x) HASH y\nF(1)", "!'#' requires a macro parameter" }, { D "F(x) x HASH\nF(1)", "!'#' requires a macro parameter" }, { D "F(x) x HASH\n1", "1" },
    { D "V(...) OPT a\nV(1)", "!expected '(' after __VA_OPT__" }, { D "V(...) OPT\nV()", "!expected '(' after __VA_OPT__" },
    { D "V(...) OPT((a)\nV()", "!unterminated __VA_OPT__" }, { D "V(...) OPT(OPT(a))\nV()", "!__VA_OPT__ cannot contain another __VA_OPT__" },
    { D "V(...) OPT(a##)\nV(1)", "!'##' requires tokens on both sides" }, { D "V(...) a OPT(## b)\nV(1)", "!'##' requires tokens on both sides" },
};
static constexpr size_t CASE_COUNT = sizeof CASES / sizeof *CASES;

static void run_cases(void) {
    for (size_t i = 0; i < CASE_COUNT; ++i, ++counts.cases) {
        const Case *c = &CASES[i];
        World w;
        Blob got = {}, said = {};
        FILE *out = open_memstream(&got.data, &got.size), *errors = open_memstream(&said.data, &said.size);
        REQUIRE(out != nullptr && errors != nullptr);
        begin(&w, c->source, errors);
        const bool ok = run(&w, out);
        end(&w);
        REQUIRE(fclose(out) == 0 && fclose(errors) == 0);
        const bool right = c->want[0] == '!' ? !ok && strstr(said.data, c->want + 1) != nullptr : ok && strcmp(got.data, c->want) == 0;
        if (!right) fprintf(stderr, "%s\nwanted %s\ngot    %s\n%s", c->source, c->want, got.data, said.data);
        REQUIRE(right);
        free(got.data);
        free(said.data);
    }
}

/* ==== Random macros ==== */

typedef struct Text {
    char data[1 << 15];
    size_t len;
    uint64_t state;
    bool write_unchecked; /* Its bodies have HASH and OPT for `#` and __VA_OPT__. */
} Text;

static unsigned pick(Text *t, unsigned count) { /* SplitMix64 */
    uint64_t z = t->state += 0x9e3779b97f4a7c15;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9;
    z = (z ^ (z >> 27)) * 0x94d049bb133111eb;
    return (unsigned)((z ^ (z >> 31)) % count);
}

static void put(Text *t, const char *text) {
    const size_t len = strlen(text);
    REQUIRE(len < sizeof t->data - t->len);
    memcpy(t->data + t->len, text, len + 1);
    t->len += len;
}

typedef enum Shape { LINE, OBJECT, ONE, TWO, REST, ONE_AND_REST } Shape;
static const struct { const char *name, *head; Shape shape; unsigned args; } MACROS[] = {
    { "O", "O", OBJECT, 0 }, { "P", "P", OBJECT, 0 }, { "Q", "Q", OBJECT, 0 }, { "F", "F(x)", ONE, 1 },
    { "G", "G(x, y)", TWO, 2 }, { "V", "V(...)", REST, 3 }, { "W", "W(x, ...)", ONE_AND_REST, 3 },
};
static constexpr size_t MACRO_COUNT = sizeof MACROS / sizeof *MACROS;

static const char *random_param(Text *t, Shape shape) {
    return shape == REST ? "__VA_ARGS__" : shape == ONE || pick(t, 2) ? "x" : shape == TWO ? "y" : "__VA_ARGS__";
}

static void random_tokens(Text *t, Shape shape, unsigned depth) {
    static const char *const ATOMS[] = { "a", "b", "1", "2", "\"s\"", "+", "-", "x1", " 'c'", "<", "=", ".", "\"q\\n\"", "if" };
    const bool has_params = shape >= ONE;
    for (unsigned n = 1 + pick(t, depth == 0 ? 4 : 2); n > 0; --n) {
        if (pick(t, 3)) put(t, " ");
        switch (pick(t, has_params ? 14 : 7)) {
            case 0: case 1: case 2: put(t, ATOMS[pick(t, sizeof ATOMS / sizeof *ATOMS)]); break;
            case 3: put(t, MACROS[pick(t, MACRO_COUNT)].name); put(t, " "); break;
            case 4: case 5: {
                const unsigned m = pick(t, MACRO_COUNT);
                put(t, MACROS[m].name);
                if (MACROS[m].args == 0) break;
                put(t, pick(t, 4) ? "(" : " (");
                const unsigned args = pick(t, 24) == 0 ? pick(t, 4) : MACROS[m].args < 3 ? MACROS[m].args : 1 + pick(t, 3);
                for (unsigned a = 0; a < args; ++a) {
                    if (a != 0) put(t, ",");
                    if (pick(t, 5) && depth < (shape == LINE ? 2 : 1)) random_tokens(t, shape, depth + 1);
                    else if (pick(t, 2)) put(t, has_params ? random_param(t, shape) : "b");
                }
                if (pick(t, 60)) put(t, ")");
                break;
            }
            case 6: put(t, pick(t, 40) ? "(a)" : "("); break;
            case 7: case 8: put(t, " "); put(t, random_param(t, shape)); put(t, " "); break;
            case 9: put(t, t->write_unchecked ? " HASH " : " #"); put(t, pick(t, 40) ? random_param(t, shape) : "z"); put(t, " "); break;
            case 10: case 11:
                put(t, pick(t, 2) ? " a" : " "); put(t, pick(t, 3) ? random_param(t, shape) : "b");
                put(t, pick(t, 2) ? "##" : " ## "); put(t, pick(t, 3) ? random_param(t, shape) : "1"); put(t, " ");
                break;
            case 12:
                if (shape >= REST && (depth == 0 || pick(t, 30) == 0)) {
                    const bool string = pick(t, 4) == 0, joined = !string && pick(t, 4) == 0;
                    put(t, string ? t->write_unchecked ? " HASH " : "#" : joined ? "a##" : " ");
                    put(t, t->write_unchecked ? "OPT(" : "__VA_OPT__(");
                    random_tokens(t, shape, 1);
                    put(t, pick(t, 40) ? ")" : "");
                    put(t, pick(t, 4) ? " " : "##b ");
                    break;
                }
                [[fallthrough]];
            default: put(t, " b "); break;
        }
    }
}

/* Definitions that cannot be read are errors of pp.c, and the case ends there. */
static void run_random(size_t count, FILE *queries, FILE *answers) {
    Text t = { .state = 12 };
    for (; counts.random < count; ++counts.random) {
        t.len = 0;
        t.write_unchecked = counts.random % 2 == 0;
        for (size_t m = 0; m < MACRO_COUNT; ++m) {
            put(&t, D);
            put(&t, MACROS[m].head);
            put(&t, " ");
            random_tokens(&t, MACROS[m].shape, 0);
            put(&t, "\n");
        }
        if (pick(&t, 8) == 0) put(&t, "#undef O\n#undef F\n" D "O 3\n");
        random_tokens(&t, LINE, 0);
        random_tokens(&t, LINE, 0);
        put(&t, "\n");
        const bool ask = counts.random % 100 == 0;
        query_file = ask ? queries : nullptr;
        answer_file = ask ? answers : nullptr;
        World w;
        begin(&w, t.data, nullptr);
        (void)run(&w, nullptr);
        end(&w);
    }
    query_file = answer_file = nullptr;
}

/* ==== Limits ==== */

/* Runs a source, both expanders at once, and requires how it ends. */
static size_t expect(const char *source, uint32_t max_depth, const char *message) {
    World w;
    Blob said = {};
    FILE *errors = open_memstream(&said.data, &said.size);
    REQUIRE(errors != nullptr);
    begin(&w, source, errors);
    w.diag.recursion_limit = max_depth;
    const bool ok = run(&w, nullptr);
    const size_t work = sc_pp_expansion_work(((Pair *)w.pp.macros)->shipped);
    end(&w);
    REQUIRE(fclose(errors) == 0);
    if (ok != (message == nullptr)) fprintf(stderr, "%.300s\n%s", source, said.data);
    REQUIRE(ok == (message == nullptr) && (ok || strstr(said.data, message) != nullptr));
    free(said.data);
    ++counts.limits;
    return work;
}

static void repeat(FILE *out, const char *text, size_t times) {
    for (size_t i = 0; i < times; ++i) fputs(text, out);
}

/* The last line has this much of the budget left. */
static char *spend(size_t left, const char *last) {
    Blob text = {};
    FILE *out = open_memstream(&text.data, &text.size);
    REQUIRE(out != nullptr && left <= 1001);
    fputs(D "B", out);
    repeat(out, " x", 1000);
    fputs("\n" D "R", out);
    repeat(out, " x", 1001 - left); /* A call costs one more than its tokens. */
    fprintf(out, "\n%s\n", last);
    REQUIRE(fclose(out) == 0);
    return text.data;
}

static void run_limits(void) {
    /* 998 calls of B and one of R leave what the rest may cost. */
    static const char REST[] = D "F(x, ...) #x x##b __VA_OPT__(<x> __VA_ARGS__)\n" D "G(x) x x\n";
    static const char LINE_[] = "F(a c, G(1) d, G(G(2)))";
    char source[4096];
    snprintf(source, sizeof source, "%s%s\n", REST, LINE_);
    const size_t cost = expect(source, SC_DEFAULT_RECURSION_LIMIT, nullptr);
    REQUIRE(cost > 20 && cost < 100);
    static const size_t SHORT[] = { 0, 1, 7, 16 };
    for (size_t i = 0; i < sizeof SHORT / sizeof *SHORT; ++i) {
        Blob last = {};
        FILE *out = open_memstream(&last.data, &last.size);
        REQUIRE(out != nullptr);
        fputs(REST, out);
        repeat(out, "B ", 998);
        fprintf(out, "R\n#undef x\n%s\n", LINE_);
        REQUIRE(fclose(out) == 0);
        char *text = spend(cost - SHORT[i], last.data);
        const size_t work = expect(text, SC_DEFAULT_RECURSION_LIMIT, SHORT[i] == 0 ? nullptr : "macro expansion exceeds the preprocessing token limit");
        REQUIRE(work == SC_PP_MAX_EXPANSION_WORK);
        free(text);
        free(last.data);
    }

    /* The longest spellings of `#` and `##`. */
    static constexpr size_t MOST = SC_PP_MAX_GENERATED_SPELLING;
    for (size_t len = MOST - 2; len <= MOST + 1; ++len) for (int pastes = 0; pastes < 2; ++pastes) {
        char *text = malloc(len + 200);
        REQUIRE(text != nullptr);
        const int head = sprintf(text, pastes ? D "C(a, b) a##b\nC(" : D "S(a) #a\nS(");
        memset(text + head, 'n', len);
        strcpy(text + head + len, pastes ? ", x)\n" : ")\n");
        if (pastes) expect(text, SC_DEFAULT_RECURSION_LIMIT, len < MOST ? nullptr : "token pasting exceeds the generated spelling limit");
        else expect(text, SC_DEFAULT_RECURSION_LIMIT, len < MOST ? nullptr : "stringification exceeds the generated spelling limit");
        free(text);
    }

    /* All spellings together. 21 long strings, which take three bytes for each of their characters
     * and seven more, leave room for one more join or string of a known length. */
    static constexpr size_t LONG = MOST - 1, STRINGS = SC_PP_MAX_GENERATED_TOTAL / (3 * LONG + 7);
    static constexpr size_t LEFT = SC_PP_MAX_GENERATED_TOTAL - STRINGS * (3 * LONG + 7), JOINED = LEFT - 1, STRING = (LEFT - 7) / 3;
    static_assert(JOINED < MOST && 3 * STRING + 7 == LEFT);
    for (size_t over = 0; over < 2; ++over) for (int pastes = 0; pastes < 2; ++pastes) {
        const size_t len = (pastes ? JOINED - 1 : STRING) + over;
        char *text = malloc(LONG + len + 200);
        REQUIRE(text != nullptr);
        int at = sprintf(text, D "C(a, b) a##b\n" D "S(a) #a\n" D "X(a) S(a)\n" D "A ");
        memset(text + at, 'n', LONG);
        at += (int)LONG;
        text[at++] = '\n';
        for (size_t i = 0; i < STRINGS; ++i) at += sprintf(text + at, "X(A)");
        at += sprintf(text + at, pastes ? "C(" : "S(");
        memset(text + at, 'n', len);
        strcpy(text + at + len, pastes ? ", x)\n" : ")\n");
        expect(text, SC_DEFAULT_RECURSION_LIMIT, over == 0 ? nullptr : "macro expansion exceeds the generated text limit");
        free(text);
    }

    /* Calls nested in arguments, around each limit. */
    static const uint32_t DEPTHS[] = { 1, 2, 7, SC_DEFAULT_RECURSION_LIMIT, SC_MAX_RECURSION_LIMIT };
    for (size_t i = 0; i < sizeof DEPTHS / sizeof *DEPTHS; ++i) for (uint32_t depth = DEPTHS[i] - 1; depth <= DEPTHS[i] + 1; ++depth) {
        char text[4096] = D "F(x) x\n";
        for (uint32_t k = 0; k < depth; ++k) strcat(text, "F(");
        strcat(text, "1");
        for (uint32_t k = 0; k < depth; ++k) strcat(text, ")");
        strcat(text, "\n");
        /* The innermost argument has no call, but it is expanded too. */
        expect(text, DEPTHS[i], depth <= DEPTHS[i] ? nullptr : "recursion");
    }

    /* Every array grows: a long argument, many of them, nested ones and long hide sets. */
    Blob big = {};
    FILE *out = open_memstream(&big.data, &big.size);
    REQUIRE(out != nullptr);
    fputs(D "I(x) x\n" D "T(x) I(x) I(x)\n" D "M(p0", out);
    for (size_t i = 1; i < 3000; ++i) fprintf(out, ", p%zu", i);
    fputs(") p2999 p0 #p1500 p7##p8\n" D "H0(x) x\n", out);
    for (size_t i = 1; i <= 300; ++i) fprintf(out, D "H%zu(x) H%zu(x)\n", i, i - 1);
    fputs("T(T(", out);
    repeat(out, "a I b ", 4000);
    fputs(")) M(0", out);
    for (size_t i = 1; i < 3000; ++i) fprintf(out, ", %zu", i);
    fputs(") H300(", out); /* The deep chain, with other hide sets among the plain tokens. */
    for (size_t i = 0; i < 1000; ++i) fprintf(out, i % 100 == 99 ? "H7 " : "%zu ", i);
    fputs(")\n", out);
    REQUIRE(fclose(out) == 0);
    expect(big.data, SC_DEFAULT_RECURSION_LIMIT, nullptr);
    free(big.data);
}

/* ==== The files of the repository ==== */

static void compare_file(const char *path) {
    static const char *const INCLUDES[] = { "src", "include", "stdlib", "tests" };
    World w = {};
    has_unchecked_body = false;
    sc_arena_init(&w.arena, 1 << 16);
    sc_srcmgr_init(&w.sources);
    sc_intern_init(&w.names, &w.arena, 64);
    sc_diag_init(&w.diag, &w.sources, nullptr);
    w.diag.out = nullptr;
    const ScFileId file = sc_srcmgr_load_file(&w.sources, path);
    REQUIRE(file != SC_FILE_NONE);
    const ScPpOptions options = { .include_dirs = INCLUDES, .include_dir_count = sizeof INCLUDES / sizeof *INCLUDES };
    /* Some are wrong on purpose, and some are C that the lexer refuses. */
    (void)pair_preprocess_file(&w.arena, &w.sources, &w.names, &w.diag, file, &options, &w.tokens);
    sc_tokvec_destroy(&w.tokens);
    sc_intern_destroy(&w.names);
    sc_srcmgr_destroy(&w.sources);
    sc_arena_destroy(&w.arena);
    ++counts.files;
}

/* The .sc and .c files under a directory, with what they include. */
static void compare_directory(const char *path) {
    DIR *directory = opendir(path);
    REQUIRE(directory != nullptr);
    for (const struct dirent *entry; (entry = readdir(directory)) != nullptr;) {
        if (entry->d_name[0] == '.') continue;
        char name[1024];
        const int n = snprintf(name, sizeof name, "%s/%s", path, entry->d_name);
        REQUIRE(n > 0 && (size_t)n < sizeof name);
        struct stat info;
        REQUIRE(lstat(name, &info) == 0);
        const char *dot = strrchr(entry->d_name, '.');
        if (S_ISDIR(info.st_mode)) compare_directory(name);
        else if (S_ISREG(info.st_mode) && dot != nullptr && (strcmp(dot, ".sc") == 0 || strcmp(dot, ".c") == 0)) compare_file(name);
    }
    REQUIRE(closedir(directory) == 0);
}

/* ==== Entry point ==== */

PpExpandCounts selfhost_pp_expand_cases(FILE *queries, FILE *answers) {
    query_file = queries;
    answer_file = answers;
    run_cases();
    query_file = answer_file = nullptr;
    run_limits();
    run_random(30000, queries, answers);
    static const char *const ROOTS[] = { "src", "stdlib", "tests", "tools", "verification", "docs" };
    for (size_t i = 0; i < sizeof ROOTS / sizeof *ROOTS; ++i) compare_directory(ROOTS[i]);
    for (size_t i = 0; i < MESSAGE_COUNT; ++i) {
        if (MESSAGES[i] == nullptr) continue;
        if (!seen[i]) fprintf(stderr, "no case for: %s\n", MESSAGES[i]);
        REQUIRE(seen[i]);
        ++counts.messages;
    }
    return counts;
}

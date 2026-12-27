/*
 * The C API of pp_expand.h over the Safe C23 expander in pp_expand.sc. This file keeps the
 * tokens and the arrays that the module works in, spells what `#` and `##` make, and
 * reports errors.
 *
 * build/safec23 links this file. Stage 0 links pp_expand.c.
 */

#include "front/pp_expand_host.h"
#include "front/lex.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAME(name) static_assert((int)PM_##name == (int)SC_TOK_##name)
SAME(EOF); SAME(IDENT); SAME(KW_AUTO); SAME(KW_BIT_CAST); SAME(LPAREN); SAME(RPAREN); SAME(COMMA); SAME(HASH); SAME(HASH2);
#undef SAME
static_assert(sizeof(enum PmKind) == sizeof(ScTokKind) && sizeof(((struct PmToken){}).name) == sizeof(ScSymId));

struct ScPpExpander {
    const ScSourceManager *srcmgr;
    ScInterner *intern;
    ScDiagEngine *diag;
    ScArena text; /* What `#`, `##` and sc_pp_define_int spelled. It only grows. */

    /* What the module's tokens stand for. The first tables.tokens.len are those of the
     * macros, also of macros that are gone. Then come the line being expanded and what was
     * made for it. */
    ScPpToken *items;
    size_t item_count, item_cap;

    /* The lengths of macros, tokens and params are what is in use, and these are the
     * lengths of the arrays. The other arrays are as long as their slices. */
    struct PmTables tables;
    struct PmMacro *macros;
    struct PmToken *tokens;
    uint32_t *params;
    size_t macro_cap, token_cap, param_cap;

    size_t work;
    size_t generated_total; /* Bytes that `#` and `##` took. */
    ScSymId va_args, va_opt;
    ScPpWatchFn watch;
    void *watch_context;
};

/* An array with room for `need` elements, and the first ones of the old one. */
static void *grow(void *old, size_t *cap, size_t need, size_t size) {
    if (need <= *cap) return old;
    size_t wanted = *cap < 32 ? 32 : *cap;
    while (wanted < need) {
        if (wanted > SIZE_MAX / 2) abort();
        wanted *= 2;
    }
    void *data = wanted > SIZE_MAX / size ? nullptr : realloc(old, wanted * size);
    if (data == nullptr) abort();
    *cap = wanted;
    return data;
}

static char *text_room(ScPpExpander *pp, size_t size) {
    return sc_arena_alloc_aligned(&pp->text, size, alignof(char));
}

/* Returns its number. */
static size_t add_item(ScPpExpander *pp, ScPpToken item) {
    pp->items = grow(pp->items, &pp->item_cap, pp->item_count + 1, sizeof *pp->items);
    pp->items[pp->item_count] = item;
    return pp->item_count++;
}

static struct PmToken token_of(size_t at, const ScToken *token) {
    return (struct PmToken){
        .what = at, .where = at, .name = token->sym, .kind = (enum PmKind)token->kind, .space = token->has_leading_space,
    };
}

ScPpExpander *sc_pp_expander_new(const ScSourceManager *srcmgr, ScInterner *intern, ScDiagEngine *diag) {
    ScPpExpander *pp = malloc(sizeof *pp);
    if (pp == nullptr) abort();
    *pp = (ScPpExpander){
        .srcmgr = srcmgr,
        .intern = intern,
        .diag = diag,
        .va_args = sc_intern(intern, "__VA_ARGS__"),
        .va_opt = sc_intern(intern, "__VA_OPT__"),
    };
    sc_arena_init(&pp->text, 0);
    return pp;
}

void sc_pp_expander_free(ScPpExpander *pp) {
    sc_arena_destroy(&pp->text);
    free(pp->items);
    free(pp->macros);
    free(pp->tokens);
    free(pp->params);
    free(pp->tables.input.ptr);
    free(pp->tables.work.ptr);
    free(pp->tables.body.ptr);
    free(pp->tables.hides.ptr);
    free(pp->tables.args.ptr);
    free(pp->tables.frames.ptr);
    free(pp);
}

void sc_pp_expander_watch(ScPpExpander *pp, ScPpWatchFn watch, void *context) {
    pp->watch = watch;
    pp->watch_context = context;
}

const ScPpToken *sc_pp_expander_item(const ScPpExpander *pp, size_t at) {
    return at < pp->item_count ? &pp->items[at] : nullptr;
}

/* ==== The table ==== */

/* `spelling` is null unless the only token of the macro is one that no source has. */
static void define(ScPpExpander *pp, const ScPpMacro *macro, ScPpSlice spelling) {
    struct PmTables *t = &pp->tables;
    const size_t first_param = t->params.len, first_token = t->tokens.len;
    pp->params = grow(pp->params, &pp->param_cap, first_param + macro->param_count, sizeof *pp->params);
    for (size_t p = 0; p < macro->param_count; ++p) pp->params[first_param + p] = macro->params[2 * p].sym;
    pp->tokens = grow(pp->tokens, &pp->token_cap, first_token + macro->body_len, sizeof *pp->tokens);
    pp->item_count = first_token; /* The last line is over. */
    for (size_t i = 0; i < macro->body_len; ++i) {
        const ScToken *token = &macro->body[i];
        const size_t at = add_item(pp, (ScPpToken){ .token = *token, .spelling = token->span, .generated = spelling });
        pp->tokens[at] = token_of(at, token);
    }
    pp->macros = grow(pp->macros, &pp->macro_cap, t->macros.len + 1, sizeof *pp->macros);
    const size_t count = sc_pp_expand_core_define((sc_slice_struct_PmMacro){ .ptr = pp->macros, .len = pp->macro_cap }, t->macros.len,
                                                  (struct PmMacro){ .first_param = first_param,
                                                                    .param_count = macro->param_count,
                                                                    .first_token = first_token,
                                                                    .token_count = macro->body_len,
                                                                    .name = macro->name,
                                                                    .function_like = macro->function_like,
                                                                    .variadic = macro->variadic });
    t->macros = (sc_slice_c_struct_PmMacro){ .ptr = pp->macros, .len = count };
    t->tokens = (sc_slice_c_struct_PmToken){ .ptr = pp->tokens, .len = first_token + macro->body_len };
    t->params = (sc_slice_c_uint32_t){ .ptr = pp->params, .len = first_param + macro->param_count };
}

void sc_pp_define(ScPpExpander *pp, const ScPpMacro *macro) {
    define(pp, macro, (ScPpSlice){});
}

void sc_pp_define_int(ScPpExpander *pp, const char *name, uint64_t value) {
    char digits[21];
    const size_t len = (size_t)snprintf(digits, sizeof digits, "%llu", (unsigned long long)value);
    char *text = text_room(pp, len + 1);
    memcpy(text, digits, len + 1);
    const ScToken token = { .kind = SC_TOK_INT_LIT, .span = sc_span_make(SC_FILE_NONE, 0, 0), .int_val = value };
    define(pp, &(ScPpMacro){ .name = sc_intern(pp->intern, name), .body = &token, .body_len = 1 },
           (ScPpSlice){ .data = text, .len = len });
}

void sc_pp_undef(ScPpExpander *pp, ScSymId name) {
    pp->tables.macros.len = sc_pp_expand_core_undef(
        (sc_slice_struct_PmMacro){ .ptr = pp->macros, .len = pp->tables.macros.len }, name);
}

bool sc_pp_is_defined(const ScPpExpander *pp, ScSymId name) {
    return sc_pp_expand_core_find(pp->tables.macros, name) < pp->tables.macros.len;
}

/* ==== Answers ==== */

static bool macro_error(ScPpExpander *pp, ScSpan span, const char *message) {
    sc_diag_error(pp->diag, "SC0029", span, message);
    return false;
}

/* Room for a generated spelling, and for the value of a string, or null after an error. No expansion
 * gives any back. */
static char *generate(ScPpExpander *pp, ScSpan span, size_t size) {
    if (size > SC_PP_MAX_GENERATED_TOTAL - pp->generated_total) {
        (void)macro_error(pp, span, "macro expansion exceeds the generated text limit");
        return nullptr;
    }
    pp->generated_total += size;
    return text_room(pp, size);
}

/* A `##` between two tokens that are both there. */
static bool paste(ScPpExpander *pp, struct PmRun *run) {
    const ScSpan span = pp->items[run->at].token.span;
    const ScPpSlice first = sc_pp_text(pp->srcmgr, &pp->items[run->left.what]);
    const ScPpSlice second = sc_pp_text(pp->srcmgr, &pp->items[run->right.what]);
    if (first.len > SC_PP_MAX_GENERATED_SPELLING || second.len > SC_PP_MAX_GENERATED_SPELLING - first.len) {
        return macro_error(pp, span, "token pasting exceeds the generated spelling limit");
    }
    const size_t total = first.len + second.len;
    char *text = generate(pp, span, total + 1);
    if (text == nullptr) return false;
    memcpy(text, first.data, first.len);
    memcpy(text + first.len, second.data, second.len);
    text[total] = '\0';

    ScSourceManager source;
    sc_srcmgr_init(&source);
    const ScFileId file = sc_srcmgr_add_buffer(&source, "<macro paste>", text, total);
    ScTokenVec tokens = {};
    ScDiagEngine diag = *pp->diag;
    diag.srcmgr = &source;
    diag.out = nullptr;
    diag.error_count = 0;
    const bool ok = sc_lex_file(&source, pp->intern, &diag, file, &tokens) && !sc_diag_has_errors(&diag) &&
                    tokens.len == 2 && tokens.data[0].span.len == total &&
                    tokens.data[0].kind != SC_TOK_LBRACKET2 && tokens.data[0].kind != SC_TOK_RBRACKET2; /* Two tokens in C. */
    /* Another macro can complete or stringize an invalid numeric literal. */
    const bool pp_number = !ok && sc_lex_is_pp_number(text, total);
    if (ok || pp_number) {
        const ScToken token = ok ? tokens.data[0] : (ScToken){ .kind = SC_TOK_PP_NUMBER };
        run->made = token_of(add_item(pp, (ScPpToken){ .token = token,
                                                       .spelling = pp->items[run->made.what].spelling,
                                                       .generated = { .data = text, .len = total },
                                                       .from_paste = true }), &token);
    }
    sc_srcmgr_destroy(&source);
    sc_tokvec_destroy(&tokens);
    return ok || pp_number || macro_error(pp, span, "'##' must produce a single valid token");
}

/* A `#` before some tokens. */
static bool stringize(ScPpExpander *pp, struct PmRun *run) {
    const struct PmToken *tokens = (run->from_body ? pp->tables.body.ptr : pp->tables.work.ptr) + run->first;
    size_t size = 0;
    for (size_t i = 0; i < run->count; ++i) {
        if (tokens[i].kind == PM_EOF) continue;
        const ScPpSlice text = sc_pp_text(pp->srcmgr, &pp->items[tokens[i].what]);
        if (text.len >= SC_PP_MAX_GENERATED_SPELLING - size) {
            return macro_error(pp, pp->items[run->at].token.span, "stringification exceeds the generated spelling limit");
        }
        size += text.len + 1;
    }
    char *value = generate(pp, pp->items[run->at].token.span, 3 * size + 4);
    if (value == nullptr) return false;
    char *spelling = value + size + 1;
    size_t used = 0, spelled = 0;
    bool space = false;
    spelling[spelled++] = '"';
    for (size_t i = 0; i < run->count; ++i) {
        space |= tokens[i].space;
        if (tokens[i].kind == PM_EOF) continue;
        if (used != 0 && space) {
            value[used++] = ' ';
            spelling[spelled++] = ' ';
        }
        space = false;
        const ScPpSlice text = sc_pp_text(pp->srcmgr, &pp->items[tokens[i].what]);
        const size_t text_start = used;
        used += sc_pp_copy_text(value + used, text);
        for (size_t c = text_start; c < used; ++c) {
            if (value[c] == '"' || value[c] == '\\') spelling[spelled++] = '\\';
            spelling[spelled++] = value[c];
        }
    }
    value[used] = '\0';
    spelling[spelled++] = '"';
    spelling[spelled] = '\0';
    ScToken token = pp->items[run->made.what].token;
    token.kind = SC_TOK_STR_LIT;
    token.sym = sc_intern_n(pp->intern, value, used);
    run->made = token_of(add_item(pp, (ScPpToken){ .token = token, .generated = { .data = spelling, .len = spelled } }), &token);
    return true;
}

/* Every array but the module's three fixed ones can grow. */
static void grow_pool(struct PmTables *t, enum PmPool pool, size_t room) {
    switch (pool) {
        case PM_INPUT: t->input.ptr = grow(t->input.ptr, &t->input.len, room, sizeof *t->input.ptr); return;
        case PM_WORK: t->work.ptr = grow(t->work.ptr, &t->work.len, room, sizeof *t->work.ptr); return;
        case PM_BODY: t->body.ptr = grow(t->body.ptr, &t->body.len, room, sizeof *t->body.ptr); return;
        case PM_HIDES: t->hides.ptr = grow(t->hides.ptr, &t->hides.len, room, sizeof *t->hides.ptr); return;
        case PM_ARGS: t->args.ptr = grow(t->args.ptr, &t->args.len, room, sizeof *t->args.ptr); return;
        case PM_FRAMES: t->frames.ptr = grow(t->frames.ptr, &t->frames.len, room, sizeof *t->frames.ptr); return;
    }
}

/* Does what the module asks for. Returns whether it can go on. A status without a case does
 * not compile. */
static bool answer(ScPpExpander *pp, struct PmRun *run, enum PmStatus status) {
    if (status == PM_GROW) {
        grow_pool(&pp->tables, run->pool, run->room);
        return true;
    }
    const ScSpan span = pp->items[run->at].token.span;
    switch (status) {
        case PM_RUNNING: case PM_DONE: case PM_GROW: return true;
        case PM_PASTE: return paste(pp, run);
        case PM_STRING: return stringize(pp, run);
        case PM_TOO_DEEP: sc_diag_recursion_limit(pp->diag, span); return false;
        case PM_TOO_MUCH_WORK: return macro_error(pp, span, "macro expansion exceeds the preprocessing token limit");
        case PM_ARGUMENT_COUNT: return macro_error(pp, span, "wrong number of macro arguments");
        case PM_OPEN_CALL: return macro_error(pp, span, "unterminated function-like macro invocation");
        case PM_NO_NEIGHBOR: return macro_error(pp, span, "'##' requires tokens on both sides");
        case PM_NO_PARAMETER: return macro_error(pp, span, "'#' requires a macro parameter");
        case PM_OPT_NO_PAREN: return macro_error(pp, span, "expected '(' after __VA_OPT__");
        case PM_OPT_NESTED: return macro_error(pp, span, "__VA_OPT__ cannot contain another __VA_OPT__");
        case PM_OPT_OPEN: return macro_error(pp, span, "unterminated __VA_OPT__");
    }
    return false;
}

/* ==== Expansion ==== */

void sc_pp_push(ScPpTokens *tokens, ScPpToken token) {
    tokens->data = grow(tokens->data, &tokens->cap, tokens->len + 1, sizeof *tokens->data);
    tokens->data[tokens->len++] = token;
}

size_t sc_pp_expansion_work(const ScPpExpander *pp) {
    return pp->work;
}

bool sc_pp_expand_line(ScPpExpander *pp, const ScToken *line, size_t count, ScPpTokens *out) {
    struct PmTables *t = &pp->tables;
    const size_t base = t->tokens.len;
    pp->item_count = base;
    pp->items = grow(pp->items, &pp->item_cap, base + count, sizeof *pp->items);
    grow_pool(t, PM_INPUT, count);
    for (size_t i = 0; i < count; ++i) {
        const size_t at = add_item(pp, (ScPpToken){ .token = line[i], .spelling = line[i].span });
        t->input.ptr[count - 1 - i] = token_of(at, &line[i]);
    }

    /* The module does not recurse, so the limit counts nested arguments and the stack does not matter. */
    const ScDiagEngine *diag = pp->diag;
    struct PmRun run = {
        .input_len = count,
        .work_left = SC_PP_MAX_EXPANSION_WORK - pp->work,
        .max_depth = diag->recursion_limit_exceeded || diag->recursion_depth > diag->recursion_limit
                         ? 0 : diag->recursion_limit - diag->recursion_depth,
        .va_args = pp->va_args,
        .va_opt = pp->va_opt,
    };
    enum PmStatus status;
    do {
        status = sc_pp_expand_core_run(&run, t);
        if (pp->watch != nullptr) pp->watch(pp->watch_context, &run, t, status);
    } while (status != PM_DONE && answer(pp, &run, status));
    pp->work = SC_PP_MAX_EXPANSION_WORK - run.work_left;
    if (status != PM_DONE) return false;

    if (run.work_len != 0) {
        out->data = grow(out->data, &out->cap, out->len + run.work_len, sizeof *out->data);
        for (size_t i = 0; i < run.work_len; ++i) {
            const struct PmToken token = t->work.ptr[i];
            ScPpToken *item = &out->data[out->len++];
            *item = pp->items[token.what];
            item->token.span = pp->items[token.where].token.span;
            item->token.has_leading_space = token.space;
        }
    }
    return true;
}

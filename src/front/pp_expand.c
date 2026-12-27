/*
 * The macros and their expansion in C23, for stage 0 alone. build/safec23 links
 * pp_expand_host.c over pp_expand.sc instead. A change to the rules must be made in both,
 * and selfhost_wf_test compares them. sc_pp_check_body in pp.c also has those of `#` and
 * __VA_OPT__.
 */

#include "front/pp_expand.h"
#include "front/lex.h"

#include <stdckdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct ScPpChunk {
    struct ScPpChunk *next;
    uint8_t *data;
    size_t cap;
    size_t used;
} ScPpChunk;

/* Monotonic append-only chunked arena owned by ScPpExpander.
 * Chunks are never realloc'd, never reset mid-run, and freed only by
 * sc_pp_expander_free. Holds all immutable payloads: generated spellings,
 * hide nodes, and macro body/param arrays. */
typedef struct ScPpArena {
    ScPpChunk *head;
} ScPpArena;

static constexpr size_t SC_PP_ARENA_CHUNK_SIZE = 4096;
static constexpr size_t SC_PP_NO_MACRO = SIZE_MAX;

static void sc_pp_arena_destroy(ScPpArena *arena) {
    ScPpChunk *cur = arena->head;
    while (cur != nullptr) {
        ScPpChunk *next = cur->next;
        free(cur->data);
        free(cur);
        cur = next;
    }
    arena->head = nullptr;
}

static size_t sc_pp_align_up(size_t value, size_t align) {
    if (align <= 1) return value;
    size_t rem = value % align;
    if (rem == 0) return value;
    size_t out = 0;
    if (ckd_add(&out, value, align - rem)) abort();
    return out;
}

static void *sc_pp_arena_alloc_aligned(ScPpArena *arena, size_t size, size_t align) {
    if (align == 0) align = alignof(max_align_t);
    if (size == 0) size = 1;
    if (arena->head != nullptr) {
        size_t aligned = sc_pp_align_up(arena->head->used, align);
        size_t end = 0;
        if (!ckd_add(&end, aligned, size) && end <= arena->head->cap) {
            arena->head->used = end;
            return arena->head->data + aligned;
        }
    }
    size_t cap = size > SC_PP_ARENA_CHUNK_SIZE ? size : SC_PP_ARENA_CHUNK_SIZE;
    ScPpChunk *chunk = malloc(sizeof(*chunk));
    if (chunk == nullptr) abort();
    chunk->data = malloc(cap);
    if (chunk->data == nullptr) {
        free(chunk);
        abort();
    }
    chunk->next = arena->head;
    chunk->cap = cap;
    chunk->used = size;
    arena->head = chunk;
    return chunk->data;
}

static void *sc_pp_arena_alloc_array_raw(ScPpArena *arena, size_t count, size_t elem_size, size_t align) {
    size_t total = 0;
    if (ckd_mul(&total, count, elem_size)) abort();
    return sc_pp_arena_alloc_aligned(arena, total, align);
}

static char *sc_pp_arena_alloc_bytes(ScPpArena *arena, size_t size) {
    return sc_pp_arena_alloc_aligned(arena, size, alignof(char));
}

/* Pure deterministic uint64_t decimal formatter into the monotonic arena.
 * Eliminates snprintf and any interner mutation during spelling lookup. */
static ScPpSlice sc_pp_format_u64(ScPpArena *arena, uint64_t val) {
    char digits[21];
    size_t len = 0;
    do {
        digits[len++] = (char)('0' + (val % 10));
        val /= 10;
    } while (val != 0);
    char *out = sc_pp_arena_alloc_bytes(arena, len + 1);
    for (size_t i = 0; i < len; ++i) {
        out[i] = digits[len - 1 - i];
    }
    out[len] = '\0';
    return (ScPpSlice){ .data = out, .len = len };
}

typedef struct ScMacro {
    ScSymId name;
    const ScToken *body;
    size_t body_len;
    const ScSymId *params;
    size_t param_count;
    ScPpSlice builtin_spelling; /* Non-null iff created by sc_pp_define_int. */
    bool function_like;
    bool variadic;
} ScMacro;

struct ScPpExpander {
    ScPpArena pp_arena;
    const ScSourceManager *srcmgr;
    ScInterner *intern;
    ScDiagEngine *diag;

    ScMacro *macros;
    size_t macro_count;
    size_t macro_cap;

    size_t expansion_work;
    size_t generated_total; /* Bytes that `#` and `##` took. */
    ScSymId va_args;
    ScSymId va_opt;
};

static size_t sc_pp_find_macro_index(const ScPpExpander *pp, ScSymId name) {
    for (size_t i = 0; i < pp->macro_count; ++i) {
        if (pp->macros[i].name == name) {
            return i;
        }
    }
    return SC_PP_NO_MACRO;
}

static void sc_pp_define_macro(ScPpExpander *pp, ScMacro macro) {
    if (macro.body_len > 0) {
        ScToken *copy = sc_pp_arena_alloc_array_raw(&pp->pp_arena, macro.body_len, sizeof(ScToken), alignof(ScToken));
        memcpy(copy, macro.body, macro.body_len * sizeof(*copy));
        macro.body = copy;
    } else {
        macro.body = nullptr;
    }
    size_t existing = sc_pp_find_macro_index(pp, macro.name);
    if (existing != SC_PP_NO_MACRO) {
        pp->macros[existing] = macro;
        return;
    }
    if (pp->macro_count >= pp->macro_cap) {
        if (pp->macro_cap > SIZE_MAX / sizeof(ScMacro) / 2) abort();
        size_t new_cap = pp->macro_cap == 0 ? 32 : pp->macro_cap * 2;
        ScMacro *nm = realloc(pp->macros, new_cap * sizeof(ScMacro));
        if (nm == nullptr) {
            abort();
        }
        pp->macros = nm;
        pp->macro_cap = new_cap;
    }
    pp->macros[pp->macro_count++] = macro;
}

void sc_pp_define(ScPpExpander *pp, const ScPpMacro *macro) {
    ScSymId *params = nullptr;
    if (macro->param_count > 0) {
        params = sc_pp_arena_alloc_array_raw(&pp->pp_arena, macro->param_count, sizeof(ScSymId), alignof(ScSymId));
        for (size_t p = 0; p < macro->param_count; ++p) params[p] = macro->params[2 * p].sym;
    }
    sc_pp_define_macro(pp, (ScMacro){
        .name = macro->name,
        .body = macro->body,
        .body_len = macro->body_len,
        .params = params,
        .param_count = macro->param_count,
        .function_like = macro->function_like,
        .variadic = macro->variadic,
    });
}

void sc_pp_undef(ScPpExpander *pp, ScSymId name) {
    size_t idx = sc_pp_find_macro_index(pp, name);
    if (idx != SC_PP_NO_MACRO) {
        pp->macros[idx] = pp->macros[pp->macro_count - 1];
        pp->macro_count--;
    }
}

void sc_pp_define_int(ScPpExpander *pp, const char *name, uint64_t val) {
    ScToken tok = {
        .kind = SC_TOK_INT_LIT,
        .span = sc_span_make(SC_FILE_NONE, 0, 0),
        .int_val = val,
    };
    ScPpSlice decimal = sc_pp_format_u64(&pp->pp_arena, val);
    sc_pp_define_macro(pp, (ScMacro){
        .name = sc_intern(pp->intern, name),
        .body = &tok,
        .body_len = 1,
        .builtin_spelling = decimal,
    });
}

static bool sc_pp_macro_error(ScPpExpander *pp, ScSpan span, const char *message) {
    sc_diag_error(pp->diag, "SC0029", span, message);
    return false;
}

typedef struct ScPpHide {
    ScSymId name;
    const struct ScPpHide *next;
} ScPpHide;

typedef struct ScPpNode {
    ScToken token;
    ScSpan spelling;      /* Original token or '##' site when from_paste is set. */
    ScPpSlice generated;  /* Immutable slice in pp->pp_arena for paste, stringify, or predefined int. */
    const ScPpHide *hide; /* Immutable node in pp->pp_arena (or nullptr). */
    bool from_paste;      /* True iff produced by '##'. */
    bool paste_operator;
} ScPpNode;

typedef struct ScPpNodes {
    ScPpNode *data;
    size_t len, cap;
} ScPpNodes;

typedef struct ScMacroArg {
    size_t start, count;
    ScPpNodes expansion;
    bool expanded;
} ScMacroArg;

static void sc_pp_push_node(ScPpNodes *tokens, ScPpNode tok) {
    if (tokens->len == tokens->cap) {
        if (tokens->cap > SIZE_MAX / sizeof(ScPpNode) / 2) abort();
        size_t cap = tokens->cap == 0 ? 16 : tokens->cap * 2;
        ScPpNode *data = realloc(tokens->data, cap * sizeof(*data));
        if (data == nullptr) abort();
        tokens->data = data;
        tokens->cap = cap;
    }
    tokens->data[tokens->len++] = tok;
}

static bool sc_pp_charge_expansion(ScPpExpander *pp, ScSpan span, size_t count) {
    if (count > SC_PP_MAX_EXPANSION_WORK - pp->expansion_work) {
        return sc_pp_macro_error(pp, span, "macro expansion exceeds the preprocessing token limit");
    }
    pp->expansion_work += count;
    return true;
}

static bool sc_pp_add_replacement(ScPpExpander *pp, ScPpNodes *out, ScPpNode token) {
    if (!sc_pp_charge_expansion(pp, token.token.span, 1)) return false;
    sc_pp_push_node(out, token);
    return true;
}

static bool sc_pp_hidden(const ScPpHide *hide, ScSymId name) {
    for (; hide != nullptr; hide = hide->next) {
        if (hide->name == name) return true;
    }
    return false;
}

static const ScPpHide *sc_pp_hide(ScPpExpander *pp, const ScPpHide *hide, ScSymId name) {
    ScPpHide *entry = sc_pp_arena_alloc_aligned(&pp->pp_arena, sizeof(ScPpHide), alignof(ScPpHide));
    *entry = (ScPpHide){ .name = name, .next = hide };
    return entry;
}

static const ScPpHide *sc_pp_intersect(ScPpExpander *pp, const ScPpHide *a, const ScPpHide *b) {
    if (a == b) return a;
    const ScPpHide *result = nullptr;
    for (; a != nullptr && b != nullptr; a = a->next) {
        if (sc_pp_hidden(b, a->name)) result = sc_pp_hide(pp, result, a->name);
    }
    return result;
}

static const ScPpHide *sc_pp_union(ScPpExpander *pp, const ScPpHide *a, const ScPpHide *b) {
    for (; b != nullptr; b = b->next) {
        if (!sc_pp_hidden(a, b->name)) a = sc_pp_hide(pp, a, b->name);
    }
    return a;
}

static ScPpSlice sc_pp_node_text(const ScPpExpander *pp, ScPpNode node) {
    return sc_pp_text(pp->srcmgr, &(ScPpToken){ .token = node.token, .spelling = node.spelling, .generated = node.generated });
}

/* Room for a generated spelling, and for the value of a string, or null after an error. No expansion
 * gives any back. */
static char *sc_pp_generate(ScPpExpander *pp, ScSpan span, size_t size) {
    if (size > SC_PP_MAX_GENERATED_TOTAL - pp->generated_total) {
        (void)sc_pp_macro_error(pp, span, "macro expansion exceeds the generated text limit");
        return nullptr;
    }
    pp->generated_total += size;
    return sc_pp_arena_alloc_bytes(&pp->pp_arena, size);
}

static bool sc_pp_paste(ScPpExpander *pp, ScPpNode paste, ScPpNode left, ScPpNode right, ScPpNode *out) {
    if (left.token.kind == SC_TOK_EOF || right.token.kind == SC_TOK_EOF) {
        *out = left.token.kind == SC_TOK_EOF ? right : left;
        out->token.has_leading_space = left.token.has_leading_space;
        return true;
    }
    ScSpan span = paste.token.span;
    ScPpSlice first = sc_pp_node_text(pp, left);
    ScPpSlice second = sc_pp_node_text(pp, right);
    if (first.len > SC_PP_MAX_GENERATED_SPELLING || second.len > SC_PP_MAX_GENERATED_SPELLING - first.len) {
        return sc_pp_macro_error(pp, span, "token pasting exceeds the generated spelling limit");
    }
    size_t total = first.len + second.len;
    /* Allocate directly in the monotonic arena: previous chunks never move,
     * so first.data and second.data stay valid through the copies and the
     * resulting generated slice outlives the temporary scanner. */
    char *text = sc_pp_generate(pp, span, total + 1);
    if (text == nullptr) return false;
    if (first.len > 0) memcpy(text, first.data, first.len);
    if (second.len > 0) memcpy(text + first.len, second.data, second.len);
    text[total] = '\0';

    ScSourceManager source = {};
    sc_srcmgr_init(&source);
    ScFileId file = sc_srcmgr_add_buffer(&source, "<macro paste>", text, total);
    ScTokenVec tokens = {};
    ScDiagEngine diag = *pp->diag;
    diag.srcmgr = &source;
    diag.out = nullptr;
    diag.error_count = 0;
    bool ok = sc_lex_file(&source, pp->intern, &diag, file, &tokens) && !sc_diag_has_errors(&diag) &&
              tokens.len == 2 && tokens.data[0].span.len == total &&
              tokens.data[0].kind != SC_TOK_LBRACKET2 && tokens.data[0].kind != SC_TOK_RBRACKET2; /* Two tokens in C. */
    /* Another macro can complete or stringize an invalid numeric literal. */
    bool pp_number = !ok && sc_lex_is_pp_number(text, total);
    if (ok || pp_number) {
        ScToken lexed = ok ? tokens.data[0] : (ScToken){ .kind = SC_TOK_PP_NUMBER };
        *out = (ScPpNode){ .token = lexed,
                            .spelling = paste.spelling,
                            .generated = { .data = text, .len = total },
                            .hide = sc_pp_intersect(pp, left.hide, right.hide),
                            .from_paste = true };
        out->token.span = span;
        out->token.has_leading_space = left.token.has_leading_space;
    }
    sc_srcmgr_destroy(&source);
    sc_tokvec_destroy(&tokens);
    return ok || pp_number || sc_pp_macro_error(pp, span, "'##' must produce a single valid token");
}

static bool sc_pp_stringize(ScPpExpander *pp, ScToken marker, const ScPpNodes *src, size_t start, size_t count,
                            ScPpNode *out) {
    size_t size = 0;
    for (size_t i = 0; i < count; ++i) {
        ScPpNode tok = src->data[start + i];
        if (tok.token.kind == SC_TOK_EOF) continue;
        ScPpSlice text = sc_pp_node_text(pp, tok);
        if (text.len >= SC_PP_MAX_GENERATED_SPELLING - size) {
            return sc_pp_macro_error(pp, marker.span, "stringification exceeds the generated spelling limit");
        }
        size += text.len + 1;
    }
    char *value = sc_pp_generate(pp, marker.span, 3 * size + 4);
    if (value == nullptr) return false;
    char *spelling = value + size + 1;
    size_t used = 0, spelled = 0;
    bool space = false;
    spelling[spelled++] = '"';
    for (size_t i = 0; i < count; ++i) {
        ScPpNode tok = src->data[start + i];
        space |= tok.token.has_leading_space;
        if (tok.token.kind == SC_TOK_EOF) continue;
        if (used != 0 && space) {
            value[used++] = ' ';
            spelling[spelled++] = ' ';
        }
        space = false;
        ScPpSlice text = sc_pp_node_text(pp, tok);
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
    marker.kind = SC_TOK_STR_LIT;
    marker.sym = sc_intern_n(pp->intern, value, used);
    *out = (ScPpNode){ .token = marker, .generated = { .data = spelling, .len = spelled } };
    return true;
}

static size_t sc_pp_macro_param(const ScPpExpander *pp, size_t macro_idx, ScToken token) {
    if (!sc_pp_identifier(token)) return SIZE_MAX;
    const ScMacro *m = &pp->macros[macro_idx];
    for (size_t p = 0; p < m->param_count; ++p) {
        if (m->params[p] == token.sym) return p;
    }
    return m->variadic && token.sym == pp->va_args ? m->param_count : SIZE_MAX;
}

/* Expansion consumes a stack whose last element is the next input token.
 * Replacement tokens go back onto this stack before the unconsumed source. */
static bool sc_pp_expand(ScPpExpander *pp, const ScPpNodes *src, size_t start, size_t count, ScPpNodes *out);

/* Transactional cache publication: expand into a disjoint local ScPpNodes and
 * commit to args[arg_idx].expansion + expanded = true ONLY on success. */
static bool sc_pp_expand_arg(ScPpExpander *pp, ScSpan span, const ScPpNodes *raw,
                             ScMacroArg *args, size_t arg_idx) {
    if (args[arg_idx].expanded) return true;
    if (!sc_recursion_enter(pp->diag, span)) return false;
    ScPpNodes local = {};
    bool ok = sc_pp_expand(pp, raw, args[arg_idx].start, args[arg_idx].count, &local);
    sc_recursion_leave(pp->diag);
    if (!ok) {
        free(local.data);
        return false;
    }
    args[arg_idx].expansion = local;
    args[arg_idx].expanded = true;
    return true;
}

static bool sc_pp_read_args(ScPpExpander *pp, size_t macro_idx, ScPpNodes *input, ScSpan span,
                            ScPpNodes *raw, ScMacroArg *args, const ScPpHide **closing_hide) {
    size_t param_count = pp->macros[macro_idx].param_count;
    bool variadic = pp->macros[macro_idx].variadic;
    --input->len; /* '(' */
    size_t index = 0, depth = 0;
    while (input->len > 0) {
        ScPpNode current = input->data[--input->len];
        ScTokKind kind = current.token.kind;
        if (depth == 0 && kind == SC_TOK_RPAREN) {
            *closing_hide = current.hide;
            if ((!variadic && param_count == 0 && raw->len != 0) ||
                (param_count != 0 && index + 1 < param_count)) {
                return sc_pp_macro_error(pp, span, "wrong number of macro arguments");
            }
            return true;
        }
        if (depth == 0 && kind == SC_TOK_COMMA && (!variadic || index < param_count)) {
            ++index;
            if (!variadic && index >= param_count) {
                return sc_pp_macro_error(pp, span, "wrong number of macro arguments");
            }
            args[index].start = raw->len;
        } else {
            if (kind == SC_TOK_LPAREN) ++depth;
            if (kind == SC_TOK_RPAREN) --depth;
            if (args != nullptr) ++args[index].count;
            sc_pp_push_node(raw, current);
        }
    }
    return sc_pp_macro_error(pp, span, "unterminated function-like macro invocation");
}

static bool sc_pp_substitute(ScPpExpander *pp, size_t macro_idx, size_t body_start, size_t body_count,
                             ScSpan call, const ScPpNodes *raw, ScMacroArg *args, ScPpNodes *out);

static bool sc_pp_finish_pastes(ScPpExpander *pp, ScSpan call, ScPpNodes *tokens) {
    size_t used = 0;
    for (size_t i = 0; i < tokens->len; ++i) {
        ScPpNode current = tokens->data[i];
        if (current.paste_operator) {
            if (used == 0 || i + 1 == tokens->len || tokens->data[i + 1].paste_operator) {
                return sc_pp_macro_error(pp, call, "'##' requires tokens on both sides");
            }
            ScPpNode pasted = {};
            if (!sc_pp_paste(pp, current, tokens->data[used - 1], tokens->data[++i], &pasted)) {
                return false;
            }
            tokens->data[used - 1] = pasted;
        } else {
            tokens->data[used++] = current;
        }
    }
    tokens->len = used;
    return true;
}

static bool sc_pp_substitute(ScPpExpander *pp, size_t macro_idx, size_t body_start, size_t body_count,
                             ScSpan call, const ScPpNodes *raw, ScMacroArg *args, ScPpNodes *out) {
    for (size_t i = 0; i < body_count; ++i) {
        const ScToken *body = pp->macros[macro_idx].body + body_start;
        bool function_like = pp->macros[macro_idx].function_like;
        bool variadic = pp->macros[macro_idx].variadic;
        size_t param_count = pp->macros[macro_idx].param_count;
        ScPpSlice builtin_spelling = pp->macros[macro_idx].builtin_spelling;

        size_t start = i;
        bool stringify = function_like && body[i].kind == SC_TOK_HASH;
        if (stringify && ++i == body_count) return sc_pp_macro_error(pp, call, "'#' requires a macro parameter");
        ScToken tok = body[i];
        ScPpNode replacement = { .token = tok, .spelling = tok.span,
                                  .generated = builtin_spelling,
                                  .paste_operator = tok.kind == SC_TOK_HASH2 };
        replacement.token.span = call;
        size_t p = sc_pp_macro_param(pp, macro_idx, tok);
        if (variadic && sc_pp_identifier(tok) && tok.sym == pp->va_opt) {
            if (++i == body_count || body[i].kind != SC_TOK_LPAREN) {
                return sc_pp_macro_error(pp, call, "expected '(' after __VA_OPT__");
            }
            size_t first = i + 1, depth = 1;
            while (++i < body_count) {
                if (body[i].kind == SC_TOK_LPAREN) ++depth;
                if (body[i].kind == SC_TOK_RPAREN && --depth == 0) break;
                if (sc_pp_identifier(body[i]) && body[i].sym == pp->va_opt) {
                    return sc_pp_macro_error(pp, call, "__VA_OPT__ cannot contain another __VA_OPT__");
                }
            }
            if (i == body_count) return sc_pp_macro_error(pp, call, "unterminated __VA_OPT__");
            if (!sc_pp_expand_arg(pp, call, raw, args, param_count)) return false;
            ScPpNodes optional = {};
            bool ok = args[param_count].expansion.len == 0 ||
                      (sc_pp_substitute(pp, macro_idx, body_start + first, i - first, call, raw, args, &optional) &&
                       sc_pp_finish_pastes(pp, call, &optional));
            if (ok && stringify) {
                ok = sc_pp_stringize(pp, replacement.token, &optional, 0, optional.len, &replacement);
            } else if (ok && optional.len != 0) {
                optional.data[0].token.has_leading_space = tok.has_leading_space;
                for (size_t j = 0; j < optional.len && ok; ++j) {
                    ok = sc_pp_add_replacement(pp, out, optional.data[j]);
                }
                free(optional.data);
                if (!ok) return false;
                continue;
            } else {
                replacement.token.kind = SC_TOK_EOF; /* placemarker for paste */
            }
            free(optional.data);
            if (!ok) return false;
        } else if (p != SIZE_MAX) {
            if (stringify) {
                if (!sc_pp_stringize(pp, replacement.token, raw, args[p].start, args[p].count, &replacement)) {
                    return false;
                }
            } else {
                bool adjacent_paste = (i > 0 && body[i - 1].kind == SC_TOK_HASH2) ||
                                      (i + 1 < body_count && body[i + 1].kind == SC_TOK_HASH2);
                const ScPpNodes *arg_src = raw;
                size_t arg_start = args[p].start;
                size_t arg_len = args[p].count;
                if (!adjacent_paste) {
                    if (!sc_pp_expand_arg(pp, call, raw, args, p)) return false;
                    arg_src = &args[p].expansion;
                    arg_start = 0;
                    arg_len = args[p].expansion.len;
                }
                if (arg_len != 0) {
                    for (size_t j = 0; j < arg_len; ++j) {
                        ScPpNode sub = arg_src->data[arg_start + j];
                        if (j == 0) sub.token.has_leading_space = tok.has_leading_space;
                        if (!sc_pp_add_replacement(pp, out, sub)) return false;
                    }
                    continue;
                }
                replacement.token.kind = SC_TOK_EOF;
            }
        } else if (stringify) {
            return sc_pp_macro_error(pp, call, "'#' requires a macro parameter");
        }
        replacement.token.has_leading_space = pp->macros[macro_idx].body[body_start + start].has_leading_space;
        if (!sc_pp_add_replacement(pp, out, replacement)) return false;
    }
    return true;
}

static bool sc_pp_expand_macro(ScPpExpander *pp, size_t macro_idx, ScPpNode name, ScPpNodes *input) {
    ScSpan call = name.token.span;
    ScSymId macro_name = pp->macros[macro_idx].name;
    bool function_like = pp->macros[macro_idx].function_like;
    size_t body_len = pp->macros[macro_idx].body_len;
    size_t count = pp->macros[macro_idx].param_count + pp->macros[macro_idx].variadic;
    ScMacroArg *args = count != 0 ? calloc(count, sizeof(*args)) : nullptr;
    if (count != 0 && args == nullptr) abort();
    ScPpNodes raw = {}, body = {};
    const ScPpHide *closing_hide = nullptr;
    bool ok = sc_pp_charge_expansion(pp, call, 1) &&
              (!function_like || sc_pp_read_args(pp, macro_idx, input, call, &raw, args, &closing_hide)) &&
              sc_pp_substitute(pp, macro_idx, 0, body_len, call, &raw, args, &body) &&
              sc_pp_finish_pastes(pp, call, &body);
    if (ok) {
        const ScPpHide *hide = function_like ? sc_pp_intersect(pp, name.hide, closing_hide) : name.hide;
        hide = sc_pp_hide(pp, hide, macro_name);
        /* The tokens of an argument mostly share a hide set, so the last union is kept.
         * Hide nodes never change or move, so tokens can share it too. */
        const ScPpHide *last_hide = nullptr, *last_union = hide;
        size_t used = 0;
        bool gap = false; /* Space since the last token kept, but not before the whole body. */
        for (size_t i = 0; i < body.len; ++i) {
            ScPpNode sub = body.data[i];
            gap |= i != 0 && sub.token.has_leading_space;
            if (sub.token.kind == SC_TOK_EOF) continue;
            sub.token.has_leading_space = used == 0 ? name.token.has_leading_space : gap;
            if (sub.hide == nullptr) {
                sub.hide = hide;
            } else {
                if (sub.hide != last_hide) {
                    last_hide = sub.hide;
                    last_union = sc_pp_union(pp, hide, sub.hide);
                }
                sub.hide = last_union;
            }
            body.data[used++] = sub;
            gap = false;
        }
        gap |= used == 0 && name.token.has_leading_space;
        if (input->len != 0) input->data[input->len - 1].token.has_leading_space |= gap;
        for (size_t i = used; i > 0; --i) sc_pp_push_node(input, body.data[i - 1]);
    }
    for (size_t i = 0; i < count; ++i) free(args[i].expansion.data);
    free(args);
    free(raw.data);
    free(body.data);
    return ok;
}

static bool sc_pp_expand(ScPpExpander *pp, const ScPpNodes *src, size_t start, size_t count, ScPpNodes *out) {
    ScPpNodes input = {};
    for (size_t i = count; i > 0; --i) sc_pp_push_node(&input, src->data[start + i - 1]);
    bool ok = true;
    while (input.len > 0 && ok) {
        ScPpNode item = input.data[--input.len];
        ScToken tok = item.token;
        size_t macro_idx = sc_pp_identifier(tok) ? sc_pp_find_macro_index(pp, tok.sym) : SC_PP_NO_MACRO;
        if (macro_idx != SC_PP_NO_MACRO && !sc_pp_hidden(item.hide, pp->macros[macro_idx].name) &&
            (!pp->macros[macro_idx].function_like ||
             (input.len > 0 && input.data[input.len - 1].token.kind == SC_TOK_LPAREN))) {
            ok = sc_pp_expand_macro(pp, macro_idx, item, &input);
        } else {
            sc_pp_push_node(out, item);
        }
    }
    free(input.data);
    return ok;
}

/* ==== The C API ==== */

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
    return pp;
}

void sc_pp_expander_free(ScPpExpander *pp) {
    free(pp->macros);
    sc_pp_arena_destroy(&pp->pp_arena);
    free(pp);
}

bool sc_pp_is_defined(const ScPpExpander *pp, ScSymId name) {
    return sc_pp_find_macro_index(pp, name) != SC_PP_NO_MACRO;
}

size_t sc_pp_expansion_work(const ScPpExpander *pp) {
    return pp->expansion_work;
}

void sc_pp_push(ScPpTokens *tokens, ScPpToken token) {
    if (tokens->len == tokens->cap) {
        if (tokens->cap > SIZE_MAX / sizeof(ScPpToken) / 2) abort();
        size_t cap = tokens->cap == 0 ? 16 : tokens->cap * 2;
        ScPpToken *data = realloc(tokens->data, cap * sizeof(*data));
        if (data == nullptr) abort();
        tokens->data = data;
        tokens->cap = cap;
    }
    tokens->data[tokens->len++] = token;
}

bool sc_pp_expand_line(ScPpExpander *pp, const ScToken *line, size_t count, ScPpTokens *out) {
    ScPpNodes source = {}, expanded = {};
    for (size_t i = 0; i < count; ++i) {
        sc_pp_push_node(&source, (ScPpNode){ .token = line[i], .spelling = line[i].span });
    }
    bool ok = sc_pp_expand(pp, &source, 0, source.len, &expanded);
    for (size_t i = 0; ok && i < expanded.len; ++i) {
        const ScPpNode node = expanded.data[i];
        sc_pp_push(out, (ScPpToken){
            .token = node.token,
            .spelling = node.spelling,
            .generated = node.generated,
            .from_paste = node.from_paste,
        });
    }
    free(source.data);
    free(expanded.data);
    return ok;
}

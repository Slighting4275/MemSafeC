#include "front/pp.h"

#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct ScMacro {
    ScSymId name;
    const ScToken *body;
    size_t body_len;
    const ScSymId *params;
    size_t param_count;
    bool function_like;
    bool variadic;
} ScMacro;

typedef struct ScPpState {
    ScArena *arena;
    ScSourceManager *srcmgr;
    ScInterner *intern;
    ScDiagEngine *diag;
    const ScPpOptions *opts;

    ScMacro *macros;
    size_t macro_count;
    size_t macro_cap;

    uint32_t include_depth;
    size_t expansion_work;
    ScSymId defined;
    ScSymId va_args;
    ScSymId va_opt;
} ScPpState;

static constexpr uint32_t SC_PP_MAX_INCLUDE_DEPTH = 64;
static constexpr uint32_t SC_PP_MAX_IF_DEPTH = 64;

static ScMacro *sc_pp_find_macro(ScPpState *pp, ScSymId name) {
    for (size_t i = 0; i < pp->macro_count; ++i) {
        if (pp->macros[i].name == name) {
            return &pp->macros[i];
        }
    }
    return nullptr;
}

static void sc_pp_define(ScPpState *pp, ScMacro macro) {
    if (macro.body_len > 0) {
        ScToken *copy = sc_arena_alloc_array(pp->arena, ScToken, macro.body_len);
        memcpy(copy, macro.body, macro.body_len * sizeof(*copy));
        macro.body = copy;
    } else {
        macro.body = nullptr;
    }
    ScMacro *existing = sc_pp_find_macro(pp, macro.name);
    if (existing != nullptr) {
        *existing = macro;
        return;
    }
    if (pp->macro_count >= pp->macro_cap) {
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

static void sc_pp_undef(ScPpState *pp, ScSymId name) {
    for (size_t i = 0; i < pp->macro_count; ++i) {
        if (pp->macros[i].name == name) {
            pp->macros[i] = pp->macros[pp->macro_count - 1];
            pp->macro_count--;
            return;
        }
    }
}

static void sc_pp_define_int(ScPpState *pp, const char *name, uint64_t val) {
    ScToken tok = {
        .kind = SC_TOK_INT_LIT,
        .span = sc_span_make(SC_FILE_NONE, 0, 0),
        .int_val = val,
    };
    sc_pp_define(pp, (ScMacro){ .name = sc_intern(pp->intern, name), .body = &tok, .body_len = 1 });
}

static bool sc_pp_identifier(ScToken token) {
    return token.kind == SC_TOK_IDENT ||
           (token.kind >= SC_TOK_KW_AUTO && token.kind <= SC_TOK_KW_BIT_CAST);
}

static bool sc_pp_macro_error(ScPpState *pp, ScSpan span, const char *message) {
    sc_diag_error(pp->diag, "SC0029", span, message);
    return false;
}

static bool sc_pp_parse_define(ScPpState *pp, ScSpan directive, const ScToken *line, size_t count) {
    if (count == 0 || !sc_pp_identifier(line[0])) {
        return sc_pp_macro_error(pp, directive, "expected a macro name after #define");
    }
    if (line[0].sym == pp->defined) {
        sc_diag_emit(pp->diag, SC_DIAG_ERROR, "SC0029", line[0].span, "'defined' cannot be used as a macro name",
                     nullptr, 0, nullptr, "Rename the macro and update its uses.");
        return false;
    }
    ScMacro macro = { .name = line[0].sym };
    size_t pos = 1;
    if (pos < count && line[pos].kind == SC_TOK_LPAREN && !line[pos].has_leading_space) {
        macro.function_like = true;
        ScSymId *params = sc_arena_alloc_array(pp->arena, ScSymId, count - pos);
        macro.params = params;
        ++pos;
        if (pos < count && line[pos].kind != SC_TOK_RPAREN) {
            for (;;) {
                if (pos < count && line[pos].kind == SC_TOK_ELLIPSIS) {
                    macro.variadic = true;
                    ++pos;
                    break;
                }
                if (pos == count || !sc_pp_identifier(line[pos]) ||
                    line[pos].sym == pp->va_args || line[pos].sym == pp->va_opt) {
                    return sc_pp_macro_error(pp, directive, "expected a macro parameter name or '...'");
                }
                for (size_t p = 0; p < macro.param_count; ++p) {
                    if (params[p] == line[pos].sym) {
                        return sc_pp_macro_error(pp, line[pos].span, "duplicate macro parameter");
                    }
                }
                params[macro.param_count++] = line[pos++].sym;
                if (pos == count || line[pos].kind != SC_TOK_COMMA) break;
                ++pos;
            }
        }
        if (pos == count || line[pos++].kind != SC_TOK_RPAREN) {
            return sc_pp_macro_error(pp, directive, "expected ')' after macro parameters");
        }
    }
    macro.body = line + pos;
    macro.body_len = count - pos;
    if (macro.body_len != 0 &&
        (line[pos].kind == SC_TOK_HASH2 || line[count - 1].kind == SC_TOK_HASH2)) {
        return sc_pp_macro_error(pp, directive, "'##' requires tokens on both sides");
    }
    for (; pos < count; ++pos) {
        if (sc_pp_identifier(line[pos]) && (line[pos].sym == pp->va_args || line[pos].sym == pp->va_opt) &&
            !macro.variadic) {
            return sc_pp_macro_error(pp, line[pos].span, "variadic substitution requires a variadic macro");
        }
    }
    sc_pp_define(pp, macro);
    return true;
}

static bool sc_pp_is_curated_std_header(const char *name) {
    static const char *const HEADERS[] = {
        "stdint.h", "stddef.h", "stdbool.h", "stdlib.h", "stdio.h",
        "string.h", "stdckdint.h", "assert.h", "limits.h", "safec23.h",
    };
    for (size_t i = 0; i < sizeof(HEADERS) / sizeof(HEADERS[0]); ++i) {
        if (strcmp(name, HEADERS[i]) == 0) {
            return true;
        }
    }
    return false;
}

static ScFileId sc_pp_resolve_include(ScPpState *pp, ScFileId cur_file, const char *rel_path) {
    char path_buf[1024] = {};

    /* 1. Relative to current file's directory */
    const ScSourceFile *cf = sc_srcmgr_get(pp->srcmgr, cur_file);
    if (cf != nullptr && cf->path != nullptr) {
        const char *slash = strrchr(cf->path, '/');
        if (slash != nullptr) {
            size_t dir_len = (size_t)(slash - cf->path);
            if (dir_len + 1 + strlen(rel_path) + 1 < sizeof(path_buf)) {
                memcpy(path_buf, cf->path, dir_len);
                path_buf[dir_len] = '/';
                strcpy(path_buf + dir_len + 1, rel_path);
                ScFileId fid = sc_srcmgr_load_file(pp->srcmgr, path_buf);
                if (fid != SC_FILE_NONE) {
                    return fid;
                }
            }
        }
    }

    /* 2. Configured -I include directories */
    if (pp->opts != nullptr) {
        for (size_t i = 0; i < pp->opts->include_dir_count; ++i) {
            snprintf(path_buf, sizeof(path_buf), "%s/%s", pp->opts->include_dirs[i], rel_path);
            ScFileId fid = sc_srcmgr_load_file(pp->srcmgr, path_buf);
            if (fid != SC_FILE_NONE) {
                return fid;
            }
        }
    }

    /* 3. Direct path */
    return sc_srcmgr_load_file(pp->srcmgr, rel_path);
}

typedef struct ScPpHide {
    ScSymId name;
    const struct ScPpHide *next;
} ScPpHide;

typedef struct ScPpToken {
    ScToken token;
    ScSpan spelling; /* Original token or '##' site when generated_spelling is set. */
    ScSymId generated_spelling;
    const ScPpHide *hide;
    bool paste_operator;
} ScPpToken;

typedef struct ScPpTokens {
    ScPpToken *data;
    size_t len, cap;
} ScPpTokens;

typedef struct ScMacroArg {
    size_t start, count;
    ScPpTokens expansion;
    bool expanded;
} ScMacroArg;

static constexpr size_t SC_PP_MAX_EXPANSION_WORK = 1000000;
static constexpr size_t SC_PP_MAX_GENERATED_SPELLING = 1048576;

static void sc_pp_push(ScPpTokens *tokens, ScPpToken tok) {
    if (tokens->len == tokens->cap) {
        if (tokens->cap > SIZE_MAX / sizeof(ScPpToken) / 2) abort();
        size_t cap = tokens->cap == 0 ? 16 : tokens->cap * 2;
        ScPpToken *data = realloc(tokens->data, cap * sizeof(*data));
        if (data == nullptr) abort();
        tokens->data = data;
        tokens->cap = cap;
    }
    tokens->data[tokens->len++] = tok;
}

static bool sc_pp_charge_expansion(ScPpState *pp, ScSpan span, size_t count) {
    if (count > SC_PP_MAX_EXPANSION_WORK - pp->expansion_work) {
        return sc_pp_macro_error(pp, span, "macro expansion exceeds the preprocessing token limit");
    }
    pp->expansion_work += count;
    return true;
}

static bool sc_pp_add_replacement(ScPpState *pp, ScPpTokens *out, ScPpToken token) {
    if (!sc_pp_charge_expansion(pp, token.token.span, 1)) return false;
    sc_pp_push(out, token);
    return true;
}

static bool sc_pp_hidden(const ScPpHide *hide, ScSymId name) {
    for (; hide != nullptr; hide = hide->next) {
        if (hide->name == name) return true;
    }
    return false;
}

static const ScPpHide *sc_pp_hide(ScPpState *pp, const ScPpHide *hide, ScSymId name) {
    ScPpHide *entry = sc_arena_alloc(pp->arena, ScPpHide);
    *entry = (ScPpHide){ .name = name, .next = hide };
    return entry;
}

static const ScPpHide *sc_pp_intersect(ScPpState *pp, const ScPpHide *a, const ScPpHide *b) {
    if (a == b) return a;
    const ScPpHide *result = nullptr;
    for (; a != nullptr && b != nullptr; a = a->next) {
        if (sc_pp_hidden(b, a->name)) result = sc_pp_hide(pp, result, a->name);
    }
    return result;
}

static const ScPpHide *sc_pp_union(ScPpState *pp, const ScPpHide *a, const ScPpHide *b) {
    for (; b != nullptr; b = b->next) {
        if (!sc_pp_hidden(a, b->name)) a = sc_pp_hide(pp, a, b->name);
    }
    return a;
}

static const char *sc_pp_text(ScPpState *pp, const ScPpToken *token, size_t *len) {
    if (token->generated_spelling != SC_SYM_NONE) {
        *len = sc_intern_len(pp->intern, token->generated_spelling);
        return sc_intern_str(pp->intern, token->generated_spelling);
    }
    const ScSourceFile *file = sc_srcmgr_get(pp->srcmgr, token->spelling.file_id);
    if (file != nullptr) {
        *len = ((size_t)token->token.spelling_len_hi << 32) | token->spelling.len;
        return file->content + (((size_t)token->token.spelling_offset_hi << 32) | token->spelling.offset);
    }
    char number[32];
    *len = (size_t)snprintf(number, sizeof(number), "%llu", (unsigned long long)token->token.int_val);
    return sc_intern_str(pp->intern, sc_intern_n(pp->intern, number, *len));
}

static bool sc_pp_paste(ScPpState *pp, const ScPpToken *paste, ScPpToken left, ScPpToken right, ScPpToken *out) {
    if (left.token.kind == SC_TOK_EOF || right.token.kind == SC_TOK_EOF) {
        *out = left.token.kind == SC_TOK_EOF ? right : left;
        out->token.has_leading_space = left.token.has_leading_space;
        return true;
    }
    ScSpan span = paste->token.span;
    size_t a, b;
    const char *first = sc_pp_text(pp, &left, &a);
    const char *second = sc_pp_text(pp, &right, &b);
    if (a > SC_PP_MAX_GENERATED_SPELLING || b > SC_PP_MAX_GENERATED_SPELLING - a) {
        return sc_pp_macro_error(pp, span, "token pasting exceeds the generated spelling limit");
    }
    char *text = malloc(a + b + 1);
    if (text == nullptr) abort();
    memcpy(text, first, a);
    memcpy(text + a, second, b);
    text[a + b] = '\0';

    ScSourceManager source = {};
    sc_srcmgr_init(&source);
    ScFileId file = sc_srcmgr_add_buffer(&source, "<macro paste>", text, a + b);
    ScTokenVec tokens = {};
    ScDiagEngine diag = *pp->diag;
    diag.srcmgr = &source;
    diag.out = nullptr;
    diag.error_count = 0;
    bool ok = sc_lex_file(&source, pp->intern, &diag, file, &tokens) && !sc_diag_has_errors(&diag) &&
              tokens.len == 2 && tokens.data[0].span.len == a + b;
    /* Another macro can complete or stringize an invalid numeric literal. */
    bool pp_number = !ok && sc_lex_is_pp_number(text, a + b);
    if (ok || pp_number) {
        ScToken lexed = ok ? tokens.data[0] : (ScToken){ .kind = SC_TOK_PP_NUMBER };
        *out = (ScPpToken){ .token = lexed,
                            .spelling = paste->spelling,
                            .generated_spelling = sc_intern_n(pp->intern, text, a + b),
                            .hide = sc_pp_intersect(pp, left.hide, right.hide) };
        out->token.span = span;
        out->token.has_leading_space = left.token.has_leading_space;
    }
    free(text);
    sc_srcmgr_destroy(&source);
    sc_tokvec_destroy(&tokens);
    return ok || pp_number || sc_pp_macro_error(pp, span, "'##' must produce a single valid token");
}

static bool sc_pp_stringize(ScPpState *pp, ScToken marker, const ScPpToken *raw, size_t count,
                            ScPpToken *out) {
    size_t size = 0;
    for (size_t i = 0; i < count; ++i) {
        if (raw[i].token.kind == SC_TOK_EOF) continue;
        size_t len;
        (void)sc_pp_text(pp, &raw[i], &len);
        if (len >= SC_PP_MAX_GENERATED_SPELLING - size) {
            return sc_pp_macro_error(pp, marker.span, "stringification exceeds the generated spelling limit");
        }
        size += len + 1;
    }
    char *value = malloc(size + 1);
    char *spelling = malloc(2 * size + 3);
    if (value == nullptr || spelling == nullptr) abort();
    size_t used = 0, spelled = 0;
    bool space = false;
    spelling[spelled++] = '"';
    for (size_t i = 0; i < count; ++i) {
        const ScPpToken *tok = &raw[i];
        space |= tok->token.has_leading_space;
        if (tok->token.kind == SC_TOK_EOF) continue;
        if (used != 0 && space) {
            value[used++] = ' ';
            spelling[spelled++] = ' ';
        }
        space = false;
        size_t len;
        const char *text = sc_pp_text(pp, tok, &len);
        for (size_t c = 0; c < len; ++c) {
            value[used++] = text[c];
            if (text[c] == '"' || text[c] == '\\') spelling[spelled++] = '\\';
            spelling[spelled++] = text[c];
        }
    }
    spelling[spelled++] = '"';
    marker.kind = SC_TOK_STR_LIT;
    marker.sym = sc_intern_n(pp->intern, value, used);
    *out = (ScPpToken){ .token = marker, .generated_spelling = sc_intern_n(pp->intern, spelling, spelled) };
    free(spelling);
    free(value);
    return true;
}

static size_t sc_pp_macro_param(const ScPpState *pp, const ScMacro *m, ScToken token) {
    if (!sc_pp_identifier(token)) return SIZE_MAX;
    for (size_t p = 0; p < m->param_count; ++p) {
        if (m->params[p] == token.sym) return p;
    }
    return m->variadic && token.sym == pp->va_args ? m->param_count : SIZE_MAX;
}

/* Expansion consumes a stack whose last element is the next input token.
 * Replacement tokens go back onto this stack before the unconsumed source. */
static bool sc_pp_expand(ScPpState *pp, const ScPpToken *tokens, size_t count, ScPpTokens *out);

static const ScPpToken *sc_pp_arg_tokens(const ScPpTokens *raw, ScMacroArg arg) {
    return arg.count != 0 ? raw->data + arg.start : nullptr;
}

static bool sc_pp_expand_arg(ScPpState *pp, ScSpan span, const ScPpTokens *raw, ScMacroArg *arg) {
    if (arg->expanded) return true;
    if (!sc_recursion_enter(pp->diag, span)) return false;
    bool ok = sc_pp_expand(pp, sc_pp_arg_tokens(raw, *arg), arg->count, &arg->expansion);
    sc_recursion_leave(pp->diag);
    arg->expanded = true;
    return ok;
}

static bool sc_pp_read_args(ScPpState *pp, const ScMacro *m, ScPpTokens *input, ScSpan span,
                            ScPpTokens *raw, ScMacroArg *args, const ScPpHide **closing_hide) {
    --input->len; /* '(' */
    size_t index = 0, depth = 0;
    while (input->len > 0) {
        ScPpToken current = input->data[--input->len];
        ScTokKind kind = current.token.kind;
        if (depth == 0 && kind == SC_TOK_RPAREN) {
            *closing_hide = current.hide;
            if ((!m->variadic && m->param_count == 0 && raw->len != 0) ||
                (m->param_count != 0 && index + 1 < m->param_count)) {
                return sc_pp_macro_error(pp, span, "wrong number of macro arguments");
            }
            return true;
        }
        if (depth == 0 && kind == SC_TOK_COMMA && (!m->variadic || index < m->param_count)) {
            ++index;
            if (!m->variadic && index >= m->param_count) {
                return sc_pp_macro_error(pp, span, "wrong number of macro arguments");
            }
            args[index].start = raw->len;
        } else {
            if (kind == SC_TOK_LPAREN) ++depth;
            if (kind == SC_TOK_RPAREN) --depth;
            if (args != nullptr) ++args[index].count;
            sc_pp_push(raw, current);
        }
    }
    return sc_pp_macro_error(pp, span, "unterminated function-like macro invocation");
}

static bool sc_pp_substitute(ScPpState *pp, const ScMacro *macro, const ScToken *body, size_t count,
                             ScSpan call, const ScPpTokens *raw, ScMacroArg *args, ScPpTokens *out);

static bool sc_pp_finish_pastes(ScPpState *pp, ScSpan call, ScPpTokens *tokens) {
    size_t used = 0;
    for (size_t i = 0; i < tokens->len; ++i) {
        ScPpToken current = tokens->data[i];
        if (current.paste_operator) {
            if (used == 0 || i + 1 == tokens->len || tokens->data[i + 1].paste_operator) {
                return sc_pp_macro_error(pp, call, "'##' requires tokens on both sides");
            }
            if (!sc_pp_paste(pp, &current, tokens->data[used - 1], tokens->data[++i], &tokens->data[used - 1])) {
                return false;
            }
        } else {
            tokens->data[used++] = current;
        }
    }
    tokens->len = used;
    return true;
}

static bool sc_pp_substitute(ScPpState *pp, const ScMacro *macro, const ScToken *body, size_t count,
                             ScSpan call, const ScPpTokens *raw, ScMacroArg *args, ScPpTokens *out) {
    for (size_t i = 0; i < count; ++i) {
        size_t start = i;
        bool stringify = macro->function_like && body[i].kind == SC_TOK_HASH;
        if (stringify && ++i == count) return sc_pp_macro_error(pp, call, "'#' requires a macro parameter");
        ScToken tok = body[i];
        ScPpToken replacement = { .token = tok, .spelling = tok.span,
                                   .paste_operator = tok.kind == SC_TOK_HASH2 };
        replacement.token.span = call;
        size_t p = sc_pp_macro_param(pp, macro, tok);
        if (macro->variadic && sc_pp_identifier(tok) && tok.sym == pp->va_opt) {
            if (++i == count || body[i].kind != SC_TOK_LPAREN) {
                return sc_pp_macro_error(pp, call, "expected '(' after __VA_OPT__");
            }
            size_t first = i + 1, depth = 1;
            while (++i < count) {
                if (body[i].kind == SC_TOK_LPAREN) ++depth;
                if (body[i].kind == SC_TOK_RPAREN && --depth == 0) break;
                if (sc_pp_identifier(body[i]) && body[i].sym == pp->va_opt) {
                    return sc_pp_macro_error(pp, call, "__VA_OPT__ cannot contain another __VA_OPT__");
                }
            }
            if (i == count) return sc_pp_macro_error(pp, call, "unterminated __VA_OPT__");
            ScMacroArg *variadic = &args[macro->param_count];
            if (!sc_pp_expand_arg(pp, call, raw, variadic)) return false;
            ScPpTokens optional = {};
            bool ok = variadic->expansion.len == 0 ||
                      (sc_pp_substitute(pp, macro, body + first, i - first, call, raw, args, &optional) &&
                       sc_pp_finish_pastes(pp, call, &optional));
            if (ok && stringify) {
                ok = sc_pp_stringize(pp, replacement.token, optional.data, optional.len, &replacement);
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
            ScMacroArg *arg = &args[p];
            const ScPpToken *data = sc_pp_arg_tokens(raw, *arg);
            size_t len = arg->count;
            if (stringify) {
                if (!sc_pp_stringize(pp, replacement.token, data, len, &replacement)) return false;
            } else {
                bool adjacent_paste = (i > 0 && body[i - 1].kind == SC_TOK_HASH2) ||
                                      (i + 1 < count && body[i + 1].kind == SC_TOK_HASH2);
                if (!adjacent_paste) {
                    if (!sc_pp_expand_arg(pp, call, raw, arg)) return false;
                    data = arg->expansion.data;
                    len = arg->expansion.len;
                }
                if (len != 0) {
                    for (size_t j = 0; j < len; ++j) {
                        ScPpToken sub = data[j];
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
        replacement.token.has_leading_space = body[start].has_leading_space;
        if (!sc_pp_add_replacement(pp, out, replacement)) return false;
    }
    return true;
}

static bool sc_pp_expand_macro(ScPpState *pp, const ScMacro *macro, ScPpToken name, ScPpTokens *input) {
    ScSpan call = name.token.span;
    size_t count = macro->param_count + macro->variadic;
    ScMacroArg *args = count != 0 ? calloc(count, sizeof(*args)) : nullptr;
    if (count != 0 && args == nullptr) abort();
    ScPpTokens raw = {}, body = {};
    const ScPpHide *closing_hide = nullptr;
    bool ok = sc_pp_charge_expansion(pp, call, 1) &&
              (!macro->function_like || sc_pp_read_args(pp, macro, input, call, &raw, args, &closing_hide)) &&
              sc_pp_substitute(pp, macro, macro->body, macro->body_len, call, &raw, args, &body) &&
              sc_pp_finish_pastes(pp, call, &body);
    if (ok) {
        const ScPpHide *hide = macro->function_like ? sc_pp_intersect(pp, name.hide, closing_hide) : name.hide;
        hide = sc_pp_hide(pp, hide, macro->name);
        size_t used = 0;
        bool gap = false;
        for (size_t i = 0; i < body.len; ++i) {
            ScPpToken sub = body.data[i];
            gap |= sub.token.has_leading_space;
            if (sub.token.kind == SC_TOK_EOF) continue;
            sub.token.has_leading_space = used == 0 ? name.token.has_leading_space : gap;
            sub.hide = sc_pp_union(pp, hide, sub.hide);
            body.data[used++] = sub;
            gap = false;
        }
        if (used == 0 && input->len != 0) {
            input->data[input->len - 1].token.has_leading_space |= name.token.has_leading_space;
        }
        for (size_t i = used; i > 0; --i) sc_pp_push(input, body.data[i - 1]);
    }
    for (size_t i = 0; i < count; ++i) free(args[i].expansion.data);
    free(args);
    free(raw.data);
    free(body.data);
    return ok;
}

static bool sc_pp_expand(ScPpState *pp, const ScPpToken *tokens, size_t count, ScPpTokens *out) {
    ScPpTokens input = {};
    for (size_t i = count; i > 0; --i) sc_pp_push(&input, tokens[i - 1]);
    bool ok = true;
    while (input.len > 0 && ok) {
        ScPpToken item = input.data[--input.len];
        ScToken tok = item.token;
        const ScMacro *m = sc_pp_identifier(tok) ? sc_pp_find_macro(pp, tok.sym) : nullptr;
        if (m != nullptr && !sc_pp_hidden(item.hide, m->name) &&
            (!m->function_like || (input.len > 0 && input.data[input.len - 1].token.kind == SC_TOK_LPAREN))) {
            ok = sc_pp_expand_macro(pp, m, item, &input);
        } else {
            sc_pp_push(out, item);
        }
    }
    free(input.data);
    return ok;
}

static bool sc_pp_expand_line(ScPpState *pp, const ScToken *raw, size_t count, ScPpTokens *out) {
    ScPpTokens source = {};
    for (size_t i = 0; i < count; ++i) {
        sc_pp_push(&source, (ScPpToken){ .token = raw[i], .spelling = raw[i].span });
    }
    bool ok = sc_pp_expand(pp, source.data, source.len, out);
    free(source.data);
    return ok;
}

static void sc_pp_token_error(ScPpState *pp, const ScPpToken *token, const char *message, const char *help) {
    ScSpan span = token->token.span, spelling = token->spelling;
    const char *location = token->generated_spelling == SC_SYM_NONE ? "token in the macro definition" :
                                                                     "token formed by this '##'";
    ScDiagLabel label = { .span = spelling, .message = location };
    bool show_spelling = spelling.file_id != SC_FILE_NONE &&
                         (spelling.file_id != span.file_id || spelling.offset != span.offset || spelling.len != span.len);
    sc_diag_emit(pp->diag, SC_DIAG_ERROR, "SC0029", span, message, &label, show_spelling ? 1 : 0, nullptr, help);
}

static bool sc_pp_validate_source_token(ScPpState *pp, const ScPpToken *token) {
    if (token->token.kind == SC_TOK_PP_NUMBER) {
        sc_pp_token_error(pp, token, "invalid numeric literal after preprocessing",
                          "Check the literal's digits, separators, and suffix after macro expansion.");
        return false;
    }
    return true;
}

static bool sc_pp_push_source_token(ScPpState *pp, ScTokenVec *out, const ScPpToken *token) {
    if (!sc_pp_validate_source_token(pp, token)) return false;
    sc_tokvec_push(out, token->token);
    return true;
}

static bool sc_pp_expand_source(ScPpState *pp, const ScToken *raw, size_t count, ScTokenVec *out) {
    while (count != 0 && (!sc_pp_identifier(*raw) || sc_pp_find_macro(pp, raw->sym) == nullptr)) {
        ScPpToken token = { .token = *raw++ };
        if (!sc_pp_push_source_token(pp, out, &token)) return false;
        --count;
    }
    if (count == 0) return true;
    ScPpTokens expanded = {};
    bool ok = sc_pp_expand_line(pp, raw, count, &expanded);
    if (ok) {
        for (size_t i = 0; i < expanded.len; ++i) {
            ok = sc_pp_push_source_token(pp, out, &expanded.data[i]);
            if (!ok) break;
        }
    }
    free(expanded.data);
    return ok;
}

typedef struct ScPpValue {
    uint64_t bits;
    bool is_unsigned;
} ScPpValue;

typedef struct ScPpIntegerExpr {
    ScPpState *pp;
    const ScPpToken *tokens;
    size_t count, pos;
    ScSpan span;
    bool valid;
} ScPpIntegerExpr;

static bool sc_pp_take(ScPpIntegerExpr *expr, ScTokKind kind) {
    if (expr->pos == expr->count || expr->tokens[expr->pos].token.kind != kind) return false;
    ++expr->pos;
    return true;
}

static void sc_pp_integer_error(ScPpIntegerExpr *expr, const ScPpToken *token, const char *message, const char *help) {
    if (!expr->valid) return;
    ScPpToken fallback = { .token = { .span = expr->span } };
    sc_pp_token_error(expr->pp, token == nullptr ? &fallback : token, message, help);
    expr->valid = false;
}

static void sc_pp_expected_token(ScPpIntegerExpr *expr, const char *message, const char *help) {
    const ScPpToken *token = nullptr;
    if (expr->count != 0) {
        size_t pos = expr->pos < expr->count ? expr->pos : expr->count - 1;
        token = &expr->tokens[pos];
    }
    sc_pp_integer_error(expr, token, message, help);
}

static unsigned sc_pp_precedence(ScTokKind op) {
    switch (op) {
        case SC_TOK_PIPEPIPE: return 1;
        case SC_TOK_AMPAMP: return 2;
        case SC_TOK_PIPE: return 3;
        case SC_TOK_CARET: return 4;
        case SC_TOK_AMP: return 5;
        case SC_TOK_EQEQ: case SC_TOK_BANG_EQ: return 6;
        case SC_TOK_LT: case SC_TOK_LT_EQ: case SC_TOK_GT: case SC_TOK_GT_EQ: return 7;
        case SC_TOK_LSHIFT: case SC_TOK_RSHIFT: return 8;
        case SC_TOK_PLUS: case SC_TOK_MINUS: return 9;
        case SC_TOK_STAR: case SC_TOK_SLASH: case SC_TOK_PERCENT: return 10;
        default: return 0;
    }
}

static ScPpValue sc_pp_arithmetic_error(ScPpIntegerExpr *expr, const ScPpToken *operation, const char *message,
                                        const char *help) {
    sc_pp_integer_error(expr, operation, message, help);
    return (ScPpValue){};
}

static ScPpValue sc_pp_apply_op(ScPpIntegerExpr *expr, const ScPpToken *operation, ScPpValue left, ScPpValue right,
                               bool evaluate) {
    uint64_t a = left.bits, b = right.bits;
    int64_t sa = (int64_t)a, sb = (int64_t)b, signed_result;
    bool is_unsigned = left.is_unsigned || right.is_unsigned;
    ScTokKind op = operation->token.kind;
    switch (op) {
        case SC_TOK_PIPEPIPE: return (ScPpValue){ .bits = a != 0 || b != 0 };
        case SC_TOK_AMPAMP: return (ScPpValue){ .bits = a != 0 && b != 0 };
        case SC_TOK_PIPE: return (ScPpValue){ a | b, is_unsigned };
        case SC_TOK_CARET: return (ScPpValue){ a ^ b, is_unsigned };
        case SC_TOK_AMP: return (ScPpValue){ a & b, is_unsigned };
        case SC_TOK_EQEQ: return (ScPpValue){ .bits = a == b };
        case SC_TOK_BANG_EQ: return (ScPpValue){ .bits = a != b };
        case SC_TOK_LT: return (ScPpValue){ .bits = is_unsigned ? a < b : sa < sb };
        case SC_TOK_LT_EQ: return (ScPpValue){ .bits = is_unsigned ? a <= b : sa <= sb };
        case SC_TOK_GT: return (ScPpValue){ .bits = is_unsigned ? a > b : sa > sb };
        case SC_TOK_GT_EQ: return (ScPpValue){ .bits = is_unsigned ? a >= b : sa >= sb };
        case SC_TOK_LSHIFT:
        case SC_TOK_RSHIFT:
            if (!evaluate) return (ScPpValue){ 0, left.is_unsigned };
            if (b >= 64) {
                return sc_pp_arithmetic_error(expr, operation, "invalid shift count in preprocessing integer expression",
                                              "Use a shift count between 0 and 63.");
            }
            if (op == SC_TOK_LSHIFT && !left.is_unsigned) {
                if (sa < 0) {
                    return sc_pp_arithmetic_error(expr, operation, "left shift of a negative signed value",
                                                  "Use a nonnegative operand or an unsigned value.");
                }
                if (a > (uint64_t)INT64_MAX >> b) break;
            }
            return (ScPpValue){ op == SC_TOK_LSHIFT ? a << b :
                                left.is_unsigned ? a >> b : (uint64_t)(sa >> b), left.is_unsigned };
        case SC_TOK_PLUS:
            if (evaluate && !is_unsigned && ckd_add(&signed_result, sa, sb)) break;
            return (ScPpValue){ a + b, is_unsigned };
        case SC_TOK_MINUS:
            if (evaluate && !is_unsigned && ckd_sub(&signed_result, sa, sb)) break;
            return (ScPpValue){ a - b, is_unsigned };
        case SC_TOK_STAR:
            if (evaluate && !is_unsigned && ckd_mul(&signed_result, sa, sb)) break;
            return (ScPpValue){ a * b, is_unsigned };
        case SC_TOK_SLASH:
        case SC_TOK_PERCENT:
            if (!evaluate) return (ScPpValue){ 0, is_unsigned };
            if (b == 0) {
                const char *message = op == SC_TOK_SLASH ? "division by zero in preprocessing integer expression" :
                                                          "remainder by zero in preprocessing integer expression";
                return sc_pp_arithmetic_error(expr, operation, message, "Use a nonzero divisor.");
            }
            if (!is_unsigned && sa == INT64_MIN && sb == -1) {
                const char *message = op == SC_TOK_SLASH ? "signed division overflows in preprocessing integer expression" :
                                                          "signed remainder requires a representable quotient";
                return sc_pp_arithmetic_error(expr, operation, message,
                                              "Use a different dividend or divisor for the smallest signed integer.");
            }
            return (ScPpValue){ op == SC_TOK_SLASH ? (is_unsigned ? a / b : (uint64_t)(sa / sb)) :
                                                    (is_unsigned ? a % b : (uint64_t)(sa % sb)), is_unsigned };
        default:
            return sc_pp_arithmetic_error(expr, operation, "unsupported operator in preprocessing integer expression",
                                          "Use integer arithmetic, comparison, or logical operators.");
    }
    return sc_pp_arithmetic_error(expr, operation, "signed overflow in preprocessing integer expression",
                                  "Choose operands that keep the signed result within the 64-bit range.");
}

static ScPpValue sc_pp_parse_integer_expr(ScPpIntegerExpr *expr, unsigned precedence, bool evaluate);

static ScPpValue sc_pp_parse_integer_operand(ScPpIntegerExpr *expr, bool evaluate) {
    if (expr->pos < expr->count) {
        const ScPpToken *operand = &expr->tokens[expr->pos++];
        ScToken tok = operand->token;
        if (tok.kind == SC_TOK_LPAREN) {
            ScPpValue result = sc_pp_parse_integer_expr(expr, 0, evaluate);
            if (!sc_pp_take(expr, SC_TOK_RPAREN)) {
                sc_pp_expected_token(expr, "expected ')' in preprocessing integer expression",
                                     "Close the parenthesized expression before the next token.");
            }
            return result;
        }
        if (tok.kind == SC_TOK_INT_LIT || tok.kind == SC_TOK_CHAR_LIT) {
            bool large_integer = tok.kind == SC_TOK_INT_LIT && tok.int_val > INT64_MAX;
            if (large_integer && tok.int_is_decimal && !tok.int_is_unsigned) {
                sc_pp_integer_error(expr, operand, "decimal integer literal exceeds the signed 64-bit range",
                                    "Use a smaller signed value or add a U suffix for an unsigned value.");
                return (ScPpValue){};
            }
            return (ScPpValue){ tok.int_val, tok.int_is_unsigned || large_integer };
        }
        if (tok.kind == SC_TOK_FLOAT_LIT) {
            sc_pp_integer_error(expr, operand, "floating-point operand in preprocessing integer expression",
                                "Use an integer literal instead.");
            return (ScPpValue){};
        }
        if (sc_pp_identifier(tok)) {
            if (tok.kind == SC_TOK_IDENT && tok.sym == expr->pp->defined) {
                sc_pp_integer_error(expr, operand, "'defined' requires a direct #if or #elif expression",
                                    "Use a macro that expands to an integer here.");
            }
            return (ScPpValue){ .bits = tok.kind == SC_TOK_KW_TRUE };
        }
        if (tok.kind == SC_TOK_PLUS || tok.kind == SC_TOK_MINUS || tok.kind == SC_TOK_TILDE || tok.kind == SC_TOK_BANG) {
            ScPpValue result = sc_pp_parse_integer_expr(expr, 11, evaluate);
            if (tok.kind == SC_TOK_MINUS) return sc_pp_apply_op(expr, operand, (ScPpValue){}, result, evaluate);
            if (tok.kind == SC_TOK_TILDE) result.bits = ~result.bits;
            if (tok.kind == SC_TOK_BANG) result = (ScPpValue){ .bits = result.bits == 0 };
            return result;
        }
        sc_pp_integer_error(expr, operand, "expected an integer operand in preprocessing expression",
                            "Replace this token with an integer operand.");
        return (ScPpValue){};
    }
    sc_pp_expected_token(expr, "expected an integer operand in preprocessing expression",
                         "Add the missing integer operand.");
    return (ScPpValue){};
}

static ScPpValue sc_pp_parse_integer_expr(ScPpIntegerExpr *expr, unsigned precedence, bool evaluate) {
    if (!sc_recursion_enter(expr->pp->diag, expr->span)) {
        expr->valid = false;
        return (ScPpValue){};
    }
    ScPpValue left = sc_pp_parse_integer_operand(expr, evaluate);
    while (expr->valid && expr->pos < expr->count) {
        const ScPpToken *operation = &expr->tokens[expr->pos];
        unsigned next = sc_pp_precedence(operation->token.kind);
        if (next == 0 || next < precedence) break;
        ++expr->pos;
        bool take_right = !((operation->token.kind == SC_TOK_PIPEPIPE && left.bits != 0) ||
                            (operation->token.kind == SC_TOK_AMPAMP && left.bits == 0));
        ScPpValue right = sc_pp_parse_integer_expr(expr, next + 1, evaluate && take_right);
        left = sc_pp_apply_op(expr, operation, left, right, evaluate);
    }
    if (expr->valid && precedence == 0 && sc_pp_take(expr, SC_TOK_QUESTION)) {
        ScPpValue yes = sc_pp_parse_integer_expr(expr, 0, evaluate && left.bits != 0);
        if (!sc_pp_take(expr, SC_TOK_COLON)) {
            sc_pp_expected_token(expr, "expected ':' in preprocessing integer expression",
                                 "Separate the two branches of the conditional expression with ':'.");
        }
        ScPpValue no = expr->valid ? sc_pp_parse_integer_expr(expr, 0, evaluate && left.bits == 0) : (ScPpValue){};
        left = (ScPpValue){ left.bits != 0 ? yes.bits : no.bits, yes.is_unsigned || no.is_unsigned };
    }
    sc_recursion_leave(expr->pp->diag);
    return left;
}

static bool sc_pp_eval_integer_expr(ScPpState *pp, ScSpan span, const ScToken *line, size_t count,
                                    ScPpValue *result) {
    ScPpTokens expanded = {};
    bool ok = sc_pp_expand_line(pp, line, count, &expanded);
    for (size_t i = 0; ok && i < expanded.len; ++i) ok = sc_pp_validate_source_token(pp, &expanded.data[i]);
    if (ok) {
        ScPpIntegerExpr expr = { .pp = pp, .tokens = expanded.data, .count = expanded.len, .span = span, .valid = true };
        *result = sc_pp_parse_integer_expr(&expr, 0, true);
        if (expr.pos != expr.count) {
            sc_pp_expected_token(&expr, "unexpected token in preprocessing integer expression",
                                 "Add an operator between operands or remove the extra token.");
        }
        ok = expr.valid;
    }
    free(expanded.data);
    return ok;
}

static bool sc_pp_eval_if_expr(ScPpState *pp, ScSpan span, const ScToken *line, size_t count, bool *result) {
    ScTokenVec prepared = {};
    bool ok = true;
    for (size_t i = 0; i < count; ++i) {
        ScToken tok = line[i];
        if (tok.kind == SC_TOK_IDENT && tok.sym == pp->defined) {
            ++i;
            bool parens = i < count && line[i].kind == SC_TOK_LPAREN;
            if (parens) ++i;
            if (i == count || !sc_pp_identifier(line[i]) ||
                (parens && (i + 1 == count || line[i + 1].kind != SC_TOK_RPAREN))) {
                ok = sc_pp_macro_error(pp, tok.span, "'defined' requires a macro name");
                break;
            }
            tok.kind = SC_TOK_INT_LIT;
            tok.int_val = sc_pp_find_macro(pp, line[i].sym) != nullptr;
            if (parens) ++i;
        }
        sc_tokvec_push(&prepared, tok);
    }
    ScPpValue value = {};
    if (ok) ok = sc_pp_eval_integer_expr(pp, span, prepared.data, prepared.len, &value);
    *result = value.bits != 0;
    sc_tokvec_destroy(&prepared);
    return ok;
}

static bool sc_pp_parent_active(const bool *active_stack, uint32_t depth) {
    for (uint32_t i = 0; i < depth; ++i) {
        if (!active_stack[i]) return false;
    }
    return true;
}

static bool sc_pp_process_file(ScPpState *pp, ScFileId file_id, ScTokenVec *out);

static bool sc_pp_include(ScPpState *pp, ScFileId current, ScSpan span,
                          const ScToken *line, size_t count, ScTokenVec *out) {
    ScPpTokens expanded = {};
    /* A directly written header name is already a single preprocessing item. */
    bool literal = count != 0 && (line[0].kind == SC_TOK_STR_LIT || line[0].kind == SC_TOK_LT);
    bool ok = true;
    if (literal) {
        for (size_t i = 0; i < count; ++i) {
            sc_pp_push(&expanded, (ScPpToken){ .token = line[i], .spelling = line[i].span });
        }
    } else {
        ok = sc_pp_expand_line(pp, line, count, &expanded);
    }
    const char *header = nullptr;
    char angle[1024];
    if (ok && expanded.len == 1 && expanded.data[0].token.kind == SC_TOK_STR_LIT) {
        header = sc_intern_str(pp->intern, expanded.data[0].token.sym);
    } else if (ok && expanded.len > 2 && expanded.data[0].token.kind == SC_TOK_LT &&
               expanded.data[expanded.len - 1].token.kind == SC_TOK_GT) {
        size_t used = 0;
        for (size_t i = 1; i + 1 < expanded.len; ++i) {
            size_t len;
            const char *text = sc_pp_text(pp, &expanded.data[i], &len);
            if (len >= sizeof(angle) - used || expanded.data[i].token.kind == SC_TOK_GT) {
                ok = false;
                break;
            }
            memcpy(angle + used, text, len);
            used += len;
        }
        angle[used] = '\0';
        if (ok) header = angle;
    }
    free(expanded.data);
    if (header == nullptr) {
        sc_diag_error(pp->diag, "SC0024", span, "expected a header name after #include");
        return false;
    }
    if (sc_pp_is_curated_std_header(header)) return true;
    ScFileId file = sc_pp_resolve_include(pp, current, header);
    if (file == SC_FILE_NONE) {
        sc_diag_error(pp->diag, "SC0025", span, "included file not found");
        return false;
    }
    ++pp->include_depth;
    ok = sc_pp_process_file(pp, file, out);
    --pp->include_depth;
    return ok;
}

static bool sc_pp_embed_parameter_error(ScPpState *pp, ScSpan span, const char *message) {
    sc_diag_emit(pp->diag, SC_DIAG_ERROR, "SC0030", span, message, nullptr, 0, nullptr,
                 "Use a single limit(...) parameter with a nonnegative integer expression.");
    return false;
}

static bool sc_pp_embed_limit(ScPpState *pp, const ScToken *line, size_t count, uint64_t *limit) {
    if (count == 0) return true;
    const char *name = sc_pp_identifier(line[0]) ? sc_intern_str(pp->intern, line[0].sym) : "";
    if (strcmp(name, "limit") != 0 && strcmp(name, "__limit__") != 0) {
        return sc_pp_embed_parameter_error(pp, line[0].span, "unsupported #embed parameter; expected limit(...)");
    }
    if (count < 2 || line[1].kind != SC_TOK_LPAREN) {
        return sc_pp_embed_parameter_error(pp, line[0].span, "expected '(' after #embed limit");
    }

    size_t end = 2, depth = 1;
    for (; end < count; ++end) {
        if (line[end].kind == SC_TOK_LPAREN) ++depth;
        else if (line[end].kind == SC_TOK_RPAREN && --depth == 0) break;
    }
    if (end == count) {
        return sc_pp_embed_parameter_error(pp, line[0].span, "expected ')' after #embed limit expression");
    }
    if (end + 1 < count) {
        return sc_pp_embed_parameter_error(pp, line[end + 1].span, "remove the extra #embed parameter");
    }

    ScPpValue value;
    if (!sc_pp_eval_integer_expr(pp, line[0].span, line + 2, end - 2, &value)) return false;
    if (!value.is_unsigned && (int64_t)value.bits < 0) {
        return sc_pp_embed_parameter_error(pp, line[0].span, "#embed limit must be nonnegative");
    }
    *limit = value.bits;
    return true;
}

static bool sc_pp_embed(ScPpState *pp, ScFileId current, ScSpan span,
                        const ScToken *line, size_t count, ScTokenVec *out) {
    if (count == 0 || line[0].kind != SC_TOK_STR_LIT) {
        sc_diag_error(pp->diag, "SC0027", span, "expected quoted file path after #embed");
        return false;
    }
    uint64_t limit = UINT64_MAX;
    if (!sc_pp_embed_limit(pp, line + 1, count - 1, &limit)) return false;

    ScToken path = line[0];
    ScFileId file = sc_pp_resolve_include(pp, current, sc_intern_str(pp->intern, path.sym));
    if (file == SC_FILE_NONE) {
        sc_diag_error(pp->diag, "SC0028", path.span, "#embed file not found");
        return false;
    }
    const ScSourceFile *resource = sc_srcmgr_get(pp->srcmgr, file);
    size_t len = limit < resource->len ? (size_t)limit : resource->len;
    for (size_t i = 0; i < len; ++i) {
        if (i > 0) sc_tokvec_push(out, (ScToken){ .kind = SC_TOK_COMMA, .span = path.span });
        sc_tokvec_push(out, (ScToken){
            .kind = SC_TOK_INT_LIT,
            .span = path.span,
            .int_val = (uint8_t)resource->content[i],
            .int_is_unsigned = true,
        });
    }
    return true;
}

static bool sc_pp_process_file(ScPpState *pp, ScFileId file_id, ScTokenVec *out) {
    if (pp->include_depth >= SC_PP_MAX_INCLUDE_DEPTH) {
        sc_diag_error(pp->diag, "SC0020", sc_span_make(file_id, 0, 1),
                      "#include nesting depth exceeded");
        return false;
    }

    ScTokenVec raw = {};
    sc_tokvec_init(&raw);
    if (!sc_lex_file(pp->srcmgr, pp->intern, pp->diag, file_id, &raw)) {
        sc_tokvec_destroy(&raw);
        return false;
    }

    bool active_stack[SC_PP_MAX_IF_DEPTH] = {};
    bool taken_stack[SC_PP_MAX_IF_DEPTH] = {};
    uint32_t if_depth = 0;

    size_t i = 0;
    bool ok = true;

    while (i < raw.len && raw.data[i].kind != SC_TOK_EOF) {
        bool currently_active = sc_pp_parent_active(active_stack, if_depth);

        ScToken tok = raw.data[i];
        if (tok.kind == SC_TOK_HASH && tok.at_bol) {
            i++;
            /* Collect all tokens on this directive line */
            size_t line_start = i;
            while (i < raw.len && raw.data[i].kind != SC_TOK_EOF && !raw.data[i].at_bol) {
                i++;
            }
            size_t line_end = i;
            if (line_start == line_end) {
                continue; /* Empty # directive */
            }
            ScToken dir = raw.data[line_start];
            const char *dir_name = (dir.kind == SC_TOK_IDENT || dir.kind == SC_TOK_KW_IF ||
                                    dir.kind == SC_TOK_KW_ELSE)
                                       ? sc_intern_str(pp->intern, dir.sym)
                                       : "";

            if (strcmp(dir_name, "ifdef") == 0 || strcmp(dir_name, "ifndef") == 0) {
                if (if_depth >= SC_PP_MAX_IF_DEPTH) {
                    sc_diag_error(pp->diag, "SC0021", dir.span, "#if nesting too deep");
                    ok = false;
                    break;
                }
                bool cond = false;
                if (currently_active && line_start + 1 < line_end) {
                    ScToken id_tok = raw.data[line_start + 1];
                    bool is_def = sc_pp_find_macro(pp, id_tok.sym) != nullptr;
                    cond = (dir_name[2] == 'n') ? !is_def : is_def;
                }
                active_stack[if_depth] = currently_active && cond;
                taken_stack[if_depth] = cond;
                if_depth++;
            } else if (strcmp(dir_name, "if") == 0) {
                if (if_depth >= SC_PP_MAX_IF_DEPTH) {
                    sc_diag_error(pp->diag, "SC0021", dir.span, "#if nesting too deep");
                    ok = false;
                    break;
                }
                bool cond = false;
                if (currently_active && !sc_pp_eval_if_expr(pp, dir.span, raw.data + line_start + 1,
                                                            line_end - line_start - 1, &cond)) {
                    ok = false;
                    break;
                }
                active_stack[if_depth] = cond;
                taken_stack[if_depth] = cond;
                if_depth++;
            } else if (strcmp(dir_name, "elif") == 0 || strcmp(dir_name, "else") == 0) {
                bool is_else = dir.kind == SC_TOK_KW_ELSE;
                if (if_depth == 0) {
                    sc_diag_error(pp->diag, "SC0022", dir.span, "#elif or #else without matching #if");
                    ok = false;
                    break;
                }
                bool available = sc_pp_parent_active(active_stack, if_depth - 1) && !taken_stack[if_depth - 1];
                bool cond = is_else && available;
                if (available && !is_else && !sc_pp_eval_if_expr(pp, dir.span, raw.data + line_start + 1,
                                                                line_end - line_start - 1, &cond)) {
                    ok = false;
                    break;
                }
                active_stack[if_depth - 1] = cond;
                taken_stack[if_depth - 1] |= cond || is_else;
            } else if (strcmp(dir_name, "endif") == 0) {
                if (if_depth == 0) {
                    sc_diag_error(pp->diag, "SC0023", dir.span, "#endif without matching #if");
                    ok = false;
                    break;
                }
                if_depth--;
            } else if (!currently_active) {
                continue;
            } else if (strcmp(dir_name, "define") == 0) {
                ok = sc_pp_parse_define(pp, dir.span, raw.data + line_start + 1, line_end - line_start - 1);
                if (!ok) break;
            } else if (strcmp(dir_name, "undef") == 0) {
                if (line_start + 1 < line_end) {
                    sc_pp_undef(pp, raw.data[line_start + 1].sym);
                }
            } else if (strcmp(dir_name, "embed") == 0) {
                ok = sc_pp_embed(pp, file_id, dir.span, raw.data + line_start + 1, line_end - line_start - 1, out);
                if (!ok) break;
            } else if (strcmp(dir_name, "include") == 0) {
                ok = sc_pp_include(pp, file_id, dir.span, raw.data + line_start + 1, line_end - line_start - 1, out);
                if (!ok) break;
            }
            continue;
        }

        size_t start = i++;
        while (i < raw.len && raw.data[i].kind != SC_TOK_EOF &&
               !(raw.data[i].kind == SC_TOK_HASH && raw.data[i].at_bol)) ++i;
        if (currently_active && !sc_pp_expand_source(pp, raw.data + start, i - start, out)) {
            ok = false;
            break;
        }
    }

    if (ok && if_depth > 0) {
        sc_diag_error(pp->diag, "SC0026", sc_span_make(file_id, 0, 1),
                      "unterminated #if/#ifdef directive");
        ok = false;
    }

    sc_tokvec_destroy(&raw);
    return ok;
}

bool sc_preprocess_file(ScArena *arena,
                        ScSourceManager *srcmgr,
                        ScInterner *intern,
                        ScDiagEngine *diag,
                        ScFileId root_file,
                        const ScPpOptions *opts,
                        ScTokenVec *out_tokens) {
    ScPpState pp = {
        .arena = arena,
        .srcmgr = srcmgr,
        .intern = intern,
        .diag = diag,
        .opts = opts,
        .defined = sc_intern(intern, "defined"),
        .va_args = sc_intern(intern, "__VA_ARGS__"),
        .va_opt = sc_intern(intern, "__VA_OPT__"),
    };
    sc_pp_define_int(&pp, "__SAFEC23__", 1);
    sc_pp_define_int(&pp, "__STDC_VERSION__", 202311);

    bool ok = sc_pp_process_file(&pp, root_file, out_tokens);
    free(pp.macros);

    if (ok) {
        ScToken eof = {
            .kind = SC_TOK_EOF,
            .span = sc_span_make(root_file, 0, 0),
        };
        sc_tokvec_push(out_tokens, eof);
    }
    return ok;
}

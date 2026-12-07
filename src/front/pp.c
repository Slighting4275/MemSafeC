#include "front/pp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct ScMacro {
    ScSymId name;
    ScToken *body;
    size_t body_len;
    bool active;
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

static void sc_pp_define(ScPpState *pp, ScSymId name, const ScToken *body, size_t body_len) {
    ScToken *copy = nullptr;
    if (body_len > 0) {
        copy = sc_arena_alloc_array(pp->arena, ScToken, body_len);
        memcpy(copy, body, body_len * sizeof(ScToken));
    }
    ScMacro *existing = sc_pp_find_macro(pp, name);
    if (existing != nullptr) {
        existing->body = copy;
        existing->body_len = body_len;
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
    pp->macros[pp->macro_count++] = (ScMacro){
        .name = name,
        .body = copy,
        .body_len = body_len,
        .active = false,
    };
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
    sc_pp_define(pp, sc_intern(pp->intern, name), &tok, 1);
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

static void sc_pp_expand_token(ScPpState *pp, ScToken tok, ScTokenVec *out) {
    if (tok.kind == SC_TOK_IDENT) {
        ScMacro *m = sc_pp_find_macro(pp, tok.sym);
        if (m != nullptr && !m->active) {
            m->active = true;
            for (size_t i = 0; i < m->body_len; ++i) {
                ScToken sub = m->body[i];
                sub.span = tok.span;
                sc_pp_expand_token(pp, sub, out);
            }
            m->active = false;
            return;
        }
    }
    sc_tokvec_push(out, tok);
}

static bool sc_pp_eval_if_expr(ScPpState *pp, const ScToken *line, size_t n) {
    if (n == 0) {
        return false;
    }
    size_t idx = 0;
    bool negate = false;
    if (line[idx].kind == SC_TOK_BANG) {
        negate = true;
        idx++;
    }
    if (idx >= n) {
        return false;
    }
    bool result = false;
    if (line[idx].kind == SC_TOK_IDENT &&
        strcmp(sc_intern_str(pp->intern, line[idx].sym), "defined") == 0) {
        idx++;
        if (idx < n && line[idx].kind == SC_TOK_LPAREN) {
            idx++;
        }
        if (idx < n && line[idx].kind == SC_TOK_IDENT) {
            result = sc_pp_find_macro(pp, line[idx].sym) != nullptr;
        }
    } else if (line[idx].kind == SC_TOK_INT_LIT) {
        result = line[idx].int_val != 0;
    } else if (line[idx].kind == SC_TOK_IDENT) {
        ScMacro *m = sc_pp_find_macro(pp, line[idx].sym);
        if (m != nullptr && m->body_len == 1 && m->body[0].kind == SC_TOK_INT_LIT) {
            result = m->body[0].int_val != 0;
        }
    }
    return negate ? !result : result;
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
        bool currently_active = true;
        for (uint32_t d = 0; d < if_depth; ++d) {
            if (!active_stack[d]) {
                currently_active = false;
                break;
            }
        }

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
                bool cond = currently_active &&
                            sc_pp_eval_if_expr(pp, raw.data + line_start + 1,
                                               line_end - (line_start + 1));
                active_stack[if_depth] = cond;
                taken_stack[if_depth] = cond;
                if_depth++;
            } else if (strcmp(dir_name, "else") == 0) {
                if (if_depth == 0) {
                    sc_diag_error(pp->diag, "SC0022", dir.span, "#else without matching #if");
                    ok = false;
                    break;
                }
                bool parent_active = true;
                for (uint32_t d = 0; d + 1 < if_depth; ++d) {
                    if (!active_stack[d]) {
                        parent_active = false;
                        break;
                    }
                }
                active_stack[if_depth - 1] = parent_active && !taken_stack[if_depth - 1];
                taken_stack[if_depth - 1] = true;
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
                if (line_start + 1 < line_end) {
                    ScToken name_tok = raw.data[line_start + 1];
                    sc_pp_define(pp, name_tok.sym,
                                 raw.data + line_start + 2,
                                 line_end - (line_start + 2));
                }
            } else if (strcmp(dir_name, "undef") == 0) {
                if (line_start + 1 < line_end) {
                    sc_pp_undef(pp, raw.data[line_start + 1].sym);
                }
            } else if (strcmp(dir_name, "embed") == 0) {
                if (line_start + 1 >= line_end || raw.data[line_start + 1].kind != SC_TOK_STR_LIT) {
                    sc_diag_error(pp->diag, "SC0027", dir.span, "expected quoted file path after #embed");
                    ok = false;
                    break;
                }
                ScToken arg = raw.data[line_start + 1];
                const char *epath = sc_intern_str(pp->intern, arg.sym);
                ScFileId eid = sc_pp_resolve_include(pp, file_id, epath);
                if (eid == SC_FILE_NONE) {
                    sc_diag_error(pp->diag, "SC0028", arg.span, "#embed file not found");
                    ok = false;
                    break;
                }
                const ScSourceFile *ef = sc_srcmgr_get(pp->srcmgr, eid);
                for (size_t k = 0; k < ef->len; ++k) {
                    if (k > 0) {
                        sc_tokvec_push(out, (ScToken){ .kind = SC_TOK_COMMA, .span = arg.span });
                    }
                    sc_tokvec_push(out, (ScToken){
                        .kind = SC_TOK_INT_LIT,
                        .span = arg.span,
                        .int_val = (uint8_t)ef->content[k],
                        .int_is_unsigned = true,
                    });
                }
            } else if (strcmp(dir_name, "include") == 0) {
                if (line_start + 1 >= line_end) {
                    sc_diag_error(pp->diag, "SC0024", dir.span, "expected header name after #include");
                    ok = false;
                    break;
                }
                ScToken arg = raw.data[line_start + 1];
                if (arg.kind == SC_TOK_STR_LIT) {
                    const char *hdr = sc_intern_str(pp->intern, arg.sym);
                    if (sc_pp_is_curated_std_header(hdr)) {
                        continue;
                    }
                    ScFileId inc_id = sc_pp_resolve_include(pp, file_id, hdr);
                    if (inc_id == SC_FILE_NONE) {
                        sc_diag_error(pp->diag, "SC0025", arg.span, "included file not found");
                        ok = false;
                        break;
                    }
                    pp->include_depth++;
                    bool sub_ok = sc_pp_process_file(pp, inc_id, out);
                    pp->include_depth--;
                    if (!sub_ok) {
                        ok = false;
                        break;
                    }
                } else if (arg.kind == SC_TOK_LT) {
                    /* Reconstruct <header.h> */
                    char hbuf[256] = {};
                    size_t hlen = 0;
                    for (size_t k = line_start + 2; k < line_end && raw.data[k].kind != SC_TOK_GT; ++k) {
                        const char *part = raw.data[k].kind == SC_TOK_DOT ? "."
                                         : raw.data[k].kind == SC_TOK_SLASH ? "/"
                                         : sc_intern_str(pp->intern, raw.data[k].sym);
                        size_t plen = strlen(part);
                        if (hlen + plen + 1 < sizeof(hbuf)) {
                            memcpy(hbuf + hlen, part, plen);
                            hlen += plen;
                        }
                    }
                    hbuf[hlen] = '\0';
                    if (sc_pp_is_curated_std_header(hbuf)) {
                        continue;
                    }
                    ScFileId inc_id = sc_pp_resolve_include(pp, file_id, hbuf);
                    if (inc_id == SC_FILE_NONE) {
                        sc_diag_error(pp->diag, "SC0025", arg.span, "included system header not found");
                        ok = false;
                        break;
                    }
                    pp->include_depth++;
                    bool sub_ok = sc_pp_process_file(pp, inc_id, out);
                    pp->include_depth--;
                    if (!sub_ok) {
                        ok = false;
                        break;
                    }
                }
            }
            continue;
        }

        if (currently_active) {
            sc_pp_expand_token(pp, tok, out);
        }
        i++;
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

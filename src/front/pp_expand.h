#ifndef SC_FRONT_PP_EXPAND_H
#define SC_FRONT_PP_EXPAND_H

#include "common/diag.h"
#include "common/intern.h"
#include "common/span.h"
#include "front/token.h"

#include <stddef.h>
#include <stdint.h>

/* The macros in force and their expansion. pp.c reads the directives, tells the expander
 * what they define and passes it lines of tokens. The expander keeps the macros, so a line
 * costs nothing for those it does not use. build/safec23 links pp_expand_host.c over
 * pp_expand.sc, and stage 0 links pp_expand.c. */

typedef struct ScPpSlice {
    const char *data;
    size_t len;
} ScPpSlice;

typedef struct ScPpToken {
    ScToken token;       /* A token of a macro's definition has the span of the call. */
    ScSpan spelling;     /* The original token, or the `##` if from_paste. */
    ScPpSlice generated; /* What `#`, `##` or sc_pp_define_int spelled, with a NUL after it. Else null. */
    bool from_paste;
} ScPpToken;

typedef struct ScPpTokens {
    ScPpToken *data;
    size_t len, cap;
} ScPpTokens;

/* A definition as #define reads it. The expander copies what it needs. */
typedef struct ScPpMacro {
    ScSymId name;
    const ScToken *params; /* The first parameter. The others are every second token after it. */
    size_t param_count;    /* Without the `...`. */
    const ScToken *body;
    size_t body_len;
    bool function_like;
    bool variadic;
} ScPpMacro;

/* Tokens that all expansions of one expander may make or copy. */
static constexpr size_t SC_PP_MAX_EXPANSION_WORK = 1000000;
/* Bytes that one `#` or `##` may spell. */
static constexpr size_t SC_PP_MAX_GENERATED_SPELLING = 1048576;
/* Bytes that all `#` and `##` of one expander may take: their spellings, and the values of strings. */
static constexpr size_t SC_PP_MAX_GENERATED_TOTAL = 67108864;

typedef struct ScPpExpander ScPpExpander;

[[nodiscard]] ScPpExpander *sc_pp_expander_new(const ScSourceManager *srcmgr, ScInterner *intern, ScDiagEngine *diag);
/* Also frees every generated spelling. */
void sc_pp_expander_free(ScPpExpander *pp);

/* Replaces a macro of the same name. */
void sc_pp_define(ScPpExpander *pp, const ScPpMacro *macro);
void sc_pp_define_int(ScPpExpander *pp, const char *name, uint64_t value);
void sc_pp_undef(ScPpExpander *pp, ScSymId name);
[[nodiscard]] bool sc_pp_is_defined(const ScPpExpander *pp, ScSymId name);

/* Appends the expansion of these tokens to `out`, or reports an error and appends nothing. */
[[nodiscard]] bool sc_pp_expand_line(ScPpExpander *pp, const ScToken *line, size_t count, ScPpTokens *out);

/* How much of SC_PP_MAX_EXPANSION_WORK is used. */
[[nodiscard]] size_t sc_pp_expansion_work(const ScPpExpander *pp);

void sc_pp_push(ScPpTokens *tokens, ScPpToken token);

/* Whether a macro may have this name. */
static inline bool sc_pp_identifier(ScToken token) {
    return token.kind == SC_TOK_IDENT || (token.kind >= SC_TOK_KW_AUTO && token.kind <= SC_TOK_KW_BIT_CAST);
}

/* The spelling of a token, which this only looks up. One from the source has its line splices. */
static inline ScPpSlice sc_pp_text(const ScSourceManager *srcmgr, const ScPpToken *token) {
    if (token->generated.data != nullptr) return token->generated;
    const ScSourceFile *file = sc_srcmgr_get(srcmgr, token->spelling.file_id);
    if (file == nullptr) return (ScPpSlice){ .data = "", .len = 0 };
    const size_t offset = ((size_t)token->token.spelling_offset_hi << 32) | token->spelling.offset;
    const size_t len = ((size_t)token->token.spelling_len_hi << 32) | token->spelling.len;
    return (ScPpSlice){ .data = file->content + offset, .len = len };
}

/* Copies a spelling without its line splices to `out`, which has room for all of it, and returns the length. */
static inline size_t sc_pp_copy_text(char *out, ScPpSlice text) {
    size_t len = 0;
    for (size_t i = 0; i < text.len; ++i) {
        if (text.data[i] == '\\' && i + 1 < text.len && text.data[i + 1] == '\n') ++i;
        else out[len++] = text.data[i];
    }
    return len;
}

#endif /* SC_FRONT_PP_EXPAND_H */

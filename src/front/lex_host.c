/*
 * The C API of lex.h and token.h over the Safe C23 lexer in lex.sc. This file joins
 * lines that end in `\`, keeps the token vector, interns names and strings, converts
 * floating literals and reports what the lexer finds wrong.
 *
 * build/safec23 links this file. Stage 0 links lex.c.
 */

#include "front/lex.h"
#include "front/splice.h"
#include "lex_sc.h" /* Generated from lex.sc by the bootstrap. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAME(name) static_assert((int)LX_##name == (int)SC_TOK_##name)
SAME(EOF); SAME(ERROR); SAME(IDENT); SAME(LIFETIME); SAME(INT_LIT); SAME(FLOAT_LIT); SAME(CHAR_LIT);
SAME(STR_LIT); SAME(PP_NUMBER); SAME(KW_AUTO); SAME(KW_BOOL); SAME(KW_BREAK); SAME(KW_CASE); SAME(KW_CHAR);
SAME(KW_CONST); SAME(KW_CONSTEXPR); SAME(KW_CONTINUE); SAME(KW_DEFAULT); SAME(KW_DO); SAME(KW_DOUBLE);
SAME(KW_ELSE); SAME(KW_ENUM); SAME(KW_EXTERN); SAME(KW_FALSE); SAME(KW_FLOAT); SAME(KW_FOR); SAME(KW_GOTO);
SAME(KW_IF); SAME(KW_INLINE); SAME(KW_INT); SAME(KW_LONG); SAME(KW_NULLPTR); SAME(KW_RESTRICT);
SAME(KW_RETURN); SAME(KW_SHORT); SAME(KW_SIGNED); SAME(KW_SIZEOF); SAME(KW_ALIGNOF); SAME(KW_ALIGNAS);
SAME(KW_GENERIC); SAME(KW_STATIC); SAME(KW_STATIC_ASSERT); SAME(KW_STRUCT); SAME(KW_SWITCH); SAME(KW_TRUE);
SAME(KW_TYPEDEF); SAME(KW_TYPEOF); SAME(KW_TYPEOF_UNQUAL); SAME(KW_BITINT); SAME(KW_UNION);
SAME(KW_UNSIGNED); SAME(KW_VOID); SAME(KW_VOLATILE); SAME(KW_WHILE); SAME(KW_ATOMIC); SAME(KW_THREAD_LOCAL);
SAME(KW_OWNED); SAME(KW_NULLABLE); SAME(KW_NOESCAPE); SAME(KW_SC_STATIC); SAME(KW_SLICE); SAME(KW_TAKE);
SAME(KW_UNSAFE); SAME(KW_DEFER); SAME(KW_ARENA); SAME(KW_BIT_CAST); SAME(LPAREN); SAME(RPAREN);
SAME(LBRACE); SAME(RBRACE); SAME(LBRACKET); SAME(RBRACKET); SAME(LBRACKET2); SAME(RBRACKET2); SAME(SEMI);
SAME(COMMA); SAME(DOT); SAME(DOTDOT); SAME(ELLIPSIS); SAME(ARROW); SAME(COLON); SAME(COLON2);
SAME(QUESTION); SAME(HASH); SAME(HASH2); SAME(PLUS); SAME(PLUSPLUS); SAME(PLUS_EQ); SAME(MINUS);
SAME(MINUSMINUS); SAME(MINUS_EQ); SAME(STAR); SAME(STAR_EQ); SAME(SLASH); SAME(SLASH_EQ); SAME(PERCENT);
SAME(PERCENT_EQ); SAME(AMP); SAME(AMPAMP); SAME(AMP_EQ); SAME(PIPE); SAME(PIPEPIPE); SAME(PIPE_EQ);
SAME(CARET); SAME(CARET_EQ); SAME(TILDE); SAME(BANG); SAME(BANG_EQ); SAME(EQ); SAME(EQEQ); SAME(LT);
SAME(LT_EQ); SAME(LSHIFT); SAME(LSHIFT_EQ); SAME(GT); SAME(GT_EQ); SAME(RSHIFT); SAME(RSHIFT_EQ);
#undef SAME
static_assert(sizeof(enum LxKind) == sizeof(ScTokKind));

void sc_tokvec_init(ScTokenVec *v) {
    *v = (ScTokenVec){};
}

void sc_tokvec_destroy(ScTokenVec *v) {
    free(v->data);
    *v = (ScTokenVec){};
}

void sc_tokvec_push(ScTokenVec *v, ScToken tok) {
    if (v->len >= v->cap) {
        /* Zero selects the fatal path before either product can wrap. */
        size_t new_cap = v->cap == 0 ? 128 :
                         v->cap > SIZE_MAX / sizeof(ScToken) / 2 ? 0 : v->cap * 2;
        ScToken *nd = new_cap == 0 ? nullptr : realloc(v->data, new_cap * sizeof(ScToken));
        if (nd == nullptr) {
            fputs("safec23: fatal: out of memory in token vector\n", stderr);
            abort();
        }
        v->data = nd;
        v->cap = new_cap;
    }
    v->data[v->len++] = tok;
}

const char *sc_tok_kind_name(ScTokKind kind) {
    return (const char *)sc_lex_core_kind_name((enum LxKind)kind).ptr; /* It ends in a NUL. */
}

static sc_slice_c_uint8_t bytes_of(const char *text, size_t len) {
    return (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)text, .len = len };
}

bool sc_lex_is_pp_number(const char *text, size_t len) {
    return sc_lex_core_is_pp_number(bytes_of(text, len));
}

/* Room for `size` bytes: the caller's buffer if they fit, or an allocation. */
static constexpr size_t SMALL = 128;
static uint8_t *take_room(uint8_t small[static SMALL], size_t size) {
    if (size <= SMALL) return small;
    uint8_t *large = malloc(size);
    if (large == nullptr) abort();
    return large;
}

/* A literal cut short could lose its exponent, so all of it is converted. */
static double float_value(sc_slice_c_uint8_t text, bool is_f32) {
    uint8_t small[SMALL];
    uint8_t *buf = take_room(small, text.len + 1);
    buf[sc_lex_core_strip_separators(text, (sc_slice_uint8_t){ .ptr = buf, .len = text.len })] = '\0';
    double value = is_f32 ? (double)strtof((const char *)buf, nullptr) : strtod((const char *)buf, nullptr);
    if (buf != small) free(buf);
    return value;
}

static ScSymId intern_unescaped(ScInterner *intern, sc_slice_c_uint8_t text) {
    uint8_t small[SMALL];
    uint8_t *buf = take_room(small, text.len);
    size_t len = sc_lex_core_unescape(text, (sc_slice_uint8_t){ .ptr = buf, .len = text.len });
    ScSymId sym = sc_intern_n(intern, (const char *)buf, len);
    if (buf != small) free(buf);
    return sym;
}

static ScSpan span_of(ScFileId file_id, ScPlace s) {
    return sc_span_make(file_id, (uint32_t)s.at, (uint32_t)s.len);
}

/* A status without a case does not compile. */
static void report(ScDiagEngine *diag, enum LxStatus status, ScSpan span) {
    switch (status) {
        case LX_OK:
        case LX_LINE_COMMENT: return;
        case LX_OPEN_COMMENT: sc_diag_error(diag, "SC0101", span, "unterminated block comment"); return;
        case LX_OPEN_CHAR: sc_diag_error(diag, "SC0102", span, "unterminated character literal"); return;
        case LX_OPEN_STRING: sc_diag_error(diag, "SC0103", span, "unterminated string literal"); return;
        case LX_BAD_BYTE: sc_diag_error(diag, "SC0104", span, "unexpected character in source"); return;
        case LX_BAD_OCTAL: sc_diag_error(diag, "SC0105", span, "invalid digit in octal literal"); return;
        case LX_BIG_INT: sc_diag_error(diag, "SC0105", span, "integer literal exceeds 64 bits"); return;
    }
}

static bool lex_joined(ScJoined *joined, ScInterner *intern, ScDiagEngine *diag, ScFileId file_id, ScTokenVec *out_tokens) {
    const sc_slice_c_uint8_t source = bytes_of(joined->text, joined->len);
    struct LxCursor cursor = { .at_bol = true };
    struct LxToken t;
    do {
        const enum LxStatus status = sc_lex_core_next(source, &cursor, &t);
        if (status == LX_LINE_COMMENT) {
            const ScPlace joint = sc_joined_long_comment(joined, t.fault.at, t.fault.len);
            if (joint.len != 0) sc_lex_warn_long_comment(diag, span_of(file_id, joint));
            continue;
        }
        if (status != LX_OK) report(diag, status, span_of(file_id, sc_joined_place(joined, t.fault.at, t.fault.len)));
        if (t.kind == LX_ERROR) return false;

        const sc_slice_c_uint8_t text = bytes_of(joined->text + t.text.at, t.text.len);
        if (t.kind == LX_RBRACKET2) t.int_val = sc_joined_place(joined, t.lexeme.at, t.int_val).len;
        const ScPlace place = sc_joined_place(joined, t.lexeme.at, t.lexeme.len);
        ScToken tok = {
            .kind = (ScTokKind)t.kind,
            .span = span_of(file_id, place),
            .spelling_offset_hi = t.kind == LX_EOF ? 0 : (uint32_t)(place.at >> 32), /* As in lex.c. */
            .spelling_len_hi = (uint32_t)(place.len >> 32),
            .int_val = t.int_val,
            .float_is_f32 = t.float_is_f32,
            .int_is_unsigned = t.int_is_unsigned,
            .int_long_count = t.int_long_count,
            .int_is_decimal = t.int_is_decimal,
            .str_inexact = t.str_inexact,
            .at_bol = t.at_bol,
            .has_leading_space = t.leading_space,
        };
        switch (t.text_kind) {
            case LX_NO_TEXT: break;
            case LX_NAME: tok.sym = sc_intern_n(intern, (const char *)text.ptr, text.len); break;
            case LX_ESCAPED: tok.sym = intern_unescaped(intern, text); break;
            case LX_FLOAT: tok.float_val = float_value(text, t.float_is_f32); break;
        }
        sc_tokvec_push(out_tokens, tok);
    } while (t.kind != LX_EOF);
    return true;
}

bool sc_lex_file(ScSourceManager *srcmgr,
                 ScInterner *intern,
                 ScDiagEngine *diag,
                 ScFileId file_id,
                 ScTokenVec *out_tokens) {
    const ScSourceFile *f = sc_srcmgr_get(srcmgr, file_id);
    if (f == nullptr) return false;
    ScJoined joined = sc_joined_open(f->content, f->len);
    const bool ok = lex_joined(&joined, intern, diag, file_id, out_tokens);
    sc_joined_close(&joined);
    return ok;
}

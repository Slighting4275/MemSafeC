#ifndef SC_FRONT_TOKEN_H
#define SC_FRONT_TOKEN_H

#include "common/intern.h"
#include "common/span.h"

#include <stdint.h>

typedef enum ScTokKind : uint16_t {
    SC_TOK_EOF = 0,
    SC_TOK_ERROR,

    /* Identifiers & literals */
    SC_TOK_IDENT,
    SC_TOK_LIFETIME, /* 'a, 'A, 'static */
    SC_TOK_INT_LIT,
    SC_TOK_FLOAT_LIT,
    SC_TOK_CHAR_LIT,
    SC_TOK_STR_LIT,
    SC_TOK_PP_NUMBER, /* preprocessing number that is not a language literal */

    /* C23 Keywords */
    SC_TOK_KW_AUTO,
    SC_TOK_KW_BOOL,
    SC_TOK_KW_BREAK,
    SC_TOK_KW_CASE,
    SC_TOK_KW_CHAR,
    SC_TOK_KW_CONST,
    SC_TOK_KW_CONSTEXPR,
    SC_TOK_KW_CONTINUE,
    SC_TOK_KW_DEFAULT,
    SC_TOK_KW_DO,
    SC_TOK_KW_DOUBLE,
    SC_TOK_KW_ELSE,
    SC_TOK_KW_ENUM,
    SC_TOK_KW_EXTERN,
    SC_TOK_KW_FALSE,
    SC_TOK_KW_FLOAT,
    SC_TOK_KW_FOR,
    SC_TOK_KW_GOTO,
    SC_TOK_KW_IF,
    SC_TOK_KW_INLINE,
    SC_TOK_KW_INT,
    SC_TOK_KW_LONG,
    SC_TOK_KW_NULLPTR,
    SC_TOK_KW_RESTRICT,
    SC_TOK_KW_RETURN,
    SC_TOK_KW_SHORT,
    SC_TOK_KW_SIGNED,
    SC_TOK_KW_SIZEOF,
    SC_TOK_KW_ALIGNOF,
    SC_TOK_KW_ALIGNAS,
    SC_TOK_KW_GENERIC,
    SC_TOK_KW_STATIC,
    SC_TOK_KW_STATIC_ASSERT,
    SC_TOK_KW_STRUCT,
    SC_TOK_KW_SWITCH,
    SC_TOK_KW_TRUE,
    SC_TOK_KW_TYPEDEF,
    SC_TOK_KW_TYPEOF,
    SC_TOK_KW_TYPEOF_UNQUAL,
    SC_TOK_KW_BITINT,
    SC_TOK_KW_UNION,
    SC_TOK_KW_UNSIGNED,
    SC_TOK_KW_VOID,
    SC_TOK_KW_VOLATILE,
    SC_TOK_KW_WHILE,
    SC_TOK_KW_ATOMIC,
    SC_TOK_KW_THREAD_LOCAL,

    /* Safe C23 Dialect Keywords */
    SC_TOK_KW_OWNED,     /* _Owned */
    SC_TOK_KW_NULLABLE,  /* _Nullable */
    SC_TOK_KW_NOESCAPE,  /* _Noescape */
    SC_TOK_KW_SC_STATIC, /* _Static */
    SC_TOK_KW_SLICE,     /* _Slice */
    SC_TOK_KW_TAKE,      /* _Take */
    SC_TOK_KW_UNSAFE,    /* __unsafe */
    SC_TOK_KW_DEFER,     /* defer */
    SC_TOK_KW_ARENA,     /* arena */
    SC_TOK_KW_BIT_CAST,  /* sc_bit_cast */

    /* Punctuation & Operators */
    SC_TOK_LPAREN,       /* ( */
    SC_TOK_RPAREN,       /* ) */
    SC_TOK_LBRACE,       /* { */
    SC_TOK_RBRACE,       /* } */
    SC_TOK_LBRACKET,     /* [ */
    SC_TOK_RBRACKET,     /* ] */
    SC_TOK_LBRACKET2,    /* [[ */
    SC_TOK_RBRACKET2,    /* ]] */
    SC_TOK_SEMI,         /* ; */
    SC_TOK_COMMA,        /* , */
    SC_TOK_DOT,          /* . */
    SC_TOK_DOTDOT,       /* .. */
    SC_TOK_ELLIPSIS,     /* ... */
    SC_TOK_ARROW,        /* -> */
    SC_TOK_COLON,        /* : */
    SC_TOK_COLON2,       /* :: */
    SC_TOK_QUESTION,     /* ? */
    SC_TOK_HASH,         /* # */
    SC_TOK_HASH2,        /* ## */

    SC_TOK_PLUS,         /* + */
    SC_TOK_PLUSPLUS,     /* ++ */
    SC_TOK_PLUS_EQ,      /* += */
    SC_TOK_MINUS,        /* - */
    SC_TOK_MINUSMINUS,   /* -- */
    SC_TOK_MINUS_EQ,     /* -= */
    SC_TOK_STAR,         /* * */
    SC_TOK_STAR_EQ,      /* *= */
    SC_TOK_SLASH,        /* / */
    SC_TOK_SLASH_EQ,     /* /= */
    SC_TOK_PERCENT,      /* % */
    SC_TOK_PERCENT_EQ,   /* %= */

    SC_TOK_AMP,          /* & */
    SC_TOK_AMPAMP,       /* && */
    SC_TOK_AMP_EQ,       /* &= */
    SC_TOK_PIPE,         /* | */
    SC_TOK_PIPEPIPE,     /* || */
    SC_TOK_PIPE_EQ,      /* |= */
    SC_TOK_CARET,        /* ^ */
    SC_TOK_CARET_EQ,     /* ^= */
    SC_TOK_TILDE,        /* ~ */
    SC_TOK_BANG,         /* ! */
    SC_TOK_BANG_EQ,      /* != */

    SC_TOK_EQ,           /* = */
    SC_TOK_EQEQ,         /* == */
    SC_TOK_LT,           /* < */
    SC_TOK_LT_EQ,        /* <= */
    SC_TOK_LSHIFT,       /* << */
    SC_TOK_LSHIFT_EQ,    /* <<= */
    SC_TOK_GT,           /* > */
    SC_TOK_GT_EQ,        /* >= */
    SC_TOK_RSHIFT,       /* >> */
    SC_TOK_RSHIFT_EQ,    /* >>= */
} ScTokKind;

typedef struct ScToken {
    ScTokKind kind;
    ScSpan span;
    ScSymId sym;          /* For IDENT, LIFETIME, STR_LIT */
    union {
        uint64_t int_val; /* INT_LIT, CHAR_LIT. For RBRACKET2, the length of its first `]`. */
        double float_val; /* FLOAT_LIT */
    };
    /* The diagnostic span contains only the low words. Keep the high
     * words with the original lexeme even when a call replaces span. */
    uint32_t spelling_offset_hi;
    uint32_t spelling_len_hi;
    bool float_is_f32;
    bool int_is_unsigned;
    uint8_t int_long_count;
    bool int_is_decimal;  /* M5c: radix decides the C23 literal type ladder */
    bool str_inexact;     /* STR_LIT: has an escape whose decoding differs from C. */
    bool at_bol;         /* First non-whitespace token on a line */
    bool has_leading_space;
} ScToken;

typedef struct ScTokenVec {
    ScToken *data;
    size_t len;
    size_t cap;
} ScTokenVec;

/* `=` and the compound assignments. */
static inline bool sc_is_assign_tok(ScTokKind op) {
    switch (op) {
        case SC_TOK_EQ: case SC_TOK_PLUS_EQ: case SC_TOK_MINUS_EQ: case SC_TOK_STAR_EQ:
        case SC_TOK_SLASH_EQ: case SC_TOK_PERCENT_EQ: case SC_TOK_AMP_EQ: case SC_TOK_PIPE_EQ:
        case SC_TOK_CARET_EQ: case SC_TOK_LSHIFT_EQ: case SC_TOK_RSHIFT_EQ:
            return true;
        default:
            return false;
    }
}

[[nodiscard]] const char *sc_tok_kind_name(ScTokKind kind);

#endif /* SC_FRONT_TOKEN_H */

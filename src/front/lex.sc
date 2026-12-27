/*
 * The lexer in Safe C23: blanks, comments and line splices, keywords, numbers,
 * character and string literals, operators and the names of the token kinds. The
 * bootstrap emits this unit with `emit-c --lib`; lex_host.c adapts it to the C API in
 * lex.h and token.h.
 *
 * Nothing here allocates. A call reads one token and gives its place in the source.
 * lex_host.c interns names, converts floating literals and reports what is wrong.
 *
 * Stage 0 cannot link this module, because it needs a lexer to emit it. It has lex.c
 * instead, which nothing else links. selfhost_wf_test compares the two.
 */

#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>

/* Same values as ScTokKind in token.h; lex_host.c checks that. */
enum LxKind : uint16_t {
    LX_EOF = 0,
    LX_ERROR, /* No token: the status says why. */

    LX_IDENT,
    LX_LIFETIME,
    LX_INT_LIT,
    LX_FLOAT_LIT,
    LX_CHAR_LIT,
    LX_STR_LIT,
    LX_PP_NUMBER,

    LX_KW_AUTO,
    LX_KW_BOOL,
    LX_KW_BREAK,
    LX_KW_CASE,
    LX_KW_CHAR,
    LX_KW_CONST,
    LX_KW_CONSTEXPR,
    LX_KW_CONTINUE,
    LX_KW_DEFAULT,
    LX_KW_DO,
    LX_KW_DOUBLE,
    LX_KW_ELSE,
    LX_KW_ENUM,
    LX_KW_EXTERN,
    LX_KW_FALSE,
    LX_KW_FLOAT,
    LX_KW_FOR,
    LX_KW_GOTO,
    LX_KW_IF,
    LX_KW_INLINE,
    LX_KW_INT,
    LX_KW_LONG,
    LX_KW_NULLPTR,
    LX_KW_RESTRICT,
    LX_KW_RETURN,
    LX_KW_SHORT,
    LX_KW_SIGNED,
    LX_KW_SIZEOF,
    LX_KW_ALIGNOF,
    LX_KW_ALIGNAS,
    LX_KW_GENERIC,
    LX_KW_STATIC,
    LX_KW_STATIC_ASSERT,
    LX_KW_STRUCT,
    LX_KW_SWITCH,
    LX_KW_TRUE,
    LX_KW_TYPEDEF,
    LX_KW_TYPEOF,
    LX_KW_TYPEOF_UNQUAL,
    LX_KW_BITINT,
    LX_KW_UNION,
    LX_KW_UNSIGNED,
    LX_KW_VOID,
    LX_KW_VOLATILE,
    LX_KW_WHILE,
    LX_KW_ATOMIC,
    LX_KW_THREAD_LOCAL,

    LX_KW_OWNED,
    LX_KW_NULLABLE,
    LX_KW_NOESCAPE,
    LX_KW_SC_STATIC,
    LX_KW_SLICE,
    LX_KW_TAKE,
    LX_KW_UNSAFE,
    LX_KW_DEFER,
    LX_KW_ARENA,
    LX_KW_BIT_CAST,

    LX_LPAREN,
    LX_RPAREN,
    LX_LBRACE,
    LX_RBRACE,
    LX_LBRACKET,
    LX_RBRACKET,
    LX_LBRACKET2,
    LX_RBRACKET2,
    LX_SEMI,
    LX_COMMA,
    LX_DOT,
    LX_DOTDOT,
    LX_ELLIPSIS,
    LX_ARROW,
    LX_COLON,
    LX_COLON2,
    LX_QUESTION,
    LX_HASH,
    LX_HASH2,

    LX_PLUS,
    LX_PLUSPLUS,
    LX_PLUS_EQ,
    LX_MINUS,
    LX_MINUSMINUS,
    LX_MINUS_EQ,
    LX_STAR,
    LX_STAR_EQ,
    LX_SLASH,
    LX_SLASH_EQ,
    LX_PERCENT,
    LX_PERCENT_EQ,

    LX_AMP,
    LX_AMPAMP,
    LX_AMP_EQ,
    LX_PIPE,
    LX_PIPEPIPE,
    LX_PIPE_EQ,
    LX_CARET,
    LX_CARET_EQ,
    LX_TILDE,
    LX_BANG,
    LX_BANG_EQ,

    LX_EQ,
    LX_EQEQ,
    LX_LT,
    LX_LT_EQ,
    LX_LSHIFT,
    LX_LSHIFT_EQ,
    LX_GT,
    LX_GT_EQ,
    LX_RSHIFT,
    LX_RSHIFT_EQ,
};

/* The first four end the source and give LX_ERROR. The last two come with a token. */
enum LxStatus : uint8_t {
    LX_OK = 0,
    LX_OPEN_COMMENT,
    LX_OPEN_CHAR,
    LX_OPEN_STRING,
    LX_BAD_BYTE,
    LX_BAD_OCTAL,
    LX_BIG_INT,
};

/* A part of the source. */
struct LxSpan {
    size_t at;
    size_t len;
};

/* Where the next token is looked for. A source starts with at_bol set. */
struct LxCursor {
    size_t at;
    bool at_bol; /* No token yet on this line. */
    bool leading_space;
};

/* What the text of a token is. */
enum LxText : uint8_t {
    LX_NO_TEXT = 0,
    LX_NAME,    /* A name, or a string without escapes between its quotes. */
    LX_ESCAPED, /* A string that sc_lex_core_unescape() decodes. */
    LX_FLOAT,   /* A number with a point or an exponent, without its suffix, even if malformed. */
};

struct LxToken {
    enum LxKind kind;
    bool at_bol;
    bool leading_space;
    bool float_is_f32;
    bool int_is_unsigned;
    uint8_t int_long_count;
    bool int_is_decimal;
    bool str_inexact; /* An escape of the string is read in another way by C. */
    enum LxText text_kind;
    uint64_t int_val; /* Of integers, even if malformed, and of characters. For `]]`, the length of the first `]`. */
    struct LxSpan lexeme;
    struct LxSpan text;
    struct LxSpan fault; /* What a status other than LX_OK is about. */
};

/* ==== Bytes ==== */

/* The byte at `at`, or 0 past the end. */
static uint8_t byte_at(const uint8_t[_Slice] text, size_t at) {
    return at < text.len ? text[at] : 0;
}

static bool is_digit(uint8_t c) {
    return c >= '0' && c <= '9';
}

static bool is_ident_start(uint8_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool is_ident_cont(uint8_t c) {
    return is_ident_start(c) || is_digit(c);
}

/* The value of a hexadecimal digit, or 16. */
static uint64_t digit_value(uint8_t c) {
    if (is_digit(c)) return (uint64_t)(c - '0');
    if (c >= 'a' && c <= 'f') return (uint64_t)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (uint64_t)(c - 'A' + 10);
    return 16;
}

static bool is(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static struct LxSpan between(size_t first, size_t end) {
    return (struct LxSpan){ .at = first, .len = end - first };
}

/* ==== Blanks ==== */

/* Past the end of a comment whose text starts at `first`, or 0 if it has none. */
static size_t comment_end(const uint8_t[_Slice] text, size_t first) {
    for (size_t at = first; at + 1 < text.len; ++at) {
        if (text[at] == '*' && text[at + 1] == '/') return at + 2;
    }
    return 0;
}

/* Moves to the next token. A comment is one blank, even over several lines, and a line
 * splice is none. Returns false at a comment that does not end. */
static bool skip_blanks(const uint8_t[_Slice] text, struct LxCursor *cursor) {
    size_t at = cursor->at;
    while (at < text.len) {
        uint8_t c = text[at];
        uint8_t next = byte_at(text, at + 1);
        if (c == '\n') {
            cursor->at_bol = true;
            ++at;
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            ++at;
        } else if (c == '\\' && next == '\n') {
            at += 2;
            continue;
        } else if (c == '/' && next == '/') {
            while (at < text.len && text[at] != '\n') ++at;
        } else if (c == '/' && next == '*') {
            size_t end = comment_end(text, at + 2);
            if (end == 0) {
                cursor->at = at;
                return false;
            }
            at = end;
        } else {
            break;
        }
        cursor->leading_space = true;
    }
    cursor->at = at;
    return true;
}

/* ==== Names ==== */

static size_t name_end(const uint8_t[_Slice] text, size_t first) {
    size_t at = first;
    while (at < text.len && is_ident_cont(text[at])) ++at;
    return at;
}

/* The keyword that `name` is, or LX_IDENT. */
static enum LxKind keyword(const uint8_t[_Slice] name) {
    switch (name.len) {
        case 2:
            if (is(name, "if")) return LX_KW_IF;
            if (is(name, "do")) return LX_KW_DO;
            break;
        case 3:
            if (is(name, "int")) return LX_KW_INT;
            if (is(name, "for")) return LX_KW_FOR;
            break;
        case 4:
            if (is(name, "bool")) return LX_KW_BOOL;
            if (is(name, "void")) return LX_KW_VOID;
            if (is(name, "char")) return LX_KW_CHAR;
            if (is(name, "case")) return LX_KW_CASE;
            if (is(name, "else")) return LX_KW_ELSE;
            if (is(name, "enum")) return LX_KW_ENUM;
            if (is(name, "true")) return LX_KW_TRUE;
            if (is(name, "auto")) return LX_KW_AUTO;
            if (is(name, "goto")) return LX_KW_GOTO;
            if (is(name, "long")) return LX_KW_LONG;
            break;
        case 5:
            if (is(name, "const")) return LX_KW_CONST;
            if (is(name, "break")) return LX_KW_BREAK;
            if (is(name, "false")) return LX_KW_FALSE;
            if (is(name, "while")) return LX_KW_WHILE;
            if (is(name, "float")) return LX_KW_FLOAT;
            if (is(name, "short")) return LX_KW_SHORT;
            if (is(name, "union")) return LX_KW_UNION;
            if (is(name, "_Bool")) return LX_KW_BOOL;
            if (is(name, "_Take")) return LX_KW_TAKE;
            if (is(name, "defer")) return LX_KW_DEFER;
            if (is(name, "arena")) return LX_KW_ARENA;
            break;
        case 6:
            if (is(name, "return")) return LX_KW_RETURN;
            if (is(name, "static")) return LX_KW_STATIC;
            if (is(name, "struct")) return LX_KW_STRUCT;
            if (is(name, "sizeof")) return LX_KW_SIZEOF;
            if (is(name, "switch")) return LX_KW_SWITCH;
            if (is(name, "_Slice")) return LX_KW_SLICE;
            if (is(name, "_Owned")) return LX_KW_OWNED;
            if (is(name, "double")) return LX_KW_DOUBLE;
            if (is(name, "extern")) return LX_KW_EXTERN;
            if (is(name, "inline")) return LX_KW_INLINE;
            if (is(name, "signed")) return LX_KW_SIGNED;
            if (is(name, "typeof")) return LX_KW_TYPEOF;
            break;
        case 7:
            if (is(name, "nullptr")) return LX_KW_NULLPTR;
            if (is(name, "default")) return LX_KW_DEFAULT;
            if (is(name, "typedef")) return LX_KW_TYPEDEF;
            if (is(name, "alignof")) return LX_KW_ALIGNOF;
            if (is(name, "alignas")) return LX_KW_ALIGNAS;
            if (is(name, "_Atomic")) return LX_KW_ATOMIC;
            if (is(name, "_BitInt")) return LX_KW_BITINT;
            if (is(name, "_Static")) return LX_KW_SC_STATIC;
            break;
        case 8:
            if (is(name, "continue")) return LX_KW_CONTINUE;
            if (is(name, "unsigned")) return LX_KW_UNSIGNED;
            if (is(name, "restrict")) return LX_KW_RESTRICT;
            if (is(name, "volatile")) return LX_KW_VOLATILE;
            if (is(name, "__unsafe")) return LX_KW_UNSAFE;
            if (is(name, "_Generic")) return LX_KW_GENERIC;
            if (is(name, "_Alignof")) return LX_KW_ALIGNOF;
            if (is(name, "_Alignas")) return LX_KW_ALIGNAS;
            break;
        case 9:
            if (is(name, "constexpr")) return LX_KW_CONSTEXPR;
            if (is(name, "_Nullable")) return LX_KW_NULLABLE;
            if (is(name, "_Noescape")) return LX_KW_NOESCAPE;
            break;
        case 11:
            if (is(name, "sc_bit_cast")) return LX_KW_BIT_CAST;
            break;
        case 12:
            if (is(name, "thread_local")) return LX_KW_THREAD_LOCAL;
            break;
        case 13:
            if (is(name, "static_assert")) return LX_KW_STATIC_ASSERT;
            if (is(name, "typeof_unqual")) return LX_KW_TYPEOF_UNQUAL;
            if (is(name, "_Thread_local")) return LX_KW_THREAD_LOCAL;
            break;
        default:
            break;
    }
    return LX_IDENT;
}

/* ==== Numbers ==== */

/* The end of a preprocessing number, of which text[..first] has at least one byte.
 * `stop_at_range` leaves the `..` of `1..2`. */
static size_t pp_number_end(const uint8_t[_Slice] text, size_t first, bool stop_at_range) {
    size_t at = first;
    while (at < text.len) {
        uint8_t c = text[at];
        uint8_t next = byte_at(text, at + 1);
        if (is_ident_cont(c)) {
            ++at;
        } else if (c == '.') {
            if (stop_at_range && next == '.') break;
            ++at;
        } else if (c == '+' || c == '-') {
            uint8_t mark = text[at - 1];
            if (mark != 'e' && mark != 'E' && mark != 'p' && mark != 'P') break;
            ++at;
        } else if (c == '\'' && is_ident_cont(next)) {
            ++at;
        } else {
            break;
        }
    }
    return at;
}

/* The end of the digits and separators of a fraction or an exponent. A separator needs
 * a digit on each side. */
static size_t float_digits_end(const uint8_t[_Slice] text, size_t first, bool *malformed) {
    size_t at = first;
    while (at < text.len) {
        if (text[at] == '\'') {
            if (!is_digit(text[at - 1]) || !is_digit(byte_at(text, at + 1))) *malformed = true;
        } else if (!is_digit(text[at])) {
            break;
        }
        ++at;
    }
    return at;
}

static bool is_int_suffix(uint8_t c) {
    return c == 'u' || c == 'U' || c == 'l' || c == 'L';
}

/* An optional u and an optional l or ll, in either order and case. */
static bool parse_int_suffix(const uint8_t[_Slice] suffix, struct LxToken *out) {
    size_t at = 0;
    uint8_t c = byte_at(suffix, at);
    if (c == 'u' || c == 'U') {
        out->int_is_unsigned = true;
        ++at;
    }
    c = byte_at(suffix, at);
    if (c == 'l' || c == 'L') {
        out->int_long_count = 1;
        ++at;
        if (byte_at(suffix, at) == c) {
            out->int_long_count = 2;
            ++at;
        }
    }
    c = byte_at(suffix, at);
    if (!out->int_is_unsigned && (c == 'u' || c == 'U')) {
        out->int_is_unsigned = true;
        ++at;
    }
    return at == suffix.len;
}

/* A number from its first digit. A malformed one is an LX_PP_NUMBER, which the
 * preprocessor may still paste or skip. Returns its end. */
static size_t number(const uint8_t[_Slice] text, size_t first, enum LxStatus *status, struct LxToken *out) {
    size_t at = first;
    uint64_t base = 10;
    uint8_t mark = byte_at(text, first + 1);
    bool zero = text[first] == '0';
    if (zero && (mark == 'x' || mark == 'X')) {
        base = 16;
        at += 2;
    } else if (zero && (mark == 'b' || mark == 'B')) {
        base = 2;
        at += 2;
    }
    uint64_t radix = base == 10 && zero ? 8 : base; /* 09 is wrong but 09.5 is not. */
    uint64_t value = 0;
    bool bad_digit = false;
    bool overflow = false;
    bool after_digit = false;
    bool malformed = false;
    while (at < text.len) {
        if (text[at] == '\'') {
            if (!after_digit) malformed = true;
            after_digit = false;
            ++at;
            continue;
        }
        uint64_t digit = digit_value(text[at]);
        if (digit >= base) break;
        after_digit = true;
        if (digit >= radix) bad_digit = true;
        uint64_t next = 0;
        if (ckd_mul(&next, value, radix) || ckd_add(&next, next, digit)) overflow = true;
        if (!overflow) value = next;
        ++at;
    }
    if (!after_digit) malformed = true; /* Nothing after 0x, or a separator at the end. */

    if (base == 10 && byte_at(text, at) == '.' && byte_at(text, at + 1) != '.') {
        out->text_kind = LX_FLOAT;
        at = float_digits_end(text, at + 1, &malformed);
    }
    uint8_t exponent = byte_at(text, at);
    if (base == 10 && (exponent == 'e' || exponent == 'E')) {
        out->text_kind = LX_FLOAT;
        ++at;
        uint8_t sign = byte_at(text, at);
        if (sign == '+' || sign == '-') ++at;
        size_t end = float_digits_end(text, at, &malformed);
        if (end == at) malformed = true;
        at = end;
    }

    if (out->text_kind == LX_FLOAT) {
        out->text = between(first, at);
        uint8_t suffix = byte_at(text, at);
        out->float_is_f32 = suffix == 'f' || suffix == 'F';
        if (out->float_is_f32 || suffix == 'l' || suffix == 'L') ++at;
    } else {
        size_t end = at;
        while (is_int_suffix(byte_at(text, end))) ++end;
        if (!parse_int_suffix(text[at..end], out)) malformed = true;
        at = end;
        out->int_val = value;
        out->int_is_decimal = radix == 10;
        if (bad_digit || overflow) {
            *status = bad_digit ? LX_BAD_OCTAL : LX_BIG_INT;
            out->fault = between(first, at);
        }
    }

    /* A malformed suffix is part of the number, even if it names a macro. */
    size_t end = pp_number_end(text, at, true);
    if (end > at) malformed = true;
    out->kind = malformed ? LX_PP_NUMBER : out->text_kind == LX_FLOAT ? LX_FLOAT_LIT : LX_INT_LIT;
    return end;
}

/* ==== Characters and strings ==== */

/* The value of the escape after a backslash, and moves *at past it. */
static uint64_t escape(const uint8_t[_Slice] text, size_t *at) {
    if (*at >= text.len) return 0;
    uint8_t c = text[*at];
    ++*at;
    switch (c) {
        case 'n': return '\n';
        case 'r': return '\r';
        case 't': return '\t';
        case '0': return 0;
        case 'a': return '\a';
        case 'b': return '\b';
        case 'f': return '\f';
        case 'v': return '\v';
        case 'x': break;
        default: return c;
    }
    uint64_t value = 0;
    while (*at < text.len) {
        uint64_t digit = digit_value(text[*at]);
        if (digit == 16) break;
        value = (value << 4) | digit;
        ++*at;
    }
    return value;
}

/* Whether escape() gives the escape at `first` its C value. It does not for octal escapes
 * other than \0, \x without a value of 0 to 0xff, and letters C gives another meaning. */
static bool escape_matches_c(const uint8_t[_Slice] text, size_t first) {
    switch (byte_at(text, first)) {
        case 'n':
        case 'r':
        case 't':
        case '\\':
        case '\'':
        case '"':
        case 'a':
        case 'b':
        case 'f':
        case 'v':
        case '?': return true;
        case '0': return byte_at(text, first + 1) < '0' || byte_at(text, first + 1) > '7';
        case 'x': break;
        default: return false;
    }
    size_t at = first + 1;
    while (byte_at(text, at) == '0') ++at;
    size_t significant = at;
    while (digit_value(byte_at(text, at)) < 16) ++at;
    return at > first + 1 && at - significant <= 2;
}

/* 'x' from its first quote, and moves *at past it, or to where the last quote is missing. */
static enum LxStatus character(const uint8_t[_Slice] text, size_t *at, struct LxToken *out) {
    ++*at;
    uint8_t c = byte_at(text, *at);
    if (*at < text.len && c != '\'') {
        ++*at;
        out->int_val = c == '\\' ? escape(text, at) : c;
    }
    if (byte_at(text, *at) != '\'') return LX_OPEN_CHAR;
    ++*at;
    out->kind = LX_CHAR_LIT;
    return LX_OK;
}

/* "..." in the same way. */
static enum LxStatus string(const uint8_t[_Slice] text, size_t *at, struct LxToken *out) {
    ++*at;
    out->text_kind = LX_NAME;
    size_t first = *at;
    while (*at < text.len) {
        uint8_t c = text[*at];
        if (c == '\n') break;
        ++*at;
        if (c == '"') {
            out->kind = LX_STR_LIT;
            out->text = between(first, *at - 1);
            return LX_OK;
        }
        if (c == '\\') {
            out->text_kind = LX_ESCAPED;
            if (!escape_matches_c(text, *at)) out->str_inexact = true;
            (void)escape(text, at);
        }
    }
    return LX_OPEN_STRING;
}

/* ==== Kinds and operators ==== */

/* What messages call a kind of token, and a NUL. */
const uint8_t[_Slice] sc_lex_core_kind_name(enum LxKind kind) {
    switch (kind) {
        case LX_EOF: return "end of file\0";
        case LX_ERROR: return "error\0";
        case LX_IDENT: return "identifier\0";
        case LX_LIFETIME: return "lifetime\0";
        case LX_INT_LIT: return "integer literal\0";
        case LX_FLOAT_LIT: return "float literal\0";
        case LX_CHAR_LIT: return "char literal\0";
        case LX_STR_LIT: return "string literal\0";
        case LX_PP_NUMBER: return "preprocessing number\0";
        case LX_KW_AUTO: return "auto\0";
        case LX_KW_BOOL: return "bool\0";
        case LX_KW_BREAK: return "break\0";
        case LX_KW_CASE: return "case\0";
        case LX_KW_CHAR: return "char\0";
        case LX_KW_CONST: return "const\0";
        case LX_KW_CONSTEXPR: return "constexpr\0";
        case LX_KW_CONTINUE: return "continue\0";
        case LX_KW_DEFAULT: return "default\0";
        case LX_KW_DO: return "do\0";
        case LX_KW_DOUBLE: return "double\0";
        case LX_KW_ELSE: return "else\0";
        case LX_KW_ENUM: return "enum\0";
        case LX_KW_EXTERN: return "extern\0";
        case LX_KW_FALSE: return "false\0";
        case LX_KW_FLOAT: return "float\0";
        case LX_KW_FOR: return "for\0";
        case LX_KW_GOTO: return "goto\0";
        case LX_KW_IF: return "if\0";
        case LX_KW_INLINE: return "inline\0";
        case LX_KW_INT: return "int\0";
        case LX_KW_LONG: return "long\0";
        case LX_KW_NULLPTR: return "nullptr\0";
        case LX_KW_RESTRICT: return "restrict\0";
        case LX_KW_RETURN: return "return\0";
        case LX_KW_SHORT: return "short\0";
        case LX_KW_SIGNED: return "signed\0";
        case LX_KW_SIZEOF: return "sizeof\0";
        case LX_KW_ALIGNOF: return "alignof\0";
        case LX_KW_ALIGNAS: return "alignas\0";
        case LX_KW_GENERIC: return "_Generic\0";
        case LX_KW_STATIC: return "static\0";
        case LX_KW_STATIC_ASSERT: return "static_assert\0";
        case LX_KW_STRUCT: return "struct\0";
        case LX_KW_SWITCH: return "switch\0";
        case LX_KW_TRUE: return "true\0";
        case LX_KW_TYPEDEF: return "typedef\0";
        case LX_KW_TYPEOF: return "typeof\0";
        case LX_KW_TYPEOF_UNQUAL: return "typeof_unqual\0";
        case LX_KW_BITINT: return "_BitInt\0";
        case LX_KW_UNION: return "union\0";
        case LX_KW_UNSIGNED: return "unsigned\0";
        case LX_KW_VOID: return "void\0";
        case LX_KW_VOLATILE: return "volatile\0";
        case LX_KW_WHILE: return "while\0";
        case LX_KW_ATOMIC: return "_Atomic\0";
        case LX_KW_THREAD_LOCAL: return "thread_local\0";
        case LX_KW_OWNED: return "_Owned\0";
        case LX_KW_NULLABLE: return "_Nullable\0";
        case LX_KW_NOESCAPE: return "_Noescape\0";
        case LX_KW_SC_STATIC: return "_Static\0";
        case LX_KW_SLICE: return "_Slice\0";
        case LX_KW_TAKE: return "_Take\0";
        case LX_KW_UNSAFE: return "__unsafe\0";
        case LX_KW_DEFER: return "defer\0";
        case LX_KW_ARENA: return "arena\0";
        case LX_KW_BIT_CAST: return "sc_bit_cast\0";
        case LX_LPAREN: return "(\0";
        case LX_RPAREN: return ")\0";
        case LX_LBRACE: return "{\0";
        case LX_RBRACE: return "}\0";
        case LX_LBRACKET: return "[\0";
        case LX_RBRACKET: return "]\0";
        case LX_LBRACKET2: return "[[\0";
        case LX_RBRACKET2: return "]]\0";
        case LX_SEMI: return ";\0";
        case LX_COMMA: return ",\0";
        case LX_DOT: return ".\0";
        case LX_DOTDOT: return "..\0";
        case LX_ELLIPSIS: return "...\0";
        case LX_ARROW: return "->\0";
        case LX_COLON: return ":\0";
        case LX_COLON2: return "::\0";
        case LX_QUESTION: return "?\0";
        case LX_HASH: return "#\0";
        case LX_HASH2: return "##\0";
        case LX_PLUS: return "+\0";
        case LX_PLUSPLUS: return "++\0";
        case LX_PLUS_EQ: return "+=\0";
        case LX_MINUS: return "-\0";
        case LX_MINUSMINUS: return "--\0";
        case LX_MINUS_EQ: return "-=\0";
        case LX_STAR: return "*\0";
        case LX_STAR_EQ: return "*=\0";
        case LX_SLASH: return "/\0";
        case LX_SLASH_EQ: return "/=\0";
        case LX_PERCENT: return "%\0";
        case LX_PERCENT_EQ: return "%=\0";
        case LX_AMP: return "&\0";
        case LX_AMPAMP: return "&&\0";
        case LX_AMP_EQ: return "&=\0";
        case LX_PIPE: return "|\0";
        case LX_PIPEPIPE: return "||\0";
        case LX_PIPE_EQ: return "|=\0";
        case LX_CARET: return "^\0";
        case LX_CARET_EQ: return "^=\0";
        case LX_TILDE: return "~\0";
        case LX_BANG: return "!\0";
        case LX_BANG_EQ: return "!=\0";
        case LX_EQ: return "=\0";
        case LX_EQEQ: return "==\0";
        case LX_LT: return "<\0";
        case LX_LT_EQ: return "<=\0";
        case LX_LSHIFT: return "<<\0";
        case LX_LSHIFT_EQ: return "<<=\0";
        case LX_GT: return ">\0";
        case LX_GT_EQ: return ">=\0";
        case LX_RSHIFT: return ">>\0";
        case LX_RSHIFT_EQ: return ">>=\0";
    }
    return "<unknown>\0";
}

/* An operator has at most four bytes. This reads as many without the line splices between
 * them, or 0 past the end, and where each one ends. */
static void read_ahead(const uint8_t[_Slice] text, size_t first, uint8_t[_Slice] bytes, size_t[_Slice] ends) {
    size_t at = first;
    for (size_t i = 0; i < bytes.len; ++i) {
        bytes[i] = byte_at(text, at);
        ++at;
        ends[i] = at;
        while (byte_at(text, at) == '\\' && byte_at(text, at + 1) == '\n') at += 2;
    }
}

/* The length of a bracket, spelled as itself or as the digraph `first` `second`, or 0. */
static size_t bracket_len(const uint8_t[_Slice] text, size_t at, uint8_t bracket, uint8_t first, uint8_t second) {
    if (byte_at(text, at) == bracket) return 1;
    return byte_at(text, at) == first && byte_at(text, at + 1) == second ? 2 : 0;
}

/* Reads brackets, joined if there are two, and the digraphs. Returns the length, or 0 for something else. */
static size_t bracket_or_digraph(const uint8_t[_Slice] text, enum LxKind *kind) {
    size_t open = bracket_len(text, 0, '[', '<', ':');
    if (open != 0) {
        size_t next = bracket_len(text, open, '[', '<', ':');
        *kind = next == 0 ? LX_LBRACKET : LX_LBRACKET2;
        return open + next;
    }
    size_t close = bracket_len(text, 0, ']', ':', '>');
    if (close != 0) {
        size_t next = bracket_len(text, close, ']', ':', '>');
        *kind = next == 0 ? LX_RBRACKET : LX_RBRACKET2;
        return close + next;
    }
    uint8_t second = text[1];
    if (text[0] == '<' && second == '%') {
        *kind = LX_LBRACE;
        return 2;
    }
    if (text[0] != '%' || (second != '>' && second != ':')) return 0;
    *kind = second == '>' ? LX_RBRACE : LX_HASH;
    if (second == '>' || text[2] != '%' || text[3] != ':') return 2;
    *kind = LX_HASH2;
    return 4;
}

/* The longest other operator, or LX_ERROR. Its name is its text. */
static enum LxKind operator(const uint8_t[_Slice] text) {
    uint8_t second = text[1];
    uint8_t third = text[2];
    switch (text[0]) {
        case '(': return LX_LPAREN;
        case ')': return LX_RPAREN;
        case '{': return LX_LBRACE;
        case '}': return LX_RBRACE;
        case ';': return LX_SEMI;
        case ',': return LX_COMMA;
        case '?': return LX_QUESTION;
        case '~': return LX_TILDE;
        case '.':
            if (second != '.') return LX_DOT;
            return third == '.' ? LX_ELLIPSIS : LX_DOTDOT;
        case ':': return second == ':' ? LX_COLON2 : LX_COLON;
        case '#': return second == '#' ? LX_HASH2 : LX_HASH;
        case '+': return second == '+' ? LX_PLUSPLUS : second == '=' ? LX_PLUS_EQ : LX_PLUS;
        case '-':
            if (second == '>') return LX_ARROW;
            return second == '-' ? LX_MINUSMINUS : second == '=' ? LX_MINUS_EQ : LX_MINUS;
        case '*': return second == '=' ? LX_STAR_EQ : LX_STAR;
        case '/': return second == '=' ? LX_SLASH_EQ : LX_SLASH;
        case '%': return second == '=' ? LX_PERCENT_EQ : LX_PERCENT;
        case '&': return second == '&' ? LX_AMPAMP : second == '=' ? LX_AMP_EQ : LX_AMP;
        case '|': return second == '|' ? LX_PIPEPIPE : second == '=' ? LX_PIPE_EQ : LX_PIPE;
        case '^': return second == '=' ? LX_CARET_EQ : LX_CARET;
        case '!': return second == '=' ? LX_BANG_EQ : LX_BANG;
        case '=': return second == '=' ? LX_EQEQ : LX_EQ;
        case '<':
            if (second == '<') return third == '=' ? LX_LSHIFT_EQ : LX_LSHIFT;
            return second == '=' ? LX_LT_EQ : LX_LT;
        case '>':
            if (second == '>') return third == '=' ? LX_RSHIFT_EQ : LX_RSHIFT;
            return second == '=' ? LX_GT_EQ : LX_GT;
        default: return LX_ERROR;
    }
}

/* ==== What lex_host.c calls ==== */

/* Reads the next token, and moves the cursor past it. The token at the end is LX_EOF. */
enum LxStatus sc_lex_core_next(const uint8_t[_Slice] text, struct LxCursor *cursor, struct LxToken *out) {
    bool closed = skip_blanks(text, cursor);
    size_t first = cursor->at;
    *out = (struct LxToken){ .kind = LX_ERROR, .at_bol = cursor->at_bol, .leading_space = cursor->leading_space };
    if (!closed) {
        out->fault = (struct LxSpan){ .at = first, .len = 2 };
        return LX_OPEN_COMMENT;
    }
    if (first >= text.len) {
        out->kind = LX_EOF;
        out->leading_space = false;
        out->lexeme = (struct LxSpan){ .at = text.len, .len = 0 };
        return LX_OK;
    }

    uint8_t c = text[first];
    size_t end = first;
    enum LxStatus status = LX_OK;
    if (is_ident_start(c)) {
        end = name_end(text, first);
        out->kind = keyword(text[first..end]);
        out->text_kind = LX_NAME;
        out->text = between(first, end);
    } else if (is_digit(c)) {
        end = number(text, first, &status, out);
    } else if (c == '\'' && is_ident_start(byte_at(text, first + 1)) && byte_at(text, first + 2) != '\'') {
        /* 'a and 'static are lifetimes, but 'a' is a character. */
        end = name_end(text, first + 1);
        out->kind = LX_LIFETIME;
        out->text_kind = LX_NAME;
        out->text = between(first + 1, end);
    } else if (c == '\'') {
        status = character(text, &end, out);
    } else if (c == '"') {
        status = string(text, &end, out);
    } else {
        uint8_t ahead[4] = { 0 };
        size_t ends[4] = { 0 };
        read_ahead(text, first, ahead[..], ends[..]);
        size_t length = bracket_or_digraph(ahead[..], &out->kind);
        if (length == 0) {
            out->kind = operator(ahead[..]);
            length = out->kind == LX_ERROR ? 1 : sc_lex_core_kind_name(out->kind).len - 1;
        }
        if (out->kind == LX_ERROR) status = LX_BAD_BYTE;
        if (out->kind == LX_RBRACKET2) out->int_val = ends[bracket_len(ahead[..], 0, ']', ':', '>') - 1] - first;
        end = ends[length - 1];
    }
    if (status != LX_OK && out->kind == LX_ERROR) out->fault = between(first, end);
    out->lexeme = between(first, end);
    *cursor = (struct LxCursor){ .at = end };
    return status;
}

/* Copies the text of a float without its separators, and returns the length. */
size_t sc_lex_core_strip_separators(const uint8_t[_Slice] text, uint8_t[_Slice] out) {
    size_t len = 0;
    for (size_t i = 0; i < text.len; ++i) {
        if (text[i] == '\'') continue;
        out[len] = text[i];
        ++len;
    }
    return len;
}

/* Copies the text of a string with its escapes decoded, and returns the length, which is
 * no more than that of the text. */
size_t sc_lex_core_unescape(const uint8_t[_Slice] text, uint8_t[_Slice] out) {
    size_t len = 0;
    size_t at = 0;
    while (at < text.len) {
        uint8_t c = text[at];
        ++at;
        out[len] = c == '\\' ? (uint8_t)escape(text, &at) : c;
        ++len;
    }
    return len;
}

/* Whether all of `text` is one preprocessing number. */
bool sc_lex_core_is_pp_number(const uint8_t[_Slice] text) {
    size_t first = byte_at(text, 0) == '.' ? 1 : 0;
    return is_digit(byte_at(text, first)) && pp_number_end(text, first + 1, false) == text.len;
}

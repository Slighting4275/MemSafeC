#include "front/lex.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void sc_tokvec_init(ScTokenVec *v) {
    v->data = nullptr;
    v->len = 0;
    v->cap = 0;
}

void sc_tokvec_destroy(ScTokenVec *v) {
    free(v->data);
    v->data = nullptr;
    v->len = 0;
    v->cap = 0;
}

void sc_tokvec_push(ScTokenVec *v, ScToken tok) {
    if (v->len >= v->cap) {
        /* Zero selects the existing fatal path before either product can wrap. */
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
    switch (kind) {
        case SC_TOK_EOF: return "end of file";
        case SC_TOK_ERROR: return "error";
        case SC_TOK_IDENT: return "identifier";
        case SC_TOK_LIFETIME: return "lifetime";
        case SC_TOK_INT_LIT: return "integer literal";
        case SC_TOK_FLOAT_LIT: return "float literal";
        case SC_TOK_CHAR_LIT: return "char literal";
        case SC_TOK_STR_LIT: return "string literal";
        case SC_TOK_PP_NUMBER: return "preprocessing number";
        case SC_TOK_KW_AUTO: return "auto";
        case SC_TOK_KW_BOOL: return "bool";
        case SC_TOK_KW_BREAK: return "break";
        case SC_TOK_KW_CASE: return "case";
        case SC_TOK_KW_CHAR: return "char";
        case SC_TOK_KW_CONST: return "const";
        case SC_TOK_KW_CONSTEXPR: return "constexpr";
        case SC_TOK_KW_CONTINUE: return "continue";
        case SC_TOK_KW_DEFAULT: return "default";
        case SC_TOK_KW_DO: return "do";
        case SC_TOK_KW_DOUBLE: return "double";
        case SC_TOK_KW_ELSE: return "else";
        case SC_TOK_KW_ENUM: return "enum";
        case SC_TOK_KW_EXTERN: return "extern";
        case SC_TOK_KW_FALSE: return "false";
        case SC_TOK_KW_FLOAT: return "float";
        case SC_TOK_KW_FOR: return "for";
        case SC_TOK_KW_GOTO: return "goto";
        case SC_TOK_KW_IF: return "if";
        case SC_TOK_KW_INLINE: return "inline";
        case SC_TOK_KW_INT: return "int";
        case SC_TOK_KW_LONG: return "long";
        case SC_TOK_KW_NULLPTR: return "nullptr";
        case SC_TOK_KW_RESTRICT: return "restrict";
        case SC_TOK_KW_RETURN: return "return";
        case SC_TOK_KW_SHORT: return "short";
        case SC_TOK_KW_SIGNED: return "signed";
        case SC_TOK_KW_SIZEOF: return "sizeof";
        case SC_TOK_KW_ALIGNOF: return "alignof";
        case SC_TOK_KW_ALIGNAS: return "alignas";
        case SC_TOK_KW_GENERIC: return "_Generic";
        case SC_TOK_KW_STATIC: return "static";
        case SC_TOK_KW_STATIC_ASSERT: return "static_assert";
        case SC_TOK_KW_STRUCT: return "struct";
        case SC_TOK_KW_SWITCH: return "switch";
        case SC_TOK_KW_TRUE: return "true";
        case SC_TOK_KW_TYPEDEF: return "typedef";
        case SC_TOK_KW_TYPEOF: return "typeof";
        case SC_TOK_KW_TYPEOF_UNQUAL: return "typeof_unqual";
        case SC_TOK_KW_BITINT: return "_BitInt";
        case SC_TOK_KW_UNION: return "union";
        case SC_TOK_KW_UNSIGNED: return "unsigned";
        case SC_TOK_KW_VOID: return "void";
        case SC_TOK_KW_VOLATILE: return "volatile";
        case SC_TOK_KW_WHILE: return "while";
        case SC_TOK_KW_ATOMIC: return "_Atomic";
        case SC_TOK_KW_THREAD_LOCAL: return "thread_local";
        case SC_TOK_KW_OWNED: return "_Owned";
        case SC_TOK_KW_NULLABLE: return "_Nullable";
        case SC_TOK_KW_NOESCAPE: return "_Noescape";
        case SC_TOK_KW_SC_STATIC: return "_Static";
        case SC_TOK_KW_SLICE: return "_Slice";
        case SC_TOK_KW_TAKE: return "_Take";
        case SC_TOK_KW_UNSAFE: return "__unsafe";
        case SC_TOK_KW_DEFER: return "defer";
        case SC_TOK_KW_ARENA: return "arena";
        case SC_TOK_KW_BIT_CAST: return "sc_bit_cast";
        case SC_TOK_LPAREN: return "(";
        case SC_TOK_RPAREN: return ")";
        case SC_TOK_LBRACE: return "{";
        case SC_TOK_RBRACE: return "}";
        case SC_TOK_LBRACKET: return "[";
        case SC_TOK_RBRACKET: return "]";
        case SC_TOK_LBRACKET2: return "[[";
        case SC_TOK_RBRACKET2: return "]]";
        case SC_TOK_SEMI: return ";";
        case SC_TOK_COMMA: return ",";
        case SC_TOK_DOT: return ".";
        case SC_TOK_DOTDOT: return "..";
        case SC_TOK_ELLIPSIS: return "...";
        case SC_TOK_ARROW: return "->";
        case SC_TOK_COLON: return ":";
        case SC_TOK_COLON2: return "::";
        case SC_TOK_QUESTION: return "?";
        case SC_TOK_HASH: return "#";
        case SC_TOK_HASH2: return "##";
        case SC_TOK_PLUS: return "+";
        case SC_TOK_PLUSPLUS: return "++";
        case SC_TOK_PLUS_EQ: return "+=";
        case SC_TOK_MINUS: return "-";
        case SC_TOK_MINUSMINUS: return "--";
        case SC_TOK_MINUS_EQ: return "-=";
        case SC_TOK_STAR: return "*";
        case SC_TOK_STAR_EQ: return "*=";
        case SC_TOK_SLASH: return "/";
        case SC_TOK_SLASH_EQ: return "/=";
        case SC_TOK_PERCENT: return "%";
        case SC_TOK_PERCENT_EQ: return "%=";
        case SC_TOK_AMP: return "&";
        case SC_TOK_AMPAMP: return "&&";
        case SC_TOK_AMP_EQ: return "&=";
        case SC_TOK_PIPE: return "|";
        case SC_TOK_PIPEPIPE: return "||";
        case SC_TOK_PIPE_EQ: return "|=";
        case SC_TOK_CARET: return "^";
        case SC_TOK_CARET_EQ: return "^=";
        case SC_TOK_TILDE: return "~";
        case SC_TOK_BANG: return "!";
        case SC_TOK_BANG_EQ: return "!=";
        case SC_TOK_EQ: return "=";
        case SC_TOK_EQEQ: return "==";
        case SC_TOK_LT: return "<";
        case SC_TOK_LT_EQ: return "<=";
        case SC_TOK_LSHIFT: return "<<";
        case SC_TOK_LSHIFT_EQ: return "<<=";
        case SC_TOK_GT: return ">";
        case SC_TOK_GT_EQ: return ">=";
        case SC_TOK_RSHIFT: return ">>";
        case SC_TOK_RSHIFT_EQ: return ">>=";
    }
    return "<unknown>";
}

static bool sc_is_ident_start(unsigned char c) {
    return isalpha(c) || c == '_';
}

static bool sc_is_ident_cont(unsigned char c) {
    return isalnum(c) || c == '_';
}

static size_t sc_scan_pp_number_tail(const char *text, size_t len, size_t pos, bool stop_at_range) {
    while (pos < len) {
        unsigned char c = (unsigned char)text[pos];
        if (stop_at_range && c == '.' && pos + 1 < len && text[pos + 1] == '.') break;
        if (sc_is_ident_cont(c) || c == '.') {
            ++pos;
        } else if ((c == '+' || c == '-') && strchr("eEpP", text[pos - 1]) != nullptr) {
            ++pos;
        } else if (c == '\'' && pos + 1 < len && sc_is_ident_cont((unsigned char)text[pos + 1])) {
            ++pos;
        } else {
            break;
        }
    }
    return pos;
}

/* Scan decimal digits and separators. A separator needs a digit on each side.
 * POS is never 0: a number starts before its fraction and exponent. */
static size_t sc_scan_float_digits(const char *text, size_t len, size_t pos, bool *invalid_separator) {
    while (pos < len && (isdigit((unsigned char)text[pos]) || text[pos] == '\'')) {
        if (text[pos] == '\'' && (!isdigit((unsigned char)text[pos - 1]) ||
                                  pos + 1 == len || !isdigit((unsigned char)text[pos + 1]))) {
            *invalid_separator = true;
        }
        ++pos;
    }
    return pos;
}

bool sc_lex_is_pp_number(const char *text, size_t len) {
    if (len == 0) return false;
    size_t first = text[0] == '.' ? 1 : 0;
    return first < len && isdigit((unsigned char)text[first]) &&
           sc_scan_pp_number_tail(text, len, first + 1, false) == len;
}

typedef struct ScKwEntry {
    const char *text;
    ScTokKind kind;
} ScKwEntry;

static const ScKwEntry SC_KEYWORDS[] = {
    { "auto",          SC_TOK_KW_AUTO },
    { "bool",          SC_TOK_KW_BOOL },
    { "_Bool",         SC_TOK_KW_BOOL },
    { "break",         SC_TOK_KW_BREAK },
    { "case",          SC_TOK_KW_CASE },
    { "char",          SC_TOK_KW_CHAR },
    { "const",         SC_TOK_KW_CONST },
    { "constexpr",     SC_TOK_KW_CONSTEXPR },
    { "continue",      SC_TOK_KW_CONTINUE },
    { "default",       SC_TOK_KW_DEFAULT },
    { "do",            SC_TOK_KW_DO },
    { "double",        SC_TOK_KW_DOUBLE },
    { "else",          SC_TOK_KW_ELSE },
    { "enum",          SC_TOK_KW_ENUM },
    { "extern",        SC_TOK_KW_EXTERN },
    { "false",         SC_TOK_KW_FALSE },
    { "float",         SC_TOK_KW_FLOAT },
    { "for",           SC_TOK_KW_FOR },
    { "goto",          SC_TOK_KW_GOTO },
    { "if",            SC_TOK_KW_IF },
    { "inline",        SC_TOK_KW_INLINE },
    { "int",           SC_TOK_KW_INT },
    { "long",          SC_TOK_KW_LONG },
    { "nullptr",       SC_TOK_KW_NULLPTR },
    { "restrict",      SC_TOK_KW_RESTRICT },
    { "return",        SC_TOK_KW_RETURN },
    { "short",         SC_TOK_KW_SHORT },
    { "signed",        SC_TOK_KW_SIGNED },
    { "sizeof",        SC_TOK_KW_SIZEOF },
    { "alignof",       SC_TOK_KW_ALIGNOF },
    { "_Alignof",      SC_TOK_KW_ALIGNOF },
    { "alignas",       SC_TOK_KW_ALIGNAS },
    { "_Alignas",      SC_TOK_KW_ALIGNAS },
    { "_Generic",      SC_TOK_KW_GENERIC },
    { "static",        SC_TOK_KW_STATIC },
    { "static_assert", SC_TOK_KW_STATIC_ASSERT },
    { "struct",        SC_TOK_KW_STRUCT },
    { "switch",        SC_TOK_KW_SWITCH },
    { "true",          SC_TOK_KW_TRUE },
    { "typedef",       SC_TOK_KW_TYPEDEF },
    { "typeof",        SC_TOK_KW_TYPEOF },
    { "typeof_unqual", SC_TOK_KW_TYPEOF_UNQUAL },
    { "_BitInt",       SC_TOK_KW_BITINT },
    { "union",         SC_TOK_KW_UNION },
    { "unsigned",      SC_TOK_KW_UNSIGNED },
    { "void",          SC_TOK_KW_VOID },
    { "volatile",      SC_TOK_KW_VOLATILE },
    { "while",         SC_TOK_KW_WHILE },
    { "_Atomic",       SC_TOK_KW_ATOMIC },
    { "thread_local",  SC_TOK_KW_THREAD_LOCAL },
    { "_Thread_local", SC_TOK_KW_THREAD_LOCAL },
    { "_Owned",        SC_TOK_KW_OWNED },
    { "_Nullable",     SC_TOK_KW_NULLABLE },
    { "_Noescape",     SC_TOK_KW_NOESCAPE },
    { "_Static",       SC_TOK_KW_SC_STATIC },
    { "_Slice",        SC_TOK_KW_SLICE },
    { "_Take",         SC_TOK_KW_TAKE },
    { "__unsafe",      SC_TOK_KW_UNSAFE },
    { "defer",         SC_TOK_KW_DEFER },
    { "arena",         SC_TOK_KW_ARENA },
    { "sc_bit_cast",   SC_TOK_KW_BIT_CAST },
};

static ScTokKind sc_lookup_keyword(const char *s, size_t len) {
    size_t n = sizeof(SC_KEYWORDS) / sizeof(SC_KEYWORDS[0]);
    for (size_t i = 0; i < n; ++i) {
        if (strlen(SC_KEYWORDS[i].text) == len && memcmp(SC_KEYWORDS[i].text, s, len) == 0) {
            return SC_KEYWORDS[i].kind;
        }
    }
    return SC_TOK_IDENT;
}

static uint64_t sc_parse_escape(const char *src, size_t len, size_t *pos) {
    if (*pos >= len) {
        return 0;
    }
    char c = src[(*pos)++];
    switch (c) {
        case 'n':  return '\n';
        case 'r':  return '\r';
        case 't':  return '\t';
        case '0':  return '\0';
        case '\\': return '\\';
        case '\'': return '\'';
        case '"':  return '"';
        case 'a':  return '\a';
        case 'b':  return '\b';
        case 'f':  return '\f';
        case 'v':  return '\v';
        case 'x': {
            uint64_t val = 0;
            while (*pos < len && isxdigit((unsigned char)src[*pos])) {
                char h = src[(*pos)++];
                uint64_t d = (h >= '0' && h <= '9') ? (uint64_t)(h - '0')
                           : (h >= 'a' && h <= 'f') ? (uint64_t)(h - 'a' + 10)
                           : (uint64_t)(h - 'A' + 10);
                val = (val << 4) | d;
            }
            return val;
        }
        default: return (unsigned char)c;
    }
}

/* Whether sc_parse_escape gives every escape of the string literal whose text
 * starts at `pos` its C value. It does not for octal escapes other than \0,
 * \x without a value of 0 to 0xff, and letters C gives another meaning. */
static bool sc_escapes_match_c(const char *src, size_t len, size_t pos) {
    while (pos < len && src[pos] != '"' && src[pos] != '\n') {
        if (src[pos++] != '\\') continue;
        if (pos >= len) break;
        char c = src[pos++];
        if (c == '0') {
            if (pos < len && src[pos] >= '0' && src[pos] <= '7') return false;
        } else if (c == 'x') {
            size_t digits = pos;
            while (pos < len && src[pos] == '0') ++pos;
            size_t significant = pos;
            while (pos < len && isxdigit((unsigned char)src[pos])) ++pos;
            if (pos == digits || pos - significant > 2) return false;
        } else if (c == '\0' || strchr("nrt\\'\"abfv?", c) == nullptr) {
            return false;
        }
    }
    return true;
}

static bool sc_parse_int_suffix(const char *suffix, size_t len, ScToken *tok) {
    size_t pos = 0;
    if (pos < len && (suffix[pos] == 'u' || suffix[pos] == 'U')) {
        tok->int_is_unsigned = true;
        ++pos;
    }
    if (pos < len && (suffix[pos] == 'l' || suffix[pos] == 'L')) {
        char first = suffix[pos++];
        tok->int_long_count = 1;
        if (pos < len && suffix[pos] == first) {
            tok->int_long_count = 2;
            ++pos;
        }
    }
    if (!tok->int_is_unsigned && pos < len && (suffix[pos] == 'u' || suffix[pos] == 'U')) {
        tok->int_is_unsigned = true;
        ++pos;
    }
    return pos == len;
}

/* An operator has at most this many bytes. */
static constexpr size_t SC_LEX_AHEAD = 4;

/* Reads that many without the line splices between them, or 0 past the end, and where each one ends. */
static void sc_lex_read_ahead(const char *src, size_t len, size_t at, char bytes[static SC_LEX_AHEAD],
                              size_t ends[static SC_LEX_AHEAD]) {
    for (size_t i = 0; i < SC_LEX_AHEAD; ++i) {
        bytes[i] = at < len ? src[at] : '\0';
        ends[i] = ++at;
        while (at + 1 < len && src[at] == '\\' && src[at + 1] == '\n') at += 2;
    }
}

/* How long the bracket at the start is, spelled as itself or as a digraph, or 0 for something else. */
static size_t sc_bracket_len(const char *text, char bracket, const char *digraph) {
    if (text[0] == bracket) return 1;
    return text[0] == digraph[0] && text[1] == digraph[1] ? 2 : 0;
}

/* Reads brackets, joined if there are two, and the digraphs. Returns the length, or 0 for something else. */
static size_t sc_lex_bracket_or_digraph(const char ahead[static SC_LEX_AHEAD], ScTokKind *kind, size_t *first_bracket) {
    static const struct { char bracket; const char *digraph; ScTokKind one, two; } PAIRS[] = {
        { '[', "<:", SC_TOK_LBRACKET, SC_TOK_LBRACKET2 },
        { ']', ":>", SC_TOK_RBRACKET, SC_TOK_RBRACKET2 },
    };
    for (size_t p = 0; p < 2; ++p) {
        const size_t first = sc_bracket_len(ahead, PAIRS[p].bracket, PAIRS[p].digraph);
        if (first == 0) continue;
        const size_t second = sc_bracket_len(ahead + first, PAIRS[p].bracket, PAIRS[p].digraph);
        *kind = second == 0 ? PAIRS[p].one : PAIRS[p].two;
        *first_bracket = first;
        return first + second;
    }
    static const struct { const char *spelling; ScTokKind kind; } DIGRAPHS[] = {
        { "<%", SC_TOK_LBRACE }, { "%>", SC_TOK_RBRACE }, { "%:%:", SC_TOK_HASH2 }, { "%:", SC_TOK_HASH },
    };
    for (size_t d = 0; d < sizeof DIGRAPHS / sizeof *DIGRAPHS; ++d) {
        const size_t size = strlen(DIGRAPHS[d].spelling);
        if (memcmp(ahead, DIGRAPHS[d].spelling, size) != 0) continue;
        *kind = DIGRAPHS[d].kind;
        return size;
    }
    return 0;
}

bool sc_lex_file(ScSourceManager *srcmgr,
                 ScInterner *intern,
                 ScDiagEngine *diag,
                 ScFileId file_id,
                 ScTokenVec *out_tokens) {
    const ScSourceFile *f = sc_srcmgr_get(srcmgr, file_id);
    if (f == nullptr) {
        return false;
    }

    const char *src = f->content;
    size_t len = f->len;
    size_t i = 0;
    bool at_bol = true;
    bool leading_space = false;

    while (i < len) {
        char c = src[i];

        /* Whitespace */
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            leading_space = true;
            i++;
            continue;
        }
        if (c == '\n') {
            at_bol = true;
            leading_space = true;
            i++;
            continue;
        }
        /* Line splice */
        if (c == '\\' && i + 1 < len && src[i + 1] == '\n') {
            i += 2;
            continue;
        }

        /* Comments */
        if (c == '/' && i + 1 < len && src[i + 1] == '/') {
            i += 2;
            while (i < len && src[i] != '\n') {
                i++;
            }
            leading_space = true;
            continue;
        }
        if (c == '/' && i + 1 < len && src[i + 1] == '*') {
            size_t start = i;
            i += 2;
            bool closed = false;
            while (i + 1 < len) {
                if (src[i] == '*' && src[i + 1] == '/') {
                    i += 2;
                    closed = true;
                    break;
                }
                /* A block comment is one space, even across physical lines. */
                i++;
            }
            if (!closed) {
                sc_diag_error(diag, "SC0101", sc_span_make(file_id, (uint32_t)start, 2),
                              "unterminated block comment");
                return false;
            }
            leading_space = true;
            continue;
        }

        size_t start = i;
        ScToken tok = {
            .kind = SC_TOK_ERROR,
            .span = sc_span_make(file_id, (uint32_t)start, 1),
            .spelling_offset_hi = (uint32_t)(start >> 32),
            .at_bol = at_bol,
            .has_leading_space = leading_space,
        };
        at_bol = false;
        leading_space = false;

        /* Identifiers & keywords */
        if (sc_is_ident_start((unsigned char)c)) {
            i++;
            while (i < len && sc_is_ident_cont((unsigned char)src[i])) {
                i++;
            }
            size_t tok_len = i - start;
            tok.span.len = (uint32_t)tok_len;
            tok.spelling_len_hi = (uint32_t)(tok_len >> 32);
            tok.kind = sc_lookup_keyword(src + start, tok_len);
            tok.sym = sc_intern_n(intern, src + start, tok_len);
            sc_tokvec_push(out_tokens, tok);
            continue;
        }

        /* Numbers (decimal, hex 0x, binary 0b, octal 0, float, C23 digit separators ') */
        if (isdigit((unsigned char)c)) {
            uint64_t val = 0;
            bool is_float = false;
            int base = 10;

            if (c == '0' && i + 1 < len && (src[i + 1] == 'x' || src[i + 1] == 'X')) {
                base = 16;
                i += 2;
            } else if (c == '0' && i + 1 < len && (src[i + 1] == 'b' || src[i + 1] == 'B')) {
                base = 2;
                i += 2;
            }
            unsigned radix = base == 10 && c == '0' ? 8U : (unsigned)base;
            bool invalid_digit = false, overflow = false;
            bool previous_digit = false, invalid_separator = false;

            while (i < len) {
                char d = src[i];
                if (d == '\'') {
                    invalid_separator |= !previous_digit;
                    previous_digit = false;
                    i++;
                    continue;
                }
                unsigned digit;
                if (d >= '0' && d <= '9') digit = (unsigned)(d - '0');
                else if (d >= 'a' && d <= 'f') digit = (unsigned)(d - 'a' + 10);
                else if (d >= 'A' && d <= 'F') digit = (unsigned)(d - 'A' + 10);
                else break;
                if (digit >= (unsigned)base) break;
                previous_digit = true;
                invalid_digit |= digit >= radix;
                overflow |= val > (UINT64_MAX - digit) / radix;
                if (!overflow) val = val * radix + digit;
                i++;
            }

            /* Check for float fractional part (avoid consuming '..' range operator!) */
            if (base == 10 && i < len && src[i] == '.' &&
                !(i + 1 < len && src[i + 1] == '.')) {
                is_float = true;
                i = sc_scan_float_digits(src, len, i + 1, &invalid_separator);
            }
            bool missing_exponent = false;
            if (base == 10 && i < len && (src[i] == 'e' || src[i] == 'E')) {
                is_float = true;
                i++;
                if (i < len && (src[i] == '+' || src[i] == '-')) {
                    i++;
                }
                size_t exponent = i;
                i = sc_scan_float_digits(src, len, i, &invalid_separator);
                missing_exponent = i == exponent;
            }

            if (is_float) {
                /* Strip digit separators for strtod. A literal cut short could lose its exponent. */
                char *fbuf = malloc(i - start + 1);
                if (fbuf == nullptr) {
                    abort();
                }
                size_t fi = 0;
                for (size_t k = start; k < i; ++k) {
                    if (src[k] != '\'') {
                        fbuf[fi++] = src[k];
                    }
                }
                fbuf[fi] = '\0';
                if (i < len && (src[i] == 'f' || src[i] == 'F' || src[i] == 'l' || src[i] == 'L')) {
                    tok.float_is_f32 = src[i] == 'f' || src[i] == 'F';
                    i++;
                }
                /* PREVIOUS_DIGIT is about the last character before the point or the exponent. */
                tok.kind = previous_digit && !invalid_separator && !missing_exponent ? SC_TOK_FLOAT_LIT : SC_TOK_PP_NUMBER;
                tok.float_val = tok.float_is_f32 ? (double)strtof(fbuf, nullptr) : strtod(fbuf, nullptr);
                free(fbuf);
            } else {
                size_t suffix_start = i;
                while (i < len && (src[i] == 'u' || src[i] == 'U' || src[i] == 'l' || src[i] == 'L')) {
                    i++;
                }
                bool valid_suffix = sc_parse_int_suffix(src + suffix_start, i - suffix_start, &tok);
                /* Keep incomplete preprocessing numbers available for token pasting. */
                tok.kind = previous_digit && !invalid_separator && valid_suffix ? SC_TOK_INT_LIT : SC_TOK_PP_NUMBER;
                tok.int_val = val;
                tok.int_is_decimal = (radix == 10);
                if (invalid_digit || overflow) {
                    sc_diag_error(diag, "SC0105", sc_span_make(file_id, (uint32_t)start, (uint32_t)(i - start)),
                                  invalid_digit ? "invalid digit in octal literal" : "integer literal exceeds 64 bits");
                }
            }
            /* A malformed suffix is part of the number, even if it names a macro. */
            size_t end = sc_scan_pp_number_tail(src, len, i, true);
            if (end > i) tok.kind = SC_TOK_PP_NUMBER;
            i = end;
            tok.span.len = (uint32_t)(i - start);
            tok.spelling_len_hi = (uint32_t)((i - start) >> 32);
            sc_tokvec_push(out_tokens, tok);
            continue;
        }

        /* Character literal vs Lifetime tick ('a vs 'a') */
        if (c == '\'') {
            /* If followed by ident_start and NOT a closing tick right after 1 char,
             * it is a lifetime token ('a, 'A, 'static) unless it's 'x' (char lit). */
            if (i + 1 < len && sc_is_ident_start((unsigned char)src[i + 1]) &&
                !(i + 2 < len && src[i + 2] == '\'')) {
                i++;
                while (i < len && sc_is_ident_cont((unsigned char)src[i])) {
                    i++;
                }
                tok.kind = SC_TOK_LIFETIME;
                tok.span.len = (uint32_t)(i - start);
                tok.spelling_len_hi = (uint32_t)((i - start) >> 32);
                tok.sym = sc_intern_n(intern, src + start + 1, (i - start) - 1);
                sc_tokvec_push(out_tokens, tok);
                continue;
            }
            /* Standard char literal */
            i++;
            uint64_t ch_val = 0;
            if (i < len && src[i] == '\\') {
                i++;
                ch_val = sc_parse_escape(src, len, &i);
            } else if (i < len && src[i] != '\'') {
                ch_val = (unsigned char)src[i++];
            }
            if (i >= len || src[i] != '\'') {
                sc_diag_error(diag, "SC0102", sc_span_make(file_id, (uint32_t)start, (uint32_t)(i - start)),
                              "unterminated character literal");
                return false;
            }
            i++;
            tok.kind = SC_TOK_CHAR_LIT;
            tok.int_val = ch_val;
            tok.span.len = (uint32_t)(i - start);
            tok.spelling_len_hi = (uint32_t)((i - start) >> 32);
            sc_tokvec_push(out_tokens, tok);
            continue;
        }

        /* String literal */
        if (c == '"') {
            tok.str_inexact = !sc_escapes_match_c(src, len, i + 1);
            i++;
            size_t cap = 64;
            size_t slen = 0;
            char *buf = malloc(cap);
            if (buf == nullptr) {
                abort();
            }
            bool closed = false;
            while (i < len) {
                if (src[i] == '"') {
                    i++;
                    closed = true;
                    break;
                }
                if (src[i] == '\n') {
                    break;
                }
                char out_c = 0;
                if (src[i] == '\\') {
                    i++;
                    out_c = (char)sc_parse_escape(src, len, &i);
                } else {
                    out_c = src[i++];
                }
                if (slen + 1 >= cap) {
                    cap *= 2;
                    char *nb = realloc(buf, cap);
                    if (nb == nullptr) {
                        free(buf);
                        abort();
                    }
                    buf = nb;
                }
                buf[slen++] = out_c;
            }
            if (!closed) {
                free(buf);
                sc_diag_error(diag, "SC0103", sc_span_make(file_id, (uint32_t)start, (uint32_t)(i - start)),
                              "unterminated string literal");
                return false;
            }
            tok.kind = SC_TOK_STR_LIT;
            tok.sym = sc_intern_n(intern, buf, slen);
            tok.span.len = (uint32_t)(i - start);
            tok.spelling_len_hi = (uint32_t)((i - start) >> 32);
            free(buf);
            sc_tokvec_push(out_tokens, tok);
            continue;
        }

        char ahead[SC_LEX_AHEAD];
        size_t ends[SC_LEX_AHEAD];
        sc_lex_read_ahead(src, len, start, ahead, ends);
        size_t first_bracket = 0;
        const size_t length = sc_lex_bracket_or_digraph(ahead, &tok.kind, &first_bracket);
        if (length != 0) {
            i = ends[length - 1];
            if (tok.kind == SC_TOK_RBRACKET2) tok.int_val = ends[first_bracket - 1] - start;
            tok.span.len = (uint32_t)(i - start);
            tok.spelling_len_hi = (uint32_t)((i - start) >> 32);
            sc_tokvec_push(out_tokens, tok);
            continue;
        }

        /* Multi-character & single-character operators/punctuation. `i` counts the bytes without splices. */
        char c2 = ahead[1];
        char c3 = ahead[2];

        switch (c) {
            case '(': tok.kind = SC_TOK_LPAREN; i++; break;
            case ')': tok.kind = SC_TOK_RPAREN; i++; break;
            case '{': tok.kind = SC_TOK_LBRACE; i++; break;
            case '}': tok.kind = SC_TOK_RBRACE; i++; break;
            case ';': tok.kind = SC_TOK_SEMI; i++; break;
            case ',': tok.kind = SC_TOK_COMMA; i++; break;
            case '?': tok.kind = SC_TOK_QUESTION; i++; break;
            case '~': tok.kind = SC_TOK_TILDE; i++; break;
            case '.':
                if (c2 == '.' && c3 == '.') { tok.kind = SC_TOK_ELLIPSIS; i += 3; }
                else if (c2 == '.')         { tok.kind = SC_TOK_DOTDOT;   i += 2; }
                else                        { tok.kind = SC_TOK_DOT;      i++; }
                break;
            case ':':
                if (c2 == ':') { tok.kind = SC_TOK_COLON2; i += 2; }
                else           { tok.kind = SC_TOK_COLON;  i++; }
                break;
            case '#':
                if (c2 == '#') { tok.kind = SC_TOK_HASH2; i += 2; }
                else           { tok.kind = SC_TOK_HASH;  i++; }
                break;
            case '+':
                if (c2 == '+')      { tok.kind = SC_TOK_PLUSPLUS; i += 2; }
                else if (c2 == '=') { tok.kind = SC_TOK_PLUS_EQ;  i += 2; }
                else                { tok.kind = SC_TOK_PLUS;     i++; }
                break;
            case '-':
                if (c2 == '>')      { tok.kind = SC_TOK_ARROW;      i += 2; }
                else if (c2 == '-') { tok.kind = SC_TOK_MINUSMINUS; i += 2; }
                else if (c2 == '=') { tok.kind = SC_TOK_MINUS_EQ;   i += 2; }
                else                { tok.kind = SC_TOK_MINUS;      i++; }
                break;
            case '*':
                if (c2 == '=') { tok.kind = SC_TOK_STAR_EQ; i += 2; }
                else           { tok.kind = SC_TOK_STAR;    i++; }
                break;
            case '/':
                if (c2 == '=') { tok.kind = SC_TOK_SLASH_EQ; i += 2; }
                else           { tok.kind = SC_TOK_SLASH;    i++; }
                break;
            case '%':
                if (c2 == '=') { tok.kind = SC_TOK_PERCENT_EQ; i += 2; }
                else           { tok.kind = SC_TOK_PERCENT;    i++; }
                break;
            case '&':
                if (c2 == '&')      { tok.kind = SC_TOK_AMPAMP; i += 2; }
                else if (c2 == '=') { tok.kind = SC_TOK_AMP_EQ; i += 2; }
                else                { tok.kind = SC_TOK_AMP;    i++; }
                break;
            case '|':
                if (c2 == '|')      { tok.kind = SC_TOK_PIPEPIPE; i += 2; }
                else if (c2 == '=') { tok.kind = SC_TOK_PIPE_EQ;  i += 2; }
                else                { tok.kind = SC_TOK_PIPE;     i++; }
                break;
            case '^':
                if (c2 == '=') { tok.kind = SC_TOK_CARET_EQ; i += 2; }
                else           { tok.kind = SC_TOK_CARET;    i++; }
                break;
            case '!':
                if (c2 == '=') { tok.kind = SC_TOK_BANG_EQ; i += 2; }
                else           { tok.kind = SC_TOK_BANG;    i++; }
                break;
            case '=':
                if (c2 == '=') { tok.kind = SC_TOK_EQEQ; i += 2; }
                else           { tok.kind = SC_TOK_EQ;   i++; }
                break;
            case '<':
                if (c2 == '<' && c3 == '=') { tok.kind = SC_TOK_LSHIFT_EQ; i += 3; }
                else if (c2 == '<')         { tok.kind = SC_TOK_LSHIFT;    i += 2; }
                else if (c2 == '=')         { tok.kind = SC_TOK_LT_EQ;     i += 2; }
                else                        { tok.kind = SC_TOK_LT;        i++; }
                break;
            case '>':
                if (c2 == '>' && c3 == '=') { tok.kind = SC_TOK_RSHIFT_EQ; i += 3; }
                else if (c2 == '>')         { tok.kind = SC_TOK_RSHIFT;    i += 2; }
                else if (c2 == '=')         { tok.kind = SC_TOK_GT_EQ;     i += 2; }
                else                        { tok.kind = SC_TOK_GT;        i++; }
                break;
            default:
                sc_diag_error(diag, "SC0104", sc_span_make(file_id, (uint32_t)start, 1),
                              "unexpected character in source");
                return false;
        }
        i = ends[i - start - 1];
        tok.span.len = (uint32_t)(i - start);
        tok.spelling_len_hi = (uint32_t)((i - start) >> 32);
        sc_tokvec_push(out_tokens, tok);
    }

    ScToken eof = {
        .kind = SC_TOK_EOF,
        .span = sc_span_make(file_id, (uint32_t)len, 0),
        .at_bol = at_bol,
    };
    sc_tokvec_push(out_tokens, eof);
    return true;
}

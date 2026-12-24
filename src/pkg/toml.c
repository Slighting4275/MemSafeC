#define _POSIX_C_SOURCE 200809L

#include "pkg/toml.h"

#include <stdarg.h>
#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct TomlParser {
    const char *src;
    size_t len;
    size_t pos;
    size_t line;
    size_t key_count;
    size_t table_count;
    char *err;
    size_t err_cap;
    bool failed;
} TomlParser;

static bool toml_err(TomlParser *p, const char *fmt, ...) {
    if (!p->failed && p->err != nullptr && p->err_cap > 0) {
        int n = snprintf(p->err, p->err_cap, "line %zu: ", p->line);
        if (n > 0 && (size_t)n < p->err_cap) {
            va_list ap;
            va_start(ap, fmt);
            vsnprintf(p->err + n, p->err_cap - (size_t)n, fmt, ap);
            va_end(ap);
        }
    }
    p->failed = true;
    return false;
}

static ScTomlValue *toml_new(ScTomlKind kind) {
    ScTomlValue *v = calloc(1, sizeof(*v));
    if (v == nullptr) abort();
    v->kind = kind;
    return v;
}

void sc_toml_free(ScTomlValue *v) {
    if (v == nullptr) return;
    switch (v->kind) {
    case SC_TOML_STRING:
        free(v->str);
        break;
    case SC_TOML_ARRAY:
        for (size_t i = 0; i < v->array.count; ++i) sc_toml_free(v->array.items[i]);
        free(v->array.items);
        break;
    case SC_TOML_TABLE:
        for (size_t i = 0; i < v->table.count; ++i) {
            free(v->table.entries[i].key);
            sc_toml_free(v->table.entries[i].val);
        }
        free(v->table.entries);
        break;
    case SC_TOML_BOOL:
    case SC_TOML_INT:
        break;
    }
    free(v);
}

const ScTomlValue *sc_toml_table_get(const ScTomlTable *t, const char *key) {
    if (t == nullptr || key == nullptr) return nullptr;
    for (size_t i = 0; i < t->count; ++i) {
        if (strcmp(t->entries[i].key, key) == 0) return t->entries[i].val;
    }
    return nullptr;
}

static ScTomlValue *toml_table_get_mut(ScTomlTable *t, const char *key) {
    for (size_t i = 0; i < t->count; ++i) {
        if (strcmp(t->entries[i].key, key) == 0) return t->entries[i].val;
    }
    return nullptr;
}

static bool toml_table_put(TomlParser *p, ScTomlTable *t, char *key, ScTomlValue *val) {
    if (t->inline_closed) {
        free(key);
        sc_toml_free(val);
        return toml_err(p, "cannot extend closed inline table");
    }
    if (toml_table_get_mut(t, key) != nullptr) {
        toml_err(p, "duplicate key '%s'", key);
        free(key);
        sc_toml_free(val);
        return false;
    }
    if (p->key_count >= SC_TOML_MAX_KEYS) {
        free(key);
        sc_toml_free(val);
        return toml_err(p, "TOML key limit exceeded (max %zu)", SC_TOML_MAX_KEYS);
    }
    if (t->count >= t->cap) {
        size_t nc = t->cap == 0 ? 8 : t->cap * 2;
        ScTomlEntry *ne = realloc(t->entries, nc * sizeof(*ne));
        if (ne == nullptr) abort();
        t->entries = ne;
        t->cap = nc;
    }
    t->entries[t->count++] = (ScTomlEntry){ .key = key, .val = val };
    p->key_count++;
    return true;
}

static bool toml_array_push(TomlParser *p, ScTomlValue *arr, ScTomlValue *item) {
    if (arr->array.count >= SC_TOML_MAX_ARRAY_ELEMS) {
        sc_toml_free(item);
        return toml_err(p, "TOML array element limit exceeded (max %zu)", SC_TOML_MAX_ARRAY_ELEMS);
    }
    if (arr->array.count >= arr->array.cap) {
        size_t nc = arr->array.cap == 0 ? 8 : arr->array.cap * 2;
        ScTomlValue **ni = realloc(arr->array.items, nc * sizeof(*ni));
        if (ni == nullptr) abort();
        arr->array.items = ni;
        arr->array.cap = nc;
    }
    arr->array.items[arr->array.count++] = item;
    return true;
}

static void skip_ws(TomlParser *p) {
    while (p->pos < p->len && (p->src[p->pos] == ' ' || p->src[p->pos] == '\t')) p->pos++;
}

static void skip_ws_comment_nl(TomlParser *p) {
    while (p->pos < p->len) {
        char c = p->src[p->pos];
        if (c == ' ' || c == '\t' || c == '\r') {
            p->pos++;
        } else if (c == '\n') {
            p->pos++;
            p->line++;
        } else if (c == '#') {
            while (p->pos < p->len && p->src[p->pos] != '\n') p->pos++;
        } else {
            break;
        }
    }
}

static bool expect_eol_or_eof(TomlParser *p) {
    skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == '#') {
        while (p->pos < p->len && p->src[p->pos] != '\n') p->pos++;
    }
    if (p->pos == p->len) return true;
    if (p->src[p->pos] == '\r') {
        p->pos++;
        if (p->pos < p->len && p->src[p->pos] == '\n') {
            p->pos++;
            p->line++;
            return true;
        }
        return toml_err(p, "bare carriage return");
    }
    if (p->src[p->pos] == '\n') {
        p->pos++;
        p->line++;
        return true;
    }
    return toml_err(p, "unexpected trailing token '%c'", p->src[p->pos]);
}

static bool is_bare_key_char(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static bool append_byte(TomlParser *p, char **buf, size_t *len, size_t *cap, char ch) {
    if (*len >= SC_TOML_MAX_STRING) return toml_err(p, "string exceeds max length (%zu)", SC_TOML_MAX_STRING);
    if (*len + 1 >= *cap) {
        size_t nc = *cap == 0 ? 64 : *cap * 2;
        if (nc > SC_TOML_MAX_STRING + 1) nc = SC_TOML_MAX_STRING + 1;
        char *nb = realloc(*buf, nc);
        if (nb == nullptr) abort();
        *buf = nb;
        *cap = nc;
    }
    (*buf)[(*len)++] = ch;
    (*buf)[*len] = '\0';
    return true;
}

static bool append_utf8(TomlParser *p, char **buf, size_t *len, size_t *cap, uint32_t cp) {
    if (cp > 0x10FFFFU || (cp >= 0xD800U && cp <= 0xDFFFU)) {
        return toml_err(p, "invalid unicode scalar value in string escape");
    }
    if (cp < 0x80U) {
        return append_byte(p, buf, len, cap, (char)cp);
    }
    if (cp < 0x800U) {
        return append_byte(p, buf, len, cap, (char)(0xC0U | (cp >> 6))) &&
               append_byte(p, buf, len, cap, (char)(0x80U | (cp & 0x3FU)));
    }
    if (cp < 0x10000U) {
        return append_byte(p, buf, len, cap, (char)(0xE0U | (cp >> 12))) &&
               append_byte(p, buf, len, cap, (char)(0x80U | ((cp >> 6) & 0x3FU))) &&
               append_byte(p, buf, len, cap, (char)(0x80U | (cp & 0x3FU)));
    }
    return append_byte(p, buf, len, cap, (char)(0xF0U | (cp >> 18))) &&
           append_byte(p, buf, len, cap, (char)(0x80U | ((cp >> 12) & 0x3FU))) &&
           append_byte(p, buf, len, cap, (char)(0x80U | ((cp >> 6) & 0x3FU))) &&
           append_byte(p, buf, len, cap, (char)(0x80U | (cp & 0x3FU)));
}

static char *parse_basic_string(TomlParser *p) {
    if (p->pos >= p->len || p->src[p->pos] != '"') {
        toml_err(p, "expected '\"'");
        return nullptr;
    }
    p->pos++;
    if (p->pos + 1 < p->len && p->src[p->pos] == '"' && p->src[p->pos + 1] == '"') {
        toml_err(p, "multiline strings are not supported in strict TOML subset");
        return nullptr;
    }
    char *buf = malloc(64);
    if (buf == nullptr) abort();
    buf[0] = '\0';
    size_t len = 0, cap = 64;
    while (p->pos < p->len) {
        unsigned char uc = (unsigned char)p->src[p->pos++];
        if (uc == '"') return buf;
        if (uc == '\n' || uc == '\r' || uc == 0x7F || (uc < 0x20 && uc != '\t')) {
            free(buf);
            toml_err(p, "unterminated or invalid control character in string");
            return nullptr;
        }
        if (uc == '\\') {
            if (p->pos >= p->len) {
                free(buf);
                toml_err(p, "unterminated escape sequence");
                return nullptr;
            }
            char esc = p->src[p->pos++];
            switch (esc) {
            case '"':  if (!append_byte(p, &buf, &len, &cap, '"'))  { free(buf); return nullptr; } break;
            case '\\': if (!append_byte(p, &buf, &len, &cap, '\\')) { free(buf); return nullptr; } break;
            case 'b':  if (!append_byte(p, &buf, &len, &cap, '\b')) { free(buf); return nullptr; } break;
            case 'f':  if (!append_byte(p, &buf, &len, &cap, '\f')) { free(buf); return nullptr; } break;
            case 'n':  if (!append_byte(p, &buf, &len, &cap, '\n')) { free(buf); return nullptr; } break;
            case 'r':  if (!append_byte(p, &buf, &len, &cap, '\r')) { free(buf); return nullptr; } break;
            case 't':  if (!append_byte(p, &buf, &len, &cap, '\t')) { free(buf); return nullptr; } break;
            case 'u':
            case 'U': {
                size_t digits = (esc == 'u') ? 4 : 8;
                if (p->pos + digits > p->len) {
                    free(buf);
                    toml_err(p, "incomplete unicode escape");
                    return nullptr;
                }
                uint32_t cp = 0;
                for (size_t i = 0; i < digits; ++i) {
                    int hv = hex_val(p->src[p->pos++]);
                    if (hv < 0) {
                        free(buf);
                        toml_err(p, "invalid hex digit in unicode escape");
                        return nullptr;
                    }
                    cp = (cp << 4) | (uint32_t)hv;
                }
                if (!append_utf8(p, &buf, &len, &cap, cp)) { free(buf); return nullptr; }
                break;
            }
            default:
                free(buf);
                toml_err(p, "unknown escape sequence '\\%c'", esc);
                return nullptr;
            }
        } else {
            if (!append_byte(p, &buf, &len, &cap, (char)uc)) { free(buf); return nullptr; }
        }
    }
    free(buf);
    toml_err(p, "unterminated string literal");
    return nullptr;
}

static char *parse_literal_string(TomlParser *p) {
    if (p->pos >= p->len || p->src[p->pos] != '\'') {
        toml_err(p, "expected '\\''");
        return nullptr;
    }
    p->pos++;
    if (p->pos + 1 < p->len && p->src[p->pos] == '\'' && p->src[p->pos + 1] == '\'') {
        toml_err(p, "multiline literal strings are not supported in strict TOML subset");
        return nullptr;
    }
    size_t start = p->pos;
    while (p->pos < p->len) {
        unsigned char uc = (unsigned char)p->src[p->pos];
        if (uc == '\'') {
            size_t n = p->pos - start;
            if (n > SC_TOML_MAX_STRING) {
                toml_err(p, "string exceeds max length (%zu)", SC_TOML_MAX_STRING);
                return nullptr;
            }
            p->pos++;
            char *out = malloc(n + 1);
            if (out == nullptr) abort();
            if (n > 0) memcpy(out, p->src + start, n);
            out[n] = '\0';
            return out;
        }
        if (uc == '\n' || uc == '\r' || uc == 0x7F || (uc < 0x20 && uc != '\t')) {
            toml_err(p, "invalid control character in literal string");
            return nullptr;
        }
        p->pos++;
    }
    toml_err(p, "unterminated literal string");
    return nullptr;
}

static char *parse_key_segment(TomlParser *p) {
    skip_ws(p);
    if (p->pos >= p->len) {
        toml_err(p, "expected key");
        return nullptr;
    }
    if (p->src[p->pos] == '"') return parse_basic_string(p);
    if (p->src[p->pos] == '\'') return parse_literal_string(p);
    size_t start = p->pos;
    while (p->pos < p->len && is_bare_key_char(p->src[p->pos])) p->pos++;
    size_t n = p->pos - start;
    if (n == 0) {
        toml_err(p, "expected key near '%c'", p->src[p->pos]);
        return nullptr;
    }
    if (n > SC_TOML_MAX_STRING) {
        toml_err(p, "key exceeds max length");
        return nullptr;
    }
    char *out = malloc(n + 1);
    if (out == nullptr) abort();
    memcpy(out, p->src + start, n);
    out[n] = '\0';
    return out;
}

static ScTomlValue *parse_value(TomlParser *p, size_t depth);

static ScTomlValue *parse_array(TomlParser *p, size_t depth) {
    if (depth >= SC_TOML_MAX_DEPTH) {
        toml_err(p, "TOML nesting depth exceeded (max %zu)", SC_TOML_MAX_DEPTH);
        return nullptr;
    }
    p->pos++; /* consume '[' */
    ScTomlValue *arr = toml_new(SC_TOML_ARRAY);
    for (;;) {
        skip_ws_comment_nl(p);
        if (p->pos >= p->len) {
            sc_toml_free(arr);
            toml_err(p, "unterminated array");
            return nullptr;
        }
        if (p->src[p->pos] == ']') {
            p->pos++;
            return arr;
        }
        ScTomlValue *item = parse_value(p, depth + 1);
        if (item == nullptr || !toml_array_push(p, arr, item)) {
            sc_toml_free(arr);
            return nullptr;
        }
        skip_ws_comment_nl(p);
        if (p->pos < p->len && p->src[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->pos < p->len && p->src[p->pos] == ']') {
            p->pos++;
            return arr;
        }
        sc_toml_free(arr);
        toml_err(p, "expected ',' or ']' in array");
        return nullptr;
    }
}

static ScTomlValue *parse_inline_table(TomlParser *p, size_t depth) {
    if (depth >= SC_TOML_MAX_DEPTH) {
        toml_err(p, "TOML nesting depth exceeded (max %zu)", SC_TOML_MAX_DEPTH);
        return nullptr;
    }
    if (p->table_count >= SC_TOML_MAX_TABLES) {
        toml_err(p, "TOML table limit exceeded (max %zu)", SC_TOML_MAX_TABLES);
        return nullptr;
    }
    p->table_count++;
    p->pos++; /* consume '{' */
    ScTomlValue *tbl = toml_new(SC_TOML_TABLE);
    tbl->table.explicit_header = true;
    skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == '}') {
        p->pos++;
        tbl->table.inline_closed = true;
        return tbl;
    }
    for (;;) {
        char *key = parse_key_segment(p);
        if (key == nullptr) {
            sc_toml_free(tbl);
            return nullptr;
        }
        skip_ws(p);
        if (p->pos >= p->len || p->src[p->pos] != '=') {
            free(key);
            sc_toml_free(tbl);
            toml_err(p, "expected '=' in inline table");
            return nullptr;
        }
        p->pos++;
        ScTomlValue *val = parse_value(p, depth + 1);
        if (val == nullptr) {
            free(key);
            sc_toml_free(tbl);
            return nullptr;
        }
        if (!toml_table_put(p, &tbl->table, key, val)) {
            sc_toml_free(tbl);
            return nullptr;
        }
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ',') {
            p->pos++;
            skip_ws(p);
            continue;
        }
        if (p->pos < p->len && p->src[p->pos] == '}') {
            p->pos++;
            tbl->table.inline_closed = true;
            return tbl;
        }
        sc_toml_free(tbl);
        toml_err(p, "expected ',' or '}' in inline table");
        return nullptr;
    }
}

static ScTomlValue *parse_int_or_bool(TomlParser *p) {
    size_t start = p->pos;
    if (p->pos + 4 <= p->len && memcmp(p->src + p->pos, "true", 4) == 0 &&
        (p->pos + 4 == p->len || !is_bare_key_char(p->src[p->pos + 4]))) {
        p->pos += 4;
        ScTomlValue *v = toml_new(SC_TOML_BOOL);
        v->boolean = true;
        return v;
    }
    if (p->pos + 5 <= p->len && memcmp(p->src + p->pos, "false", 5) == 0 &&
        (p->pos + 5 == p->len || !is_bare_key_char(p->src[p->pos + 5]))) {
        p->pos += 5;
        ScTomlValue *v = toml_new(SC_TOML_BOOL);
        v->boolean = false;
        return v;
    }
    bool neg = false;
    if (p->src[p->pos] == '+' || p->src[p->pos] == '-') {
        neg = (p->src[p->pos] == '-');
        p->pos++;
    }
    size_t dstart = p->pos;
    if (dstart >= p->len || p->src[dstart] < '0' || p->src[dstart] > '9') {
        p->pos = start;
        toml_err(p, "invalid value token");
        return nullptr;
    }
    uint64_t mag = 0;
    size_t digits = 0;
    bool prev_underscore = false;
    while (p->pos < p->len) {
        char c = p->src[p->pos];
        if (c >= '0' && c <= '9') {
            if (digits == 1 && p->src[dstart] == '0') {
                toml_err(p, "leading zeroes are not permitted in TOML integers");
                return nullptr;
            }
            uint64_t next = 0;
            if (ckd_mul(&next, mag, 10) || ckd_add(&next, next, (uint64_t)(c - '0'))) {
                toml_err(p, "integer literal out of int64_t range");
                return nullptr;
            }
            mag = next;
            digits++;
            prev_underscore = false;
            p->pos++;
        } else if (c == '_') {
            if (digits == 0 || prev_underscore) {
                toml_err(p, "invalid underscore in integer literal");
                return nullptr;
            }
            prev_underscore = true;
            p->pos++;
        } else {
            break;
        }
    }
    if (prev_underscore) {
        toml_err(p, "trailing underscore in integer literal");
        return nullptr;
    }
    int64_t sval = 0;
    if (neg) {
        if (mag > (uint64_t)INT64_MAX + 1ULL) {
            toml_err(p, "negative integer literal out of int64_t range");
            return nullptr;
        }
        sval = (mag == (uint64_t)INT64_MAX + 1ULL) ? INT64_MIN : -(int64_t)mag;
    } else {
        if (mag > (uint64_t)INT64_MAX) {
            toml_err(p, "integer literal out of int64_t range");
            return nullptr;
        }
        sval = (int64_t)mag;
    }
    ScTomlValue *v = toml_new(SC_TOML_INT);
    v->integer = sval;
    return v;
}

static ScTomlValue *parse_value(TomlParser *p, size_t depth) {
    skip_ws(p);
    if (p->pos >= p->len) {
        toml_err(p, "expected value");
        return nullptr;
    }
    char c = p->src[p->pos];
    if (c == '"') {
        char *s = parse_basic_string(p);
        if (s == nullptr) return nullptr;
        ScTomlValue *v = toml_new(SC_TOML_STRING);
        v->str = s;
        return v;
    }
    if (c == '\'') {
        char *s = parse_literal_string(p);
        if (s == nullptr) return nullptr;
        ScTomlValue *v = toml_new(SC_TOML_STRING);
        v->str = s;
        return v;
    }
    if (c == '[') return parse_array(p, depth);
    if (c == '{') return parse_inline_table(p, depth);
    return parse_int_or_bool(p);
}

static ScTomlTable *resolve_header(TomlParser *p, ScTomlTable *root, bool is_aot) {
    char *segs[SC_TOML_MAX_DEPTH];
    size_t seg_count = 0;
    for (;;) {
        if (seg_count >= SC_TOML_MAX_DEPTH) {
            for (size_t i = 0; i < seg_count; ++i) free(segs[i]);
            toml_err(p, "table header depth exceeded");
            return nullptr;
        }
        char *seg = parse_key_segment(p);
        if (seg == nullptr) {
            for (size_t i = 0; i < seg_count; ++i) free(segs[i]);
            return nullptr;
        }
        segs[seg_count++] = seg;
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == '.') {
            p->pos++;
            continue;
        }
        break;
    }
    if (is_aot) {
        if (p->pos + 1 >= p->len || p->src[p->pos] != ']' || p->src[p->pos + 1] != ']') {
            for (size_t i = 0; i < seg_count; ++i) free(segs[i]);
            toml_err(p, "expected ']]' closing array-of-tables header");
            return nullptr;
        }
        p->pos += 2;
    } else {
        if (p->pos >= p->len || p->src[p->pos] != ']') {
            for (size_t i = 0; i < seg_count; ++i) free(segs[i]);
            toml_err(p, "expected ']' closing table header");
            return nullptr;
        }
        p->pos++;
    }
    if (!expect_eol_or_eof(p)) {
        for (size_t i = 0; i < seg_count; ++i) free(segs[i]);
        return nullptr;
    }

    ScTomlTable *cur = root;
    for (size_t i = 0; i + 1 < seg_count; ++i) {
        ScTomlValue *existing = toml_table_get_mut(cur, segs[i]);
        if (existing == nullptr) {
            if (p->table_count >= SC_TOML_MAX_TABLES) {
                for (size_t k = i; k < seg_count; ++k) free(segs[k]);
                toml_err(p, "TOML table limit exceeded");
                return nullptr;
            }
            p->table_count++;
            ScTomlValue *nt = toml_new(SC_TOML_TABLE);
            if (!toml_table_put(p, cur, segs[i], nt)) {
                for (size_t k = i + 1; k < seg_count; ++k) free(segs[k]);
                return nullptr;
            }
            cur = &nt->table;
        } else if (existing->kind == SC_TOML_TABLE && !existing->table.inline_closed) {
            free(segs[i]);
            cur = &existing->table;
        } else if (existing->kind == SC_TOML_ARRAY && existing->is_aot && existing->array.count > 0) {
            free(segs[i]);
            cur = &existing->array.items[existing->array.count - 1]->table;
        } else {
            toml_err(p, "table path segment '%s' conflicts with existing non-table key", segs[i]);
            for (size_t k = i; k < seg_count; ++k) free(segs[k]);
            return nullptr;
        }
    }

    char *last = segs[seg_count - 1];
    ScTomlValue *existing = toml_table_get_mut(cur, last);
    if (is_aot) {
        if (p->table_count >= SC_TOML_MAX_TABLES) {
            free(last);
            toml_err(p, "TOML table limit exceeded");
            return nullptr;
        }
        p->table_count++;
        ScTomlValue *elem = toml_new(SC_TOML_TABLE);
        elem->table.explicit_header = true;
        if (existing == nullptr) {
            ScTomlValue *arr = toml_new(SC_TOML_ARRAY);
            arr->is_aot = true;
            if (!toml_array_push(p, arr, elem) || !toml_table_put(p, cur, last, arr)) {
                return nullptr;
            }
            return &elem->table;
        }
        free(last);
        if (existing->kind != SC_TOML_ARRAY || !existing->is_aot) {
            sc_toml_free(elem);
            toml_err(p, "array-of-tables header conflicts with existing non-table-array key");
            return nullptr;
        }
        if (!toml_array_push(p, existing, elem)) return nullptr;
        return &elem->table;
    }

    if (existing == nullptr) {
        if (p->table_count >= SC_TOML_MAX_TABLES) {
            free(last);
            toml_err(p, "TOML table limit exceeded");
            return nullptr;
        }
        p->table_count++;
        ScTomlValue *nt = toml_new(SC_TOML_TABLE);
        nt->table.explicit_header = true;
        if (!toml_table_put(p, cur, last, nt)) return nullptr;
        return &nt->table;
    }
    if (existing->kind != SC_TOML_TABLE || existing->table.explicit_header || existing->table.inline_closed) {
        toml_err(p, "duplicate or conflicting table header '[%s]'", last);
        free(last);
        return nullptr;
    }
    free(last);
    existing->table.explicit_header = true;
    return &existing->table;
}

bool sc_toml_parse(const char *text, size_t len, ScTomlValue **out_root, char *err, size_t err_cap) {
    *out_root = nullptr;
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (text == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "null TOML input");
        return false;
    }
    if (len > SC_TOML_MAX_FILE_BYTES) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "TOML input exceeds max size (%zu bytes)", SC_TOML_MAX_FILE_BYTES);
        return false;
    }
    if (memchr(text, '\0', len) != nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "TOML input contains NUL byte");
        return false;
    }

    TomlParser p = {
        .src = text,
        .len = len,
        .pos = 0,
        .line = 1,
        .err = err,
        .err_cap = err_cap,
    };
    ScTomlValue *root = toml_new(SC_TOML_TABLE);
    ScTomlTable *cur = &root->table;

    for (;;) {
        skip_ws_comment_nl(&p);
        if (p.pos >= p.len) break;

        if (p.src[p.pos] == '[') {
            p.pos++;
            bool is_aot = (p.pos < p.len && p.src[p.pos] == '[');
            if (is_aot) p.pos++;
            cur = resolve_header(&p, &root->table, is_aot);
            if (cur == nullptr) {
                sc_toml_free(root);
                return false;
            }
            continue;
        }

        char *key = parse_key_segment(&p);
        if (key == nullptr) {
            sc_toml_free(root);
            return false;
        }
        skip_ws(&p);
        if (p.pos >= p.len || p.src[p.pos] != '=') {
            free(key);
            sc_toml_free(root);
            toml_err(&p, "expected '=' after key");
            return false;
        }
        p.pos++;
        ScTomlValue *val = parse_value(&p, 0);
        if (val == nullptr) {
            free(key);
            sc_toml_free(root);
            return false;
        }
        if (!toml_table_put(&p, cur, key, val) || !expect_eol_or_eof(&p)) {
            sc_toml_free(root);
            return false;
        }
    }

    *out_root = root;
    return true;
}

bool sc_toml_parse_file(const char *path, ScTomlValue **out_root, char *err, size_t err_cap) {
    *out_root = nullptr;
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot open '%s'", path);
        return false;
    }
    char *buf = malloc(SC_TOML_MAX_FILE_BYTES + 2);
    if (buf == nullptr) abort();
    size_t n = fread(buf, 1, SC_TOML_MAX_FILE_BYTES + 1, fp);
    bool io_err = ferror(fp) != 0;
    if (fclose(fp) != 0) io_err = true;
    if (io_err) {
        free(buf);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "I/O error reading '%s'", path);
        return false;
    }
    if (n > SC_TOML_MAX_FILE_BYTES) {
        free(buf);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "'%s' exceeds max manifest size (%zu bytes)", path, SC_TOML_MAX_FILE_BYTES);
        return false;
    }
    buf[n] = '\0';
    bool ok = sc_toml_parse(buf, n, out_root, err, err_cap);
    free(buf);
    return ok;
}

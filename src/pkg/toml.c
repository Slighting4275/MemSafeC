/*
 * The C API of toml.h over the Safe C23 parser in toml.sc. This file only sizes
 * the parser's buffers, copies its tree into ScTomlValue and words the errors.
 */

#include "pkg/toml.h"
#include "toml_sc.h" /* Generated from toml.sc by the bootstrap. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static_assert(TM_MAX_FILE_BYTES == SC_TOML_MAX_FILE_BYTES && TM_MAX_DEPTH == SC_TOML_MAX_DEPTH &&
              TM_MAX_KEYS == SC_TOML_MAX_KEYS && TM_MAX_STRING == SC_TOML_MAX_STRING &&
              TM_MAX_ARRAY_ELEMS == SC_TOML_MAX_ARRAY_ELEMS && TM_MAX_TABLES == SC_TOML_MAX_TABLES);
static_assert((int)TM_STRING == SC_TOML_STRING && (int)TM_BOOL == SC_TOML_BOOL && (int)TM_INT == SC_TOML_INT &&
              (int)TM_ARRAY == SC_TOML_ARRAY && (int)TM_TABLE == SC_TOML_TABLE);

static void *allocate(size_t count, size_t size) {
    void *p = calloc(count, size);
    if (p == nullptr) abort();
    return p;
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

static char *copy_span(const uint8_t *bytes, struct TmSpan span) {
    char *p = allocate(span.len + 1, 1);
    memcpy(p, bytes + span.at, span.len);
    return p;
}

/* Copies node n and all below it. The parser bounds the depth. */
static ScTomlValue *own(const struct TmNode *nodes, const uint8_t *bytes, size_t n) {
    const struct TmNode *node = &nodes[n];
    ScTomlValue *v = allocate(1, sizeof(*v));
    v->kind = (ScTomlKind)node->kind;
    v->is_aot = node->is_aot;
    size_t child = node->first;
    switch (v->kind) {
    case SC_TOML_STRING:
        v->str = copy_span(bytes, node->text);
        break;
    case SC_TOML_BOOL:
        v->boolean = node->boolean;
        break;
    case SC_TOML_INT:
        v->integer = node->integer;
        break;
    case SC_TOML_ARRAY:
        if (node->count == 0) break;
        v->array.items = allocate(node->count, sizeof(*v->array.items));
        v->array.count = v->array.cap = node->count;
        for (size_t i = 0; i < node->count; ++i, child = nodes[child].next) v->array.items[i] = own(nodes, bytes, child);
        break;
    case SC_TOML_TABLE:
        v->table.explicit_header = node->explicit_header;
        v->table.inline_closed = node->inline_closed;
        if (node->count == 0) break;
        v->table.entries = allocate(node->count, sizeof(*v->table.entries));
        v->table.count = v->table.cap = node->count;
        for (size_t i = 0; i < node->count; ++i, child = nodes[child].next) {
            v->table.entries[i] = (ScTomlEntry){ .key = copy_span(bytes, nodes[child].key), .val = own(nodes, bytes, child) };
        }
        break;
    }
    return v;
}

static const char *const messages[] = {
    [TM_NO_ROOM] = "TOML parser storage exhausted",
    [TM_BARE_CR] = "bare carriage return",
    [TM_NO_KEY] = "expected key",
    [TM_LONG_KEY] = "key exceeds max length",
    [TM_NO_EQUALS] = "expected '=' after key",
    [TM_NO_INLINE_EQUALS] = "expected '=' in inline table",
    [TM_NO_VALUE] = "expected value",
    [TM_BAD_VALUE] = "invalid value token",
    [TM_MULTILINE_STRING] = "multiline strings are not supported in strict TOML subset",
    [TM_MULTILINE_LITERAL] = "multiline literal strings are not supported in strict TOML subset",
    [TM_STRING_CONTROL] = "unterminated or invalid control character in string",
    [TM_LITERAL_CONTROL] = "invalid control character in literal string",
    [TM_OPEN_STRING] = "unterminated string literal",
    [TM_OPEN_LITERAL] = "unterminated literal string",
    [TM_OPEN_ESCAPE] = "unterminated escape sequence",
    [TM_SHORT_UNICODE] = "incomplete unicode escape",
    [TM_BAD_HEX] = "invalid hex digit in unicode escape",
    [TM_BAD_SCALAR] = "invalid unicode scalar value in string escape",
    [TM_LEADING_ZERO] = "leading zeroes are not permitted in TOML integers",
    [TM_INT_RANGE] = "integer literal out of int64_t range",
    [TM_NEGATIVE_RANGE] = "negative integer literal out of int64_t range",
    [TM_BAD_UNDERSCORE] = "invalid underscore in integer literal",
    [TM_TRAILING_UNDERSCORE] = "trailing underscore in integer literal",
    [TM_OPEN_ARRAY] = "unterminated array",
    [TM_BAD_ARRAY] = "expected ',' or ']' in array",
    [TM_BAD_INLINE_TABLE] = "expected ',' or '}' in inline table",
    [TM_TOO_MANY_TABLES] = "TOML table limit exceeded",
    [TM_ARRAY_HEADER_CONFLICT] = "array-of-tables header conflicts with existing non-table-array key",
    [TM_DEEP_HEADER] = "table header depth exceeded",
    [TM_OPEN_HEADER] = "expected ']' closing table header",
    [TM_OPEN_ARRAY_HEADER] = "expected ']]' closing array-of-tables header",
};

static void report(char *err, size_t cap, enum TmStatus status, const struct TmReport *r, const uint8_t *bytes) {
    if (err == nullptr || cap == 0) return;
    if (status == TM_INPUT_TOO_LONG) {
        snprintf(err, cap, "TOML input exceeds max size (%zu bytes)", SC_TOML_MAX_FILE_BYTES);
        return;
    }
    if (status == TM_NUL_BYTE) {
        snprintf(err, cap, "TOML input contains NUL byte");
        return;
    }
    int used = snprintf(err, cap, "line %zu: ", r->line);
    if (used < 0 || (size_t)used >= cap) return;
    err += used;
    cap -= (size_t)used;
    int length = (int)r->name.len; /* At most TM_MAX_STRING. */
    const char *name = (const char *)bytes + r->name.at;
    switch (status) {
    case TM_TRAILING_TOKEN:
        snprintf(err, cap, "unexpected trailing token '%c'", r->byte);
        break;
    case TM_BAD_KEY:
        snprintf(err, cap, "expected key near '%c'", r->byte);
        break;
    case TM_BAD_ESCAPE:
        snprintf(err, cap, "unknown escape sequence '\\%c'", r->byte);
        break;
    case TM_DUPLICATE_KEY:
        snprintf(err, cap, "duplicate key '%.*s'", length, name);
        break;
    case TM_PATH_CONFLICT:
        snprintf(err, cap, "table path segment '%.*s' conflicts with existing non-table key", length, name);
        break;
    case TM_HEADER_CONFLICT:
        snprintf(err, cap, "duplicate or conflicting table header '[%.*s]'", length, name);
        break;
    case TM_LONG_STRING:
        snprintf(err, cap, "string exceeds max length (%zu)", SC_TOML_MAX_STRING);
        break;
    case TM_LONG_ARRAY:
        snprintf(err, cap, "TOML array element limit exceeded (max %zu)", SC_TOML_MAX_ARRAY_ELEMS);
        break;
    case TM_TOO_DEEP:
        snprintf(err, cap, "TOML nesting depth exceeded (max %zu)", SC_TOML_MAX_DEPTH);
        break;
    case TM_TOO_MANY_KEYS:
        snprintf(err, cap, "TOML key limit exceeded (max %zu)", SC_TOML_MAX_KEYS);
        break;
    case TM_TOO_MANY_INLINE_TABLES:
        snprintf(err, cap, "TOML table limit exceeded (max %zu)", SC_TOML_MAX_TABLES);
        break;
    default:
        snprintf(err, cap, "%s", messages[status]);
        break;
    }
}

bool sc_toml_parse(const char *text, size_t len, ScTomlValue **out_root, char *err, size_t err_cap) {
    *out_root = nullptr;
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (text == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "null TOML input");
        return false;
    }
    /* What toml.sc asks for. It rejects longer input before using either. */
    size_t room = len < SC_TOML_MAX_FILE_BYTES ? len : SC_TOML_MAX_FILE_BYTES;
    size_t node_count = room / 2 + SC_TOML_MAX_DEPTH;
    struct TmNode *nodes = allocate(node_count, sizeof(*nodes));
    uint8_t *bytes = allocate(room + 1, 1);
    struct TmReport stop = {};
    enum TmStatus status = sc_toml_core_parse((sc_slice_c_uint8_t){ .ptr = (const uint8_t *)text, .len = len },
                                              (sc_slice_struct_TmNode){ .ptr = nodes, .len = node_count },
                                              (sc_slice_uint8_t){ .ptr = bytes, .len = room }, &stop);
    if (status == TM_OK) *out_root = own(nodes, bytes, 0);
    else report(err, err_cap, status, &stop, bytes);
    free(bytes);
    free(nodes);
    return status == TM_OK;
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

/*
 * The strict TOML subset of safec23.toml and safec23.lock in Safe C23: scanning,
 * escapes, integers, table paths, duplicate keys and resource limits. The
 * bootstrap emits this unit with `emit-c --lib`; toml.c adapts it to the C API
 * in toml.h.
 *
 * Nothing here allocates. A document becomes a tree of nodes in the caller's
 * array, linked by index, and its decoded keys and strings go to the caller's
 * bytes.
 */

#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>

/* Same values as the SC_TOML_MAX_ constants; toml.c checks that. */
enum TmLimit : uint32_t {
    TM_MAX_DEPTH = 16,
    TM_MAX_TABLES = 512,
    TM_MAX_ARRAY_ELEMS = 1024,
    TM_MAX_KEYS = 4096,
    TM_MAX_STRING = 4096,
    TM_MAX_FILE_BYTES = 1048576,
};

static constexpr uint64_t INT64_TOP = 0x7fffffffffffffffULL; /* The largest int64_t. */

enum TmStatus : uint8_t {
    TM_OK = 0,
    TM_NO_ROOM, /* The caller's nodes or bytes ran out. */
    TM_INPUT_TOO_LONG,
    TM_NUL_BYTE,
    TM_TRAILING_TOKEN, /* Reports the byte. */
    TM_BARE_CR,
    TM_NO_KEY,
    TM_BAD_KEY, /* Reports the byte. */
    TM_LONG_KEY,
    TM_NO_EQUALS,
    TM_NO_INLINE_EQUALS,
    TM_NO_VALUE,
    TM_BAD_VALUE,
    TM_MULTILINE_STRING,
    TM_MULTILINE_LITERAL,
    TM_LONG_STRING,
    TM_STRING_CONTROL,
    TM_LITERAL_CONTROL,
    TM_OPEN_STRING,
    TM_OPEN_LITERAL,
    TM_OPEN_ESCAPE,
    TM_BAD_ESCAPE, /* Reports the byte. */
    TM_SHORT_UNICODE,
    TM_BAD_HEX,
    TM_BAD_SCALAR,
    TM_LEADING_ZERO,
    TM_INT_RANGE,
    TM_NEGATIVE_RANGE,
    TM_BAD_UNDERSCORE,
    TM_TRAILING_UNDERSCORE,
    TM_OPEN_ARRAY,
    TM_BAD_ARRAY,
    TM_LONG_ARRAY,
    TM_BAD_INLINE_TABLE,
    TM_TOO_DEEP,
    TM_TOO_MANY_KEYS,
    TM_TOO_MANY_TABLES,
    TM_TOO_MANY_INLINE_TABLES,
    TM_DUPLICATE_KEY, /* Reports the name, as do the next two. */
    TM_PATH_CONFLICT,
    TM_HEADER_CONFLICT,
    TM_ARRAY_HEADER_CONFLICT,
    TM_DEEP_HEADER,
    TM_OPEN_HEADER,
    TM_OPEN_ARRAY_HEADER,
};

/* Same values as ScTomlKind; toml.c checks that. */
enum TmKind : uint8_t {
    TM_STRING = 0,
    TM_BOOL,
    TM_INT,
    TM_ARRAY,
    TM_TABLE,
};

/* A part of the decoded bytes. */
struct TmSpan {
    size_t at;
    size_t len;
};

/* Node 0 is the root table. It is nobody's child, so index 0 ends a list. */
struct TmNode {
    enum TmKind kind;
    bool boolean;
    bool is_aot;          /* An array made by [[...]] headers. */
    bool explicit_header; /* A table declared by its own header or {...}. */
    bool inline_closed;   /* A table written as {...}, which nothing extends. */
    int64_t integer;
    struct TmSpan key;  /* Set for the entries of a table. */
    struct TmSpan text; /* The value of a string. */
    size_t first;       /* The children of an array or table, in source order. */
    size_t last;
    size_t count;
    size_t next;
};

/* Where parsing stopped, and what the status is about. */
struct TmReport {
    size_t line;
    struct TmSpan name;
    uint8_t byte;
};

struct TmParser {
    const uint8_t[_Slice] text;
    struct TmNode[_Slice] nodes;
    uint8_t[_Slice] bytes;
    size_t at;
    size_t line;
    size_t node_count;
    size_t byte_count;
    size_t key_count;
    size_t table_count;
    struct TmSpan name;
    uint8_t byte;
};

static bool is_digit(uint8_t c) {
    return c >= '0' && c <= '9';
}

static bool is_bare_key_char(uint8_t c) {
    return is_digit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-';
}

static bool is_blank(uint8_t c) {
    return c == ' ' || c == '\t';
}

/* Bytes no string may contain, line ends included. */
static bool is_control(uint8_t c) {
    return (c < 0x20 && c != '\t') || c == 0x7f;
}

static bool same_bytes(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static bool starts_with(const uint8_t[_Slice] text, const uint8_t[_Slice] prefix) {
    return text.len >= prefix.len && same_bytes(text[..prefix.len], prefix);
}

/* Whether the next byte exists and is c. */
static bool next_is(const struct TmParser *p, uint8_t c) {
    return p->at < p->text.len && p->text[p->at] == c;
}

static bool take(struct TmParser *p, uint8_t c) {
    if (!next_is(p, c)) return false;
    ++p->at;
    return true;
}

static void skip_blanks(struct TmParser *p) {
    while (p->at < p->text.len && is_blank(p->text[p->at])) ++p->at;
}

/* Up to the line feed that ends the comment. */
static void skip_comment(struct TmParser *p) {
    if (!next_is(p, '#')) return;
    while (p->at < p->text.len && p->text[p->at] != '\n') ++p->at;
}

/* Blanks, comments and line ends. */
static void skip_lines(struct TmParser *p) {
    while (p->at < p->text.len) {
        uint8_t c = p->text[p->at];
        if (c == '#') {
            skip_comment(p);
            continue;
        }
        if (!is_blank(c) && c != '\r' && c != '\n') return;
        if (c == '\n') ++p->line;
        ++p->at;
    }
}

static enum TmStatus end_line(struct TmParser *p) {
    skip_blanks(p);
    skip_comment(p);
    if (p->at >= p->text.len) return TM_OK;
    bool carriage = take(p, '\r');
    if (carriage && p->at >= p->text.len) return TM_BARE_CR;
    if (take(p, '\n')) {
        ++p->line;
        return TM_OK;
    }
    if (carriage) return TM_BARE_CR;
    p->byte = p->text[p->at];
    return TM_TRAILING_TOKEN;
}

static enum TmStatus append(struct TmParser *p, struct TmSpan *out, uint8_t c) {
    if (out->len >= TM_MAX_STRING) return TM_LONG_STRING;
    if (p->byte_count >= p->bytes.len) return TM_NO_ROOM;
    p->bytes[p->byte_count] = c;
    ++p->byte_count;
    ++out->len;
    return TM_OK;
}

static enum TmStatus append_utf8(struct TmParser *p, struct TmSpan *out, uint32_t scalar) {
    if (scalar > 0x10ffffU || (scalar >= 0xd800U && scalar <= 0xdfffU)) return TM_BAD_SCALAR;
    if (scalar < 0x80U) return append(p, out, (uint8_t)scalar);
    uint32_t shift = scalar < 0x800U ? 6 : scalar < 0x10000U ? 12 : 18;
    uint32_t lead = shift == 6 ? 0xc0U : shift == 12 ? 0xe0U : 0xf0U;
    enum TmStatus status = append(p, out, (uint8_t)(lead | (scalar >> shift)));
    while (status == TM_OK && shift > 0) {
        shift -= 6;
        status = append(p, out, (uint8_t)(0x80U | ((scalar >> shift) & 0x3fU)));
    }
    return status;
}

/* The value of a hexadecimal digit, or 16. */
static uint32_t hex_value(uint8_t c) {
    if (is_digit(c)) return (uint32_t)(c - '0');
    if (c >= 'a' && c <= 'f') return (uint32_t)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (uint32_t)(c - 'A' + 10);
    return 16;
}

static enum TmStatus unicode_escape(struct TmParser *p, struct TmSpan *out, size_t digits) {
    if (p->text.len - p->at < digits) return TM_SHORT_UNICODE;
    uint32_t scalar = 0;
    for (size_t i = 0; i < digits; ++i) {
        uint32_t digit = hex_value(p->text[p->at]);
        if (digit > 15) return TM_BAD_HEX;
        scalar = (scalar << 4) | digit;
        ++p->at;
    }
    return append_utf8(p, out, scalar);
}

/* The part of an escape after its backslash. */
static enum TmStatus escape(struct TmParser *p, struct TmSpan *out) {
    if (p->at >= p->text.len) return TM_OPEN_ESCAPE;
    uint8_t c = p->text[p->at];
    ++p->at;
    switch (c) {
        case '"': return append(p, out, '"');
        case '\\': return append(p, out, '\\');
        case 'b': return append(p, out, '\b');
        case 'f': return append(p, out, '\f');
        case 'n': return append(p, out, '\n');
        case 'r': return append(p, out, '\r');
        case 't': return append(p, out, '\t');
        case 'u': return unicode_escape(p, out, 4);
        case 'U': return unicode_escape(p, out, 8);
        default: break;
    }
    p->byte = c;
    return TM_BAD_ESCAPE;
}

/* C callers see a string up to its first NUL, which only an escape can write,
 * so names are compared and reported the same way. */
static struct TmSpan before_nul(const struct TmParser *p, struct TmSpan s) {
    for (size_t i = 0; i < s.len; ++i) {
        if (p->bytes[s.at + i] == 0) return (struct TmSpan){ .at = s.at, .len = i };
    }
    return s;
}

/* "...", from its opening quote. */
static enum TmStatus basic_string(struct TmParser *p, struct TmSpan *out) {
    if (starts_with(p->text[p->at..], "\"\"\"")) return TM_MULTILINE_STRING;
    ++p->at;
    struct TmSpan s = { .at = p->byte_count, .len = 0 };
    while (p->at < p->text.len) {
        uint8_t c = p->text[p->at];
        ++p->at;
        if (c == '"') {
            *out = before_nul(p, s);
            return TM_OK;
        }
        if (is_control(c)) return TM_STRING_CONTROL;
        enum TmStatus status = c == '\\' ? escape(p, &s) : append(p, &s, c);
        if (status != TM_OK) return status;
    }
    return TM_OPEN_STRING;
}

/* Copies text[first..p->at], which is no longer than a string may be. */
static enum TmStatus copy_from(struct TmParser *p, size_t first, struct TmSpan *out) {
    struct TmSpan s = { .at = p->byte_count, .len = 0 };
    for (size_t i = first; i < p->at; ++i) {
        enum TmStatus status = append(p, &s, p->text[i]);
        if (status != TM_OK) return status;
    }
    *out = s;
    return TM_OK;
}

/* '...', from its opening quote. */
static enum TmStatus literal_string(struct TmParser *p, struct TmSpan *out) {
    if (starts_with(p->text[p->at..], "'''")) return TM_MULTILINE_LITERAL;
    ++p->at;
    size_t first = p->at;
    while (p->at < p->text.len) {
        uint8_t c = p->text[p->at];
        if (c == '\'') {
            enum TmStatus status = copy_from(p, first, out);
            ++p->at;
            return status;
        }
        if (is_control(c)) return TM_LITERAL_CONTROL;
        ++p->at;
    }
    return TM_OPEN_LITERAL;
}

/* One key, or one part of a dotted table name. */
static enum TmStatus parse_key(struct TmParser *p, struct TmSpan *out) {
    skip_blanks(p);
    if (p->at >= p->text.len) return TM_NO_KEY;
    if (next_is(p, '"')) return basic_string(p, out);
    if (next_is(p, '\'')) return literal_string(p, out);
    size_t first = p->at;
    while (p->at < p->text.len && is_bare_key_char(p->text[p->at])) ++p->at;
    if (p->at == first) {
        p->byte = p->text[first];
        return TM_BAD_KEY;
    }
    if (p->at - first > TM_MAX_STRING) return TM_LONG_KEY;
    return copy_from(p, first, out);
}

static enum TmStatus add_node(struct TmParser *p, enum TmKind kind, size_t *out) {
    size_t n = p->node_count;
    if (n >= p->nodes.len) return TM_NO_ROOM;
    p->nodes[n] = (struct TmNode){ .kind = kind };
    ++p->node_count;
    *out = n;
    return TM_OK;
}

static void add_child(struct TmParser *p, size_t parent, size_t child) {
    size_t last = p->nodes[parent].last;
    if (last == 0) p->nodes[parent].first = child;
    else p->nodes[last].next = child;
    p->nodes[parent].last = child;
    ++p->nodes[parent].count;
}

static bool same_name(const struct TmParser *p, struct TmSpan a, struct TmSpan b) {
    return same_bytes(p->bytes[a.at..a.at + a.len], p->bytes[b.at..b.at + b.len]);
}

/* The entry of a table with this key, or 0. */
static size_t find(const struct TmParser *p, size_t table, struct TmSpan key) {
    size_t n = p->nodes[table].first;
    while (n != 0 && !same_name(p, p->nodes[n].key, key)) n = p->nodes[n].next;
    return n;
}

static enum TmStatus put(struct TmParser *p, size_t table, struct TmSpan key, size_t value) {
    if (find(p, table, key) != 0) {
        p->name = key;
        return TM_DUPLICATE_KEY;
    }
    if (p->key_count >= TM_MAX_KEYS) return TM_TOO_MANY_KEYS;
    ++p->key_count;
    p->nodes[value].key = key;
    add_child(p, table, value);
    return TM_OK;
}

static enum TmStatus parse_value(struct TmParser *p, size_t depth, size_t *out);

static enum TmStatus parse_array(struct TmParser *p, size_t depth, size_t *out) {
    if (depth >= TM_MAX_DEPTH) return TM_TOO_DEEP;
    ++p->at;
    size_t array = 0;
    enum TmStatus status = add_node(p, TM_ARRAY, &array);
    if (status != TM_OK) return status;
    *out = array;
    for (;;) {
        skip_lines(p);
        if (p->at >= p->text.len) return TM_OPEN_ARRAY;
        if (take(p, ']')) return TM_OK;
        size_t item = 0;
        status = parse_value(p, depth + 1, &item);
        if (status != TM_OK) return status;
        if (p->nodes[array].count >= TM_MAX_ARRAY_ELEMS) return TM_LONG_ARRAY;
        add_child(p, array, item);
        skip_lines(p);
        if (take(p, ',')) continue;
        return take(p, ']') ? TM_OK : TM_BAD_ARRAY;
    }
}

static enum TmStatus parse_inline_table(struct TmParser *p, size_t depth, size_t *out) {
    if (depth >= TM_MAX_DEPTH) return TM_TOO_DEEP;
    if (p->table_count >= TM_MAX_TABLES) return TM_TOO_MANY_INLINE_TABLES;
    ++p->table_count;
    ++p->at;
    size_t table = 0;
    enum TmStatus status = add_node(p, TM_TABLE, &table);
    if (status != TM_OK) return status;
    p->nodes[table].explicit_header = true;
    p->nodes[table].inline_closed = true;
    *out = table;
    skip_blanks(p);
    if (take(p, '}')) return TM_OK;
    do {
        struct TmSpan key = {};
        status = parse_key(p, &key);
        if (status != TM_OK) return status;
        skip_blanks(p);
        if (!take(p, '=')) return TM_NO_INLINE_EQUALS;
        size_t value = 0;
        status = parse_value(p, depth + 1, &value);
        if (status != TM_OK) return status;
        status = put(p, table, key, value);
        if (status != TM_OK) return status;
        skip_blanks(p);
    } while (take(p, ','));
    return take(p, '}') ? TM_OK : TM_BAD_INLINE_TABLE;
}

/* Whether the text goes on with this whole word, which is then skipped. */
static bool take_word(struct TmParser *p, const uint8_t[_Slice] word) {
    const uint8_t[_Slice] rest = p->text[p->at..];
    if (!starts_with(rest, word)) return false;
    if (rest.len > word.len && is_bare_key_char(rest[word.len])) return false;
    p->at += word.len;
    return true;
}

static enum TmStatus parse_int(struct TmParser *p, int64_t *out) {
    bool negative = next_is(p, '-');
    if (negative || next_is(p, '+')) ++p->at;
    size_t first = p->at;
    if (first >= p->text.len || !is_digit(p->text[first])) return TM_BAD_VALUE;
    uint64_t magnitude = 0;
    size_t digits = 0;
    bool underscore = false; /* Whether the last byte was one. */
    while (p->at < p->text.len) {
        uint8_t c = p->text[p->at];
        if (is_digit(c)) {
            if (digits == 1 && p->text[first] == '0') return TM_LEADING_ZERO;
            uint64_t scaled = 0;
            if (ckd_mul(&scaled, magnitude, 10ULL) || ckd_add(&magnitude, scaled, (uint64_t)(c - '0'))) return TM_INT_RANGE;
            ++digits;
            underscore = false;
        } else if (c == '_') {
            if (underscore) return TM_BAD_UNDERSCORE;
            underscore = true;
        } else {
            break;
        }
        ++p->at;
    }
    if (underscore) return TM_TRAILING_UNDERSCORE;
    if (magnitude <= INT64_TOP) {
        *out = negative ? -(int64_t)magnitude : (int64_t)magnitude;
        return TM_OK;
    }
    if (!negative) return TM_INT_RANGE;
    if (magnitude - 1 > INT64_TOP) return TM_NEGATIVE_RANGE;
    *out = -(int64_t)INT64_TOP - 1;
    return TM_OK;
}

static enum TmStatus parse_value(struct TmParser *p, size_t depth, size_t *out) {
    skip_blanks(p);
    if (p->at >= p->text.len) return TM_NO_VALUE;
    if (next_is(p, '[')) return parse_array(p, depth, out);
    if (next_is(p, '{')) return parse_inline_table(p, depth, out);
    struct TmNode value = {};
    enum TmStatus status = TM_OK;
    if (next_is(p, '"')) {
        status = basic_string(p, &value.text);
    } else if (next_is(p, '\'')) {
        status = literal_string(p, &value.text);
    } else if (take_word(p, "true")) {
        value.kind = TM_BOOL;
        value.boolean = true;
    } else if (take_word(p, "false")) {
        value.kind = TM_BOOL;
    } else {
        value.kind = TM_INT;
        status = parse_int(p, &value.integer);
    }
    if (status != TM_OK) return status;
    size_t node = 0;
    status = add_node(p, value.kind, &node);
    if (status != TM_OK) return status;
    p->nodes[node] = value;
    *out = node;
    return TM_OK;
}

/* A new table, counted against the limit. */
static enum TmStatus add_table(struct TmParser *p, size_t *out) {
    if (p->table_count >= TM_MAX_TABLES) return TM_TOO_MANY_TABLES;
    ++p->table_count;
    return add_node(p, TM_TABLE, out);
}

/* Enters `name` below the table *at on the way to a header's last part, making
 * it if needed. An array of tables stands for its latest element. */
static enum TmStatus descend(struct TmParser *p, struct TmSpan name, size_t *at) {
    size_t found = find(p, *at, name);
    if (found == 0) {
        enum TmStatus status = add_table(p, &found);
        if (status == TM_OK) status = put(p, *at, name, found);
        if (status != TM_OK) return status;
    } else if (p->nodes[found].is_aot) {
        found = p->nodes[found].last;
    } else if (p->nodes[found].kind != TM_TABLE || p->nodes[found].inline_closed) {
        p->name = name;
        return TM_PATH_CONFLICT;
    }
    *at = found;
    return TM_OK;
}

/* [[...]] adds an element to the array `name` of the table *at. */
static enum TmStatus open_element(struct TmParser *p, struct TmSpan name, size_t *at) {
    size_t element = 0;
    enum TmStatus status = add_table(p, &element);
    if (status != TM_OK) return status;
    size_t array = find(p, *at, name);
    if (array == 0) {
        status = add_node(p, TM_ARRAY, &array);
        if (status != TM_OK) return status;
        p->nodes[array].is_aot = true;
        status = put(p, *at, name, array);
        if (status != TM_OK) return status;
    } else if (!p->nodes[array].is_aot) {
        return TM_ARRAY_HEADER_CONFLICT;
    }
    if (p->nodes[array].count >= TM_MAX_ARRAY_ELEMS) return TM_LONG_ARRAY;
    p->nodes[element].explicit_header = true;
    add_child(p, array, element);
    *at = element;
    return TM_OK;
}

/* [...] declares the table `name` of the table *at. A longer header may have
 * made it already, but no table is declared twice. */
static enum TmStatus open_table(struct TmParser *p, struct TmSpan name, size_t *at) {
    size_t table = find(p, *at, name);
    if (table == 0) {
        enum TmStatus status = add_table(p, &table);
        if (status == TM_OK) status = put(p, *at, name, table);
        if (status != TM_OK) return status;
    } else if (p->nodes[table].kind != TM_TABLE || p->nodes[table].explicit_header) {
        p->name = name;
        return TM_HEADER_CONFLICT;
    }
    p->nodes[table].explicit_header = true;
    *at = table;
    return TM_OK;
}

/* A header from after its first '['. *out is the table that following keys enter. */
static enum TmStatus parse_header(struct TmParser *p, size_t *out) {
    bool is_aot = take(p, '[');
    struct TmSpan parts[TM_MAX_DEPTH] = {};
    size_t count = 0;
    do {
        if (count >= TM_MAX_DEPTH) return TM_DEEP_HEADER;
        enum TmStatus status = parse_key(p, &parts[count]);
        if (status != TM_OK) return status;
        ++count;
        skip_blanks(p);
    } while (take(p, '.'));
    if (is_aot && !starts_with(p->text[p->at..], "]]")) return TM_OPEN_ARRAY_HEADER;
    if (!next_is(p, ']')) return TM_OPEN_HEADER;
    p->at += is_aot ? 2 : 1;
    enum TmStatus status = end_line(p);
    if (status != TM_OK) return status;

    size_t table = 0;
    for (size_t i = 0; i + 1 < count; ++i) {
        status = descend(p, parts[i], &table);
        if (status != TM_OK) return status;
    }
    status = is_aot ? open_element(p, parts[count - 1], &table) : open_table(p, parts[count - 1], &table);
    *out = table;
    return status;
}

static enum TmStatus parse_document(struct TmParser *p) {
    size_t table = 0;
    enum TmStatus status = add_node(p, TM_TABLE, &table);
    if (status != TM_OK) return status;
    for (;;) {
        skip_lines(p);
        if (p->at >= p->text.len) return TM_OK;
        if (take(p, '[')) {
            status = parse_header(p, &table);
            if (status != TM_OK) return status;
            continue;
        }
        struct TmSpan key = {};
        status = parse_key(p, &key);
        if (status != TM_OK) return status;
        skip_blanks(p);
        if (!take(p, '=')) return TM_NO_EQUALS;
        size_t value = 0;
        status = parse_value(p, 0, &value);
        if (status != TM_OK) return status;
        status = put(p, table, key, value);
        if (status != TM_OK) return status;
        status = end_line(p);
        if (status != TM_OK) return status;
    }
}

/* Parses a whole document. text.len bytes and text.len / 2 + TM_MAX_DEPTH nodes
 * are always enough: a decoded string is never longer than its source, and each
 * node but the root and the open arrays takes two bytes of text. For any status
 * but TM_OK the nodes are incomplete and *report says where parsing stopped. */
enum TmStatus sc_toml_core_parse(const uint8_t[_Slice] text, struct TmNode[_Slice] nodes, uint8_t[_Slice] bytes,
                                 struct TmReport *report) {
    *report = (struct TmReport){ .line = 1 };
    if (text.len > TM_MAX_FILE_BYTES) return TM_INPUT_TOO_LONG;
    for (size_t i = 0; i < text.len; ++i) {
        if (text[i] == 0) return TM_NUL_BYTE;
    }
    struct TmParser p = { .text = text, .nodes = nodes, .bytes = bytes, .line = 1 };
    enum TmStatus status = parse_document(&p);
    *report = (struct TmReport){ .line = p.line, .name = p.name, .byte = p.byte };
    return status;
}

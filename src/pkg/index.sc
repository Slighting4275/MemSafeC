/*
 * The sparse registry index in Safe C23: the strict JSON subset of config.json
 * and the package files, their fields, the lines of a package file, and the URLs,
 * paths and ETags of the index. The bootstrap emits this unit with
 * `emit-c --lib`; index.c adapts it to the C API in index.h.
 *
 * Nothing here allocates. A JSON text becomes a tree of nodes in the caller's
 * array, linked by index, and its decoded strings go to the caller's bytes.
 * Package names and SemVer have their rules elsewhere, so index.c checks those.
 */

#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>

/* selfhost_wf_test checks both sides of each. */
enum IxLimit : uint32_t {
    IX_MAX_DEPTH = 16,
    IX_MAX_VERSION = 128,
    IX_MAX_ENTRIES = 8192, /* Of an array, an object and a package. */
    IX_MAX_LINES = 16384,
    IX_MAX_STRING = 65536,
    IX_MAX_LINE_BYTES = 131072,
    IX_MAX_BYTES = 4194304,
};

enum IxStatus : uint8_t {
    IX_OK = 0,
    IX_NO_ROOM, /* The caller's nodes or bytes ran out. */
    /* JSON. */
    IX_INPUT_TOO_LONG,
    IX_NUL_BYTE,
    IX_NO_VALUE,
    IX_BAD_TOKEN,
    IX_TRAILING_TEXT,
    IX_TOO_DEEP,
    IX_NO_QUOTE,
    IX_STRING_CONTROL,
    IX_LONG_STRING,
    IX_OPEN_STRING,
    IX_OPEN_ESCAPE,
    IX_BAD_ESCAPE,
    IX_BAD_HEX,
    IX_LONE_SURROGATE,
    IX_BAD_SURROGATE,
    IX_BAD_CODEPOINT, /* Also one that does not fit in the string. */
    IX_BAD_NUMBER,
    IX_LEADING_ZERO,
    IX_INT_RANGE,
    IX_NEGATIVE_RANGE,
    IX_FRACTION,
    IX_LONG_ARRAY,
    IX_BAD_ARRAY,
    IX_LONG_OBJECT,
    IX_DUPLICATE_KEY,
    IX_NO_COLON,
    IX_BAD_OBJECT,
    /* config.json. */
    IX_CONFIG_NOT_OBJECT,
    IX_BAD_TEMPLATE,
    IX_FILE_TEMPLATE,
    IX_TEMPLATE_NOT_HTTPS,
    IX_BAD_API,
    IX_BAD_INDEX_VERSION,
    /* The lines of a package file. */
    IX_NO_MORE_LINES,
    IX_LONG_LINE,
    IX_TOO_MANY_LINES,
    /* An entry. */
    IX_ENTRY_NOT_OBJECT,
    IX_WRONG_NAME,
    IX_BAD_VERSION,
    IX_BAD_CHECKSUM,
    IX_BAD_TREE_CHECKSUM,
    IX_NO_TIER,
    IX_BAD_TIER,
    IX_BAD_MIN_COMPILER,
    IX_BAD_YANKED,
    IX_BAD_DEPS,
    IX_DEP_NOT_OBJECT,
    IX_BAD_DEP,
    IX_BAD_DEP_KIND,
    IX_DEP_REGISTRY,
    /* URLs. */
    IX_EMPTY_URL,
    IX_HTTP_URL,
    IX_FILE_URL,
    IX_UNKNOWN_SCHEME,
    IX_NO_HOST,
    IX_BAD_URL,
    IX_URL_NOT_HTTPS,
};

enum IxKind : uint8_t {
    IX_NULL = 0,
    IX_BOOL,
    IX_INT,
    IX_STRING,
    IX_ARRAY,
    IX_OBJECT,
};

/* Same values as ScPkgSafety; index.c checks that. */
enum IxTier : uint8_t {
    IX_PURE = 0,
    IX_FILC_C,
};

/* A part of the text or of the decoded bytes. */
struct IxSpan {
    size_t at;
    size_t len;
};

/* Node 0 is the whole value. It is nobody's child, so index 0 ends a list. */
struct IxNode {
    enum IxKind kind;
    bool boolean;
    int64_t integer;
    struct IxSpan key;  /* Set for the members of an object. */
    struct IxSpan text; /* The value of a string. */
    size_t first;       /* The children of an array or object, in source order. */
    size_t count;
    size_t next;
};

/* The fields of an entry, as spans of the decoded bytes. */
struct IxEntry {
    struct IxSpan version;       /* Empty until found valid but for SemVer. */
    struct IxSpan checksum;
    struct IxSpan tree_checksum; /* Empty if omitted or null. */
    struct IxSpan min_compiler;  /* Meaningful if has_min_compiler. */
    struct IxSpan tier_name;
    enum IxTier tier;
    bool has_min_compiler;
    bool yanked;
    size_t first_dep; /* For sc_index_core_dep. */
    size_t dep_count;
};

struct IxDep {
    struct IxSpan name;
    struct IxSpan requirement;
    struct IxSpan kind; /* Meaningful if has_kind. */
    bool has_kind;
};

/* A place between the lines of a package file. Starts as {}. */
struct IxLines {
    size_t at;
    size_t count; /* Of the lines before it that are not blank. */
};

struct IxParser {
    const uint8_t[_Slice] text;
    struct IxNode[_Slice] nodes;
    uint8_t[_Slice] bytes;
    size_t at;
    size_t node_count;
    size_t byte_count;
};

/* Bytes written so far to the start of `out`. */
struct IxWriter {
    uint8_t[_Slice] out;
    size_t len;
};

static bool is_digit(uint8_t c) {
    return c >= '0' && c <= '9';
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

static bool contains(const uint8_t[_Slice] text, const uint8_t[_Slice] part) {
    for (size_t i = 0; i < text.len; ++i) {
        if (starts_with(text[i..], part)) return true;
    }
    return false;
}

/* The length of text without the bytes `c` at its end. */
static size_t length_without(const uint8_t[_Slice] text, uint8_t c) {
    size_t n = text.len;
    while (n > 0 && text[n - 1] == c) --n;
    return n;
}

/* ==== JSON ==== */

/* Whether the next byte exists and is c. */
static bool next_is(const struct IxParser *p, uint8_t c) {
    return p->at < p->text.len && p->text[p->at] == c;
}

static bool take(struct IxParser *p, uint8_t c) {
    if (!next_is(p, c)) return false;
    ++p->at;
    return true;
}

static bool take_word(struct IxParser *p, const uint8_t[_Slice] word) {
    if (!starts_with(p->text[p->at..], word)) return false;
    p->at += word.len;
    return true;
}

static void skip_space(struct IxParser *p) {
    while (next_is(p, ' ') || next_is(p, '\t') || next_is(p, '\n') || next_is(p, '\r')) ++p->at;
}

static enum IxStatus append(struct IxParser *p, struct IxSpan *out, uint8_t c) {
    if (out->len >= IX_MAX_STRING) return IX_LONG_STRING;
    if (p->byte_count >= p->bytes.len) return IX_NO_ROOM;
    p->bytes[p->byte_count] = c;
    ++p->byte_count;
    ++out->len;
    return IX_OK;
}

static enum IxStatus append_utf8(struct IxParser *p, struct IxSpan *out, uint32_t scalar) {
    /* JSON allows \u0000, but C callers would see the string end there. */
    if (scalar == 0 || (scalar >= 0xd800U && scalar <= 0xdfffU)) return IX_BAD_CODEPOINT;
    uint32_t shift = scalar < 0x80U ? 0 : scalar < 0x800U ? 6 : scalar < 0x10000U ? 12 : 18;
    if (out->len + shift / 6 >= IX_MAX_STRING) return IX_BAD_CODEPOINT;
    if (shift == 0) return append(p, out, (uint8_t)scalar);
    uint32_t lead = shift == 6 ? 0xc0U : shift == 12 ? 0xe0U : 0xf0U;
    enum IxStatus status = append(p, out, (uint8_t)(lead | (scalar >> shift)));
    while (status == IX_OK && shift > 0) {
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

/* Four hexadecimal digits. A bad one is skipped too, for the reported offset. */
static bool take_hex4(struct IxParser *p, uint32_t *out) {
    if (p->text.len - p->at < 4) return false;
    uint32_t value = 0;
    for (size_t i = 0; i < 4; ++i) {
        uint32_t digit = hex_value(p->text[p->at]);
        ++p->at;
        if (digit > 15) return false;
        value = (value << 4) | digit;
    }
    *out = value;
    return true;
}

/* The part of a \u escape after the 'u', and the second half of a pair. */
static enum IxStatus unicode_escape(struct IxParser *p, struct IxSpan *out) {
    uint32_t scalar = 0;
    if (!take_hex4(p, &scalar)) return IX_BAD_HEX;
    if (scalar >= 0xd800U && scalar <= 0xdbffU) {
        if (!take_word(p, "\\u")) return IX_LONE_SURROGATE;
        uint32_t low = 0;
        if (!take_hex4(p, &low) || low < 0xdc00U || low > 0xdfffU) return IX_BAD_SURROGATE;
        scalar = 0x10000U + (((scalar - 0xd800U) << 10) | (low - 0xdc00U));
    }
    return append_utf8(p, out, scalar);
}

/* The part of an escape after its backslash. */
static enum IxStatus escape(struct IxParser *p, struct IxSpan *out) {
    if (p->at >= p->text.len) return IX_OPEN_ESCAPE;
    uint8_t c = p->text[p->at];
    ++p->at;
    switch (c) {
        case '"': return append(p, out, '"');
        case '\\': return append(p, out, '\\');
        case '/': return append(p, out, '/');
        case 'b': return append(p, out, '\b');
        case 'f': return append(p, out, '\f');
        case 'n': return append(p, out, '\n');
        case 'r': return append(p, out, '\r');
        case 't': return append(p, out, '\t');
        case 'u': return unicode_escape(p, out);
        default: return IX_BAD_ESCAPE;
    }
}

static enum IxStatus parse_string(struct IxParser *p, struct IxSpan *out) {
    if (!take(p, '"')) return IX_NO_QUOTE;
    struct IxSpan s = { .at = p->byte_count, .len = 0 };
    while (p->at < p->text.len) {
        uint8_t c = p->text[p->at];
        ++p->at;
        if (c == '"') {
            *out = s;
            return IX_OK;
        }
        if (c < 0x20) return IX_STRING_CONTROL;
        enum IxStatus status = c == '\\' ? escape(p, &s) : append(p, &s, c);
        if (status != IX_OK) return status;
    }
    return IX_OPEN_STRING;
}

static enum IxStatus parse_int(struct IxParser *p, int64_t *out) {
    bool negative = take(p, '-');
    if (p->at >= p->text.len || !is_digit(p->text[p->at])) return IX_BAD_NUMBER;
    if (p->text[p->at] == '0' && p->text.len - p->at > 1 && is_digit(p->text[p->at + 1])) return IX_LEADING_ZERO;
    uint64_t magnitude = 0;
    while (p->at < p->text.len && is_digit(p->text[p->at])) {
        uint64_t scaled = 0;
        uint64_t digit = (uint64_t)(p->text[p->at] - '0');
        if (ckd_mul(&scaled, magnitude, 10ULL) || ckd_add(&magnitude, scaled, digit)) return IX_INT_RANGE;
        ++p->at;
    }
    if (next_is(p, '.') || next_is(p, 'e') || next_is(p, 'E')) return IX_FRACTION;
    if (magnitude <= INT64_MAX) {
        *out = negative ? -(int64_t)magnitude : (int64_t)magnitude;
        return IX_OK;
    }
    if (!negative) return IX_INT_RANGE;
    if (magnitude - 1 > INT64_MAX) return IX_NEGATIVE_RANGE;
    *out = INT64_MIN;
    return IX_OK;
}

static enum IxStatus add_node(struct IxParser *p, struct IxNode node, size_t *out) {
    size_t n = p->node_count;
    if (n >= p->nodes.len) return IX_NO_ROOM;
    p->nodes[n] = node;
    ++p->node_count;
    *out = n;
    return IX_OK;
}

/* Adds a child after *last, the latest one, or 0 if it is the first. */
static void add_child(struct IxParser *p, size_t parent, size_t child, size_t *last) {
    if (*last == 0) p->nodes[parent].first = child;
    else p->nodes[*last].next = child;
    ++p->nodes[parent].count;
    *last = child;
}

/* The member of an object with this key, or 0. */
static size_t find(const struct IxNode[_Slice] nodes, const uint8_t[_Slice] bytes, size_t object,
                   const uint8_t[_Slice] key) {
    size_t n = nodes[object].first;
    while (n != 0) {
        struct IxSpan k = nodes[n].key;
        if (same_bytes(bytes[k.at..k.at + k.len], key)) return n;
        n = nodes[n].next;
    }
    return 0;
}

static enum IxStatus parse_value(struct IxParser *p, size_t depth, size_t *out);

static enum IxStatus parse_array(struct IxParser *p, size_t depth, size_t *out) {
    ++p->at;
    size_t array = 0;
    enum IxStatus status = add_node(p, (struct IxNode){ .kind = IX_ARRAY }, &array);
    if (status != IX_OK) return status;
    *out = array;
    skip_space(p);
    if (take(p, ']')) return IX_OK;
    size_t last = 0;
    do {
        if (p->nodes[array].count >= IX_MAX_ENTRIES) return IX_LONG_ARRAY;
        size_t item = 0;
        status = parse_value(p, depth, &item);
        if (status != IX_OK) return status;
        add_child(p, array, item, &last);
        skip_space(p);
    } while (take(p, ','));
    return take(p, ']') ? IX_OK : IX_BAD_ARRAY;
}

static enum IxStatus parse_object(struct IxParser *p, size_t depth, size_t *out) {
    ++p->at;
    size_t object = 0;
    enum IxStatus status = add_node(p, (struct IxNode){ .kind = IX_OBJECT }, &object);
    if (status != IX_OK) return status;
    *out = object;
    skip_space(p);
    if (take(p, '}')) return IX_OK;
    size_t last = 0;
    do {
        if (p->nodes[object].count >= IX_MAX_ENTRIES) return IX_LONG_OBJECT;
        skip_space(p);
        struct IxSpan key = {};
        status = parse_string(p, &key);
        if (status != IX_OK) return status;
        if (find(p->nodes, p->bytes, object, p->bytes[key.at..key.at + key.len]) != 0) return IX_DUPLICATE_KEY;
        skip_space(p);
        if (!take(p, ':')) return IX_NO_COLON;
        size_t value = 0;
        status = parse_value(p, depth, &value);
        if (status != IX_OK) return status;
        p->nodes[value].key = key;
        add_child(p, object, value, &last);
        skip_space(p);
    } while (take(p, ','));
    return take(p, '}') ? IX_OK : IX_BAD_OBJECT;
}

/* A value inside `depth` arrays and objects. */
static enum IxStatus parse_value(struct IxParser *p, size_t depth, size_t *out) {
    skip_space(p);
    if (p->at >= p->text.len) return IX_NO_VALUE;
    uint8_t c = p->text[p->at];
    if (c == '{' || c == '[') {
        if (depth >= IX_MAX_DEPTH) return IX_TOO_DEEP;
        return c == '{' ? parse_object(p, depth + 1, out) : parse_array(p, depth + 1, out);
    }
    struct IxNode value = {};
    enum IxStatus status = IX_OK;
    if (c == '"') {
        value.kind = IX_STRING;
        status = parse_string(p, &value.text);
    } else if (take_word(p, "true")) {
        value.kind = IX_BOOL;
        value.boolean = true;
    } else if (take_word(p, "false")) {
        value.kind = IX_BOOL;
    } else if (take_word(p, "null")) {
        value.kind = IX_NULL;
    } else if (c == '-' || is_digit(c)) {
        value.kind = IX_INT;
        status = parse_int(p, &value.integer);
    } else {
        status = IX_BAD_TOKEN;
    }
    return status == IX_OK ? add_node(p, value, out) : status;
}

/* How many nodes are enough to parse text. Every value but the first follows a
 * '[', '{' or ','. Each also takes two bytes of text, but for the first and the
 * open arrays and objects. */
size_t sc_index_core_nodes(const uint8_t[_Slice] text) {
    size_t most = text.len / 2 + IX_MAX_DEPTH;
    size_t count = 1;
    for (size_t i = 0; i < text.len && count < most; ++i) {
        if (text[i] == '[' || text[i] == '{' || text[i] == ',') ++count;
    }
    return count;
}

/* Parses a whole JSON text. sc_index_core_nodes(text) nodes and text.len bytes
 * are always enough: a decoded string is never longer than its source. For any
 * status but IX_OK the nodes are incomplete and parsing stopped at *offset. */
enum IxStatus sc_index_core_parse(const uint8_t[_Slice] text, struct IxNode[_Slice] nodes, uint8_t[_Slice] bytes,
                                  size_t *offset) {
    *offset = 0;
    if (text.len > IX_MAX_BYTES) return IX_INPUT_TOO_LONG;
    for (size_t i = 0; i < text.len; ++i) {
        if (text[i] == 0) return IX_NUL_BYTE;
    }
    struct IxParser p = { .text = text, .nodes = nodes, .bytes = bytes };
    size_t root = 0;
    enum IxStatus status = parse_value(&p, 0, &root);
    if (status == IX_OK) {
        skip_space(&p);
        if (p.at != text.len) status = IX_TRAILING_TEXT;
    }
    *offset = p.at;
    return status;
}

/* ==== URLs, paths and ETags ==== */

/* Printable ASCII but for the space. */
static bool is_url_byte(uint8_t c) {
    return c > 0x20 && c < 0x7f;
}

/* Whether text may stand in a URL or path as one segment. */
bool sc_index_core_is_url_token(const uint8_t[_Slice] text) {
    for (size_t i = 0; i < text.len; ++i) {
        uint8_t c = text[i];
        if (!is_url_byte(c) || c == '/' || c == '\\' || c == '%' || c == '?' || c == '#') return false;
        if (starts_with(text[i..], "..")) return false;
    }
    return text.len > 0;
}

/* Whether text may be a version, but for the rules of SemVer. */
bool sc_index_core_is_version(const uint8_t[_Slice] text) {
    return text.len <= IX_MAX_VERSION && sc_index_core_is_url_token(text);
}

/* Whether text has only bytes a download URL may have, and no ".." segment. */
static bool is_download_url(const uint8_t[_Slice] text) {
    for (size_t i = 0; i < text.len; ++i) {
        if (!is_url_byte(text[i]) || text[i] == '\\') return false;
        const uint8_t[_Slice] rest = text[i..];
        if (starts_with(rest, "/..") && (rest.len == 3 || rest[3] == '/')) return false;
    }
    return text.len > 0;
}

/* Finds the part of an index URL that names the index: no "sparse+" before it and
 * no '/' after it. */
enum IxStatus sc_index_core_base_url(const uint8_t[_Slice] url, bool allow_files, struct IxSpan *out) {
    if (url.len == 0) return IX_EMPTY_URL;
    size_t at = starts_with(url, "sparse+") ? 7 : 0;
    const uint8_t[_Slice] base = url[at..];
    size_t scheme = 0;
    if (starts_with(base, "https://") && base.len > 8) {
        scheme = 8;
    } else if (starts_with(base, "http://")) {
        return IX_HTTP_URL;
    } else if (starts_with(base, "file://") && base.len > 7) {
        if (!allow_files) return IX_FILE_URL;
        scheme = 7;
    } else {
        return IX_UNKNOWN_SCHEME;
    }
    size_t len = length_without(base, '/');
    if (len <= scheme) return IX_NO_HOST;
    *out = (struct IxSpan){ .at = at, .len = len };
    return IX_OK;
}

static bool put(struct IxWriter *w, const uint8_t[_Slice] text) {
    if (text.len > w->out.len - w->len) return false;
    for (size_t i = 0; i < text.len; ++i) w->out[w->len + i] = text[i];
    w->len += text.len;
    return true;
}

/* Writes the path of a package file below the index, and its length to *len: 1/a,
 * 2/ab, 3/a/abc or ab/cd/abcd. The name must be a valid one. */
enum IxStatus sc_index_core_bucket_path(const uint8_t[_Slice] name, uint8_t[_Slice] out, size_t *len) {
    struct IxWriter w = { .out = out };
    bool fits = false;
    switch (name.len) {
        case 1: fits = put(&w, "1/"); break;
        case 2: fits = put(&w, "2/"); break;
        case 3: fits = put(&w, "3/") && put(&w, name[..1]) && put(&w, "/"); break;
        default: fits = put(&w, name[..2]) && put(&w, "/") && put(&w, name[2..4]) && put(&w, "/"); break;
    }
    fits = fits && put(&w, name);
    *len = w.len;
    return fits ? IX_OK : IX_NO_ROOM;
}

/* Copies the template, with the name for each {crate} and the version for each
 * {version}. */
static bool fill_template(struct IxWriter *w, const uint8_t[_Slice] template, const uint8_t[_Slice] name,
                          const uint8_t[_Slice] version) {
    size_t at = 0;
    while (at < template.len) {
        const uint8_t[_Slice] rest = template[at..];
        bool fits = false;
        if (starts_with(rest, "{crate}")) {
            fits = put(w, name);
            at += 7;
        } else if (starts_with(rest, "{version}")) {
            fits = put(w, version);
            at += 9;
        } else {
            fits = put(w, rest[..1]);
            ++at;
        }
        if (!fits) return false;
    }
    return true;
}

/* Writes the URL of an archive, and its length to *len. The name and version must
 * be valid. For IX_BAD_URL and IX_URL_NOT_HTTPS the refused URL is written too. */
enum IxStatus sc_index_core_download_url(const uint8_t[_Slice] template, const uint8_t[_Slice] name,
                                         const uint8_t[_Slice] version, bool allow_files, uint8_t[_Slice] out,
                                         size_t *len) {
    *len = 0;
    if (!is_download_url(template)) return IX_BAD_TEMPLATE;
    struct IxWriter w = { .out = out };
    bool fits = false;
    if (contains(template, "{crate}") || contains(template, "{version}")) {
        fits = fill_template(&w, template, name, version);
    } else {
        fits = put(&w, template[..length_without(template, '/')]) && put(&w, "/") && put(&w, name) && put(&w, "/") &&
               put(&w, version) && put(&w, "/download");
    }
    if (!fits) return IX_NO_ROOM;
    *len = w.len;
    const uint8_t[_Slice] url = out[..w.len];
    if (!is_download_url(url)) return IX_BAD_URL;
    if (starts_with(url, "https://") || (allow_files && starts_with(url, "file://"))) return IX_OK;
    return IX_URL_NOT_HTTPS;
}

/* The ETag in text[at..] without the spaces and line end after it. Empty if there
 * is none, or it has a byte that must not go back into a header. */
static struct IxSpan etag_from(const uint8_t[_Slice] text, size_t at) {
    size_t end = text.len;
    while (end > at && (text[end - 1] == '\n' || text[end - 1] == '\r' || text[end - 1] == ' ')) --end;
    for (size_t i = at; i < end; ++i) {
        if (text[i] < 0x20 || text[i] >= 0x7f) return (struct IxSpan){};
    }
    return (struct IxSpan){ .at = at, .len = end - at };
}

/* The ETag in a cached .etag file. */
struct IxSpan sc_index_core_cached_etag(const uint8_t[_Slice] file) {
    return etag_from(file, 0);
}

/* The ETag in a line of response headers. */
struct IxSpan sc_index_core_header_etag(const uint8_t[_Slice] line) {
    const uint8_t[_Slice] field = "etag:";
    if (line.len < field.len) return (struct IxSpan){};
    for (size_t i = 0; i < field.len; ++i) {
        uint8_t c = line[i];
        if (c >= 'A' && c <= 'Z') c = (uint8_t)(c - 'A' + 'a');
        if (c != field[i]) return (struct IxSpan){};
    }
    size_t at = field.len;
    while (at < line.len && (line[at] == ' ' || line[at] == '\t')) ++at;
    return etag_from(line, at);
}

/* ==== config.json ==== */

static bool is_string(const struct IxNode[_Slice] nodes, size_t n) {
    return n != 0 && nodes[n].kind == IX_STRING;
}

/* A member that is there and not null. */
static bool is_given(const struct IxNode[_Slice] nodes, size_t n) {
    return n != 0 && nodes[n].kind != IX_NULL;
}

/* Checks a parsed config.json and finds its download template, which is also set
 * for IX_TEMPLATE_NOT_HTTPS. */
enum IxStatus sc_index_core_config(const struct IxNode[_Slice] nodes, const uint8_t[_Slice] bytes, bool allow_files,
                                   struct IxSpan *template) {
    *template = (struct IxSpan){};
    if (nodes[0].kind != IX_OBJECT) return IX_CONFIG_NOT_OBJECT;
    size_t dl = find(nodes, bytes, 0, "dl");
    if (!is_string(nodes, dl)) return IX_BAD_TEMPLATE;
    struct IxSpan t = nodes[dl].text;
    const uint8_t[_Slice] url = bytes[t.at..t.at + t.len];
    if (!is_download_url(url)) return IX_BAD_TEMPLATE;
    *template = t;
    if (!starts_with(url, "https://") || url.len == 8) {
        if (!starts_with(url, "file://") || url.len == 7) return IX_TEMPLATE_NOT_HTTPS;
        if (!allow_files) return IX_FILE_TEMPLATE;
    }
    size_t api = find(nodes, bytes, 0, "api");
    if (is_given(nodes, api) && nodes[api].kind != IX_STRING) return IX_BAD_API;
    size_t version = find(nodes, bytes, 0, "index_version");
    if (version != 0 && (nodes[version].kind != IX_INT || nodes[version].integer != 1)) return IX_BAD_INDEX_VERSION;
    return IX_OK;
}

/* ==== Package files ==== */

/* Finds the next line that is not blank, without the blanks around it. `entries`
 * is how many entries the package has so far. */
enum IxStatus sc_index_core_next_line(const uint8_t[_Slice] text, size_t entries, struct IxLines *lines,
                                      struct IxSpan *out) {
    while (lines->at < text.len) {
        size_t start = lines->at;
        size_t end = start;
        while (end < text.len && text[end] != '\n') ++end;
        lines->at = end < text.len ? end + 1 : end;
        if (end - start > IX_MAX_LINE_BYTES) return IX_LONG_LINE;
        while (end > start && (text[end - 1] == '\r' || text[end - 1] == ' ' || text[end - 1] == '\t')) --end;
        while (start < end && (text[start] == ' ' || text[start] == '\t')) ++start;
        if (start == end) continue;
        ++lines->count;
        if (lines->count > IX_MAX_LINES || entries >= IX_MAX_ENTRIES) return IX_TOO_MANY_LINES;
        *out = (struct IxSpan){ .at = start, .len = end - start };
        return IX_OK;
    }
    return IX_NO_MORE_LINES;
}

/* A SHA-256 digest as 64 lowercase hexadecimal digits. */
static bool is_digest(const uint8_t[_Slice] text) {
    for (size_t i = 0; i < text.len; ++i) {
        if (!is_digit(text[i]) && (text[i] < 'a' || text[i] > 'f')) return false;
    }
    return text.len == 64;
}

/* Checks a parsed line of the package `name`, but for its dependencies. SemVer
 * comes first where it fails: whatever the status, the caller must check the
 * version if it is not empty, and then min_compiler if there is one. */
enum IxStatus sc_index_core_entry(const struct IxNode[_Slice] nodes, const uint8_t[_Slice] bytes,
                                  const uint8_t[_Slice] name, struct IxEntry *out) {
    *out = (struct IxEntry){};
    if (nodes[0].kind != IX_OBJECT) return IX_ENTRY_NOT_OBJECT;

    size_t n = find(nodes, bytes, 0, "name");
    if (!is_string(nodes, n)) return IX_WRONG_NAME;
    struct IxSpan s = nodes[n].text;
    if (!same_bytes(bytes[s.at..s.at + s.len], name)) return IX_WRONG_NAME;

    n = find(nodes, bytes, 0, "vers");
    if (!is_string(nodes, n)) return IX_BAD_VERSION;
    s = nodes[n].text;
    if (!sc_index_core_is_version(bytes[s.at..s.at + s.len])) return IX_BAD_VERSION;
    out->version = s;

    n = find(nodes, bytes, 0, "cksum");
    if (!is_string(nodes, n)) return IX_BAD_CHECKSUM;
    s = nodes[n].text;
    if (!is_digest(bytes[s.at..s.at + s.len])) return IX_BAD_CHECKSUM;
    out->checksum = s;

    n = find(nodes, bytes, 0, "tree_cksum");
    if (is_given(nodes, n)) {
        if (nodes[n].kind != IX_STRING) return IX_BAD_TREE_CHECKSUM;
        s = nodes[n].text;
        if (!is_digest(bytes[s.at..s.at + s.len])) return IX_BAD_TREE_CHECKSUM;
        out->tree_checksum = s;
    }

    n = find(nodes, bytes, 0, "safety_tier");
    if (!is_string(nodes, n)) return IX_NO_TIER;
    s = nodes[n].text;
    out->tier_name = s;
    const uint8_t[_Slice] tier = bytes[s.at..s.at + s.len];
    if (same_bytes(tier, "filc-c")) out->tier = IX_FILC_C;
    else if (!same_bytes(tier, "pure")) return IX_BAD_TIER;

    n = find(nodes, bytes, 0, "min_compiler");
    if (is_given(nodes, n)) {
        if (nodes[n].kind != IX_STRING) return IX_BAD_MIN_COMPILER;
        out->min_compiler = nodes[n].text;
        out->has_min_compiler = true;
    }

    n = find(nodes, bytes, 0, "yanked");
    if (n != 0) {
        if (nodes[n].kind != IX_BOOL) return IX_BAD_YANKED;
        out->yanked = nodes[n].boolean;
    }

    n = find(nodes, bytes, 0, "deps");
    if (n != 0) {
        if (nodes[n].kind != IX_ARRAY) return IX_BAD_DEPS;
        out->first_dep = nodes[n].first;
        out->dep_count = nodes[n].count;
    }
    return IX_OK;
}

/* Checks the dependency *at of a parsed line and moves *at to the next. For IX_OK
 * and IX_BAD_DEP_KIND the caller must check the name and then the requirement. */
enum IxStatus sc_index_core_dep(const struct IxNode[_Slice] nodes, const uint8_t[_Slice] bytes, size_t *at,
                                struct IxDep *out) {
    *out = (struct IxDep){};
    size_t dep = *at;
    *at = nodes[dep].next;
    if (nodes[dep].kind != IX_OBJECT) return IX_DEP_NOT_OBJECT;
    size_t name = find(nodes, bytes, dep, "name");
    size_t requirement = find(nodes, bytes, dep, "req");
    if (!is_string(nodes, name) || !is_string(nodes, requirement)) return IX_BAD_DEP;
    out->name = nodes[name].text;
    out->requirement = nodes[requirement].text;
    size_t kind = find(nodes, bytes, dep, "kind");
    if (is_given(nodes, kind)) {
        if (nodes[kind].kind != IX_STRING) return IX_BAD_DEP_KIND;
        out->kind = nodes[kind].text;
        out->has_kind = true;
    }
    /* Every dependency comes from the registry of the index, which is what null means. */
    if (is_given(nodes, find(nodes, bytes, dep, "registry"))) return IX_DEP_REGISTRY;
    return IX_OK;
}

/* What a status of sc_index_core_dep says about the dependency. */
const uint8_t[_Slice] sc_index_core_dep_error(enum IxStatus status) {
    switch (status) {
        case IX_DEP_NOT_OBJECT: return "dep must be a JSON object";
        case IX_BAD_DEP_KIND: return "dep 'kind' must be null or string";
        case IX_DEP_REGISTRY: return "dep must not name another 'registry' (only null or none is supported)";
        default: return "malformed dep";
    }
}

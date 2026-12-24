#define _XOPEN_SOURCE 700

#include "pkg/index.h"
#include "pkg/cache.h"
#include "pkg/semver.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static constexpr size_t SC_JSON_MAX_BYTES = 4 * 1024 * 1024;
static constexpr size_t SC_JSON_MAX_LINE_BYTES = 128 * 1024;
static constexpr size_t SC_JSON_MAX_LINES = 16384;
static constexpr size_t SC_JSON_MAX_DEPTH = 16;
static constexpr size_t SC_JSON_MAX_STR = 65536;
static constexpr size_t SC_JSON_MAX_ENTRIES = 8192;
static constexpr size_t SC_INDEX_MAX_VERS_LEN = 128;

static bool valid_url_token(const char *s) {
    if (s == nullptr || s[0] == '\0') return false;
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; ++p) {
        unsigned char c = *p;
        if (c <= 0x20 || c >= 0x7F) return false;
        if (c == '/' || c == '\\' || c == '%' || c == '?' || c == '#') return false;
        if (c == '.' && p[1] == '.') return false;
    }
    return true;
}

static bool valid_dl_url_chars(const char *u) {
    if (u == nullptr || u[0] == '\0') return false;
    for (const unsigned char *p = (const unsigned char *)u; *p != '\0'; ++p) {
        unsigned char c = *p;
        if (c <= 0x20 || c >= 0x7F || c == '\\') return false;
        if (c == '/' && p[1] == '.' && p[2] == '.' && (p[3] == '/' || p[3] == '\0')) return false;
    }
    return true;
}

static char *idx_strdup(const char *s) {
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    if (p == nullptr) abort();
    memcpy(p, s, n + 1);
    return p;
}

static char *idx_strndup(const char *s, size_t n) {
    char *p = malloc(n + 1);
    if (p == nullptr) abort();
    if (n > 0) memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

/* ==== Bounded zero-dependency JSON parser ==== */

typedef enum JsonKind : uint8_t {
    J_NULL = 0,
    J_BOOL,
    J_INT,
    J_STR,
    J_ARRAY,
    J_OBJECT,
} JsonKind;

typedef struct JsonVal JsonVal;
typedef struct JsonPair {
    char *key;
    JsonVal *val;
} JsonPair;

struct JsonVal {
    JsonKind kind;
    union {
        bool boolean;
        int64_t integer;
        char *str;
        struct { JsonVal **items; size_t count; } arr;
        struct { JsonPair *pairs; size_t count; } obj;
    };
};

static void json_free(JsonVal *v) {
    if (v == nullptr) return;
    switch (v->kind) {
    case J_STR:
        free(v->str);
        break;
    case J_ARRAY:
        for (size_t i = 0; i < v->arr.count; ++i) json_free(v->arr.items[i]);
        free(v->arr.items);
        break;
    case J_OBJECT:
        for (size_t i = 0; i < v->obj.count; ++i) {
            free(v->obj.pairs[i].key);
            json_free(v->obj.pairs[i].val);
        }
        free(v->obj.pairs);
        break;
    case J_NULL:
    case J_BOOL:
    case J_INT:
        break;
    }
    free(v);
}

static const JsonVal *json_obj_get(const JsonVal *obj, const char *key) {
    if (obj == nullptr || obj->kind != J_OBJECT) return nullptr;
    for (size_t i = 0; i < obj->obj.count; ++i) {
        if (strcmp(obj->obj.pairs[i].key, key) == 0) return obj->obj.pairs[i].val;
    }
    return nullptr;
}

typedef struct JsonParser {
    const char *src;
    size_t len;
    size_t pos;
    size_t depth;
    char *err;
    size_t err_cap;
} JsonParser;

static void jp_err(JsonParser *p, const char *msg) {
    if (p->err != nullptr && p->err_cap > 0 && p->err[0] == '\0') {
        snprintf(p->err, p->err_cap, "JSON parse error at offset %zu: %s", p->pos, msg);
    }
}

static void jp_ws(JsonParser *p) {
    while (p->pos < p->len) {
        char c = p->src[p->pos];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') p->pos++;
        else break;
    }
}

static bool jp_hex4(JsonParser *p, uint32_t *out) {
    if (p->pos + 4 > p->len) return false;
    uint32_t v = 0;
    for (size_t i = 0; i < 4; ++i) {
        char c = p->src[p->pos++];
        uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = 10U + (uint32_t)(c - 'a');
        else if (c >= 'A' && c <= 'F') d = 10U + (uint32_t)(c - 'A');
        else return false;
        v = (v << 4) | d;
    }
    *out = v;
    return true;
}

static bool jp_append_utf8(char **buf, size_t *len, size_t *cap, uint32_t cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    char tmp[4];
    size_t n = 0;
    if (cp < 0x80) {
        tmp[n++] = (char)cp;
    } else if (cp < 0x800) {
        tmp[n++] = (char)(0xC0 | (cp >> 6));
        tmp[n++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        tmp[n++] = (char)(0xE0 | (cp >> 12));
        tmp[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[n++] = (char)(0x80 | (cp & 0x3F));
    } else {
        tmp[n++] = (char)(0xF0 | (cp >> 18));
        tmp[n++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[n++] = (char)(0x80 | (cp & 0x3F));
    }
    if (*len + n > SC_JSON_MAX_STR) return false;
    if (*len + n + 1 > *cap) {
        size_t nc = *cap == 0 ? 64 : *cap * 2;
        while (nc < *len + n + 1) nc *= 2;
        char *nb = realloc(*buf, nc);
        if (nb == nullptr) abort();
        *buf = nb;
        *cap = nc;
    }
    memcpy(*buf + *len, tmp, n);
    *len += n;
    (*buf)[*len] = '\0';
    return true;
}

static char *jp_parse_str_raw(JsonParser *p) {
    if (p->pos >= p->len || p->src[p->pos] != '"') {
        jp_err(p, "expected '\"'");
        return nullptr;
    }
    p->pos++;
    char *buf = malloc(64);
    if (buf == nullptr) abort();
    buf[0] = '\0';
    size_t len = 0, cap = 64;

    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->src[p->pos++];
        if (c == '"') return buf;
        if (c < 0x20) {
            jp_err(p, "unescaped control character in JSON string");
            free(buf);
            return nullptr;
        }
        if (c == '\\') {
            if (p->pos >= p->len) {
                jp_err(p, "unterminated escape in JSON string");
                free(buf);
                return nullptr;
            }
            char e = p->src[p->pos++];
            char outc = 0;
            switch (e) {
            case '"':  outc = '"'; break;
            case '\\': outc = '\\'; break;
            case '/':  outc = '/'; break;
            case 'b':  outc = '\b'; break;
            case 'f':  outc = '\f'; break;
            case 'n':  outc = '\n'; break;
            case 'r':  outc = '\r'; break;
            case 't':  outc = '\t'; break;
            case 'u': {
                uint32_t cp = 0;
                if (!jp_hex4(p, &cp)) {
                    jp_err(p, "invalid \\uXXXX escape");
                    free(buf);
                    return nullptr;
                }
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    if (p->pos + 2 > p->len || p->src[p->pos] != '\\' || p->src[p->pos + 1] != 'u') {
                        jp_err(p, "unpaired UTF-16 surrogate");
                        free(buf);
                        return nullptr;
                    }
                    p->pos += 2;
                    uint32_t low = 0;
                    if (!jp_hex4(p, &low) || low < 0xDC00 || low > 0xDFFF) {
                        jp_err(p, "invalid low UTF-16 surrogate");
                        free(buf);
                        return nullptr;
                    }
                    cp = 0x10000U + (((cp - 0xD800U) << 10) | (low - 0xDC00U));
                }
                if (!jp_append_utf8(&buf, &len, &cap, cp)) {
                    jp_err(p, "invalid or oversized UTF-8 codepoint in JSON string");
                    free(buf);
                    return nullptr;
                }
                continue;
            }
            default:
                jp_err(p, "unknown JSON escape sequence");
                free(buf);
                return nullptr;
            }
            if (len + 1 > SC_JSON_MAX_STR) {
                jp_err(p, "JSON string exceeds size limit");
                free(buf);
                return nullptr;
            }
            if (len + 2 > cap) {
                cap *= 2;
                char *nb = realloc(buf, cap);
                if (nb == nullptr) abort();
                buf = nb;
            }
            buf[len++] = outc;
            buf[len] = '\0';
        } else {
            if (len + 1 > SC_JSON_MAX_STR) {
                jp_err(p, "JSON string exceeds size limit");
                free(buf);
                return nullptr;
            }
            if (len + 2 > cap) {
                cap *= 2;
                char *nb = realloc(buf, cap);
                if (nb == nullptr) abort();
                buf = nb;
            }
            buf[len++] = (char)c;
            buf[len] = '\0';
        }
    }
    jp_err(p, "unterminated JSON string");
    free(buf);
    return nullptr;
}

static JsonVal *jp_parse_val(JsonParser *p);

static JsonVal *jp_parse_array(JsonParser *p) {
    p->pos++; /* '[' */
    JsonVal *v = calloc(1, sizeof(*v));
    if (v == nullptr) abort();
    v->kind = J_ARRAY;
    size_t cap = 0;

    jp_ws(p);
    if (p->pos < p->len && p->src[p->pos] == ']') {
        p->pos++;
        return v;
    }
    for (;;) {
        if (v->arr.count >= SC_JSON_MAX_ENTRIES) {
            jp_err(p, "JSON array exceeds entry limit");
            json_free(v);
            return nullptr;
        }
        JsonVal *el = jp_parse_val(p);
        if (el == nullptr) { json_free(v); return nullptr; }
        if (v->arr.count >= cap) {
            cap = cap == 0 ? 8 : cap * 2;
            JsonVal **ni = realloc(v->arr.items, cap * sizeof(*ni));
            if (ni == nullptr) abort();
            v->arr.items = ni;
        }
        v->arr.items[v->arr.count++] = el;
        jp_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->pos < p->len && p->src[p->pos] == ']') {
            p->pos++;
            return v;
        }
        jp_err(p, "expected ',' or ']' in JSON array");
        json_free(v);
        return nullptr;
    }
}

static JsonVal *jp_parse_object(JsonParser *p) {
    p->pos++; /* '{' */
    JsonVal *v = calloc(1, sizeof(*v));
    if (v == nullptr) abort();
    v->kind = J_OBJECT;
    size_t cap = 0;

    jp_ws(p);
    if (p->pos < p->len && p->src[p->pos] == '}') {
        p->pos++;
        return v;
    }
    for (;;) {
        if (v->obj.count >= SC_JSON_MAX_ENTRIES) {
            jp_err(p, "JSON object exceeds entry limit");
            json_free(v);
            return nullptr;
        }
        jp_ws(p);
        char *key = jp_parse_str_raw(p);
        if (key == nullptr) { json_free(v); return nullptr; }
        for (size_t i = 0; i < v->obj.count; ++i) {
            if (strcmp(v->obj.pairs[i].key, key) == 0) {
                jp_err(p, "duplicate key in JSON object");
                free(key);
                json_free(v);
                return nullptr;
            }
        }
        jp_ws(p);
        if (p->pos >= p->len || p->src[p->pos] != ':') {
            jp_err(p, "expected ':' after JSON object key");
            free(key);
            json_free(v);
            return nullptr;
        }
        p->pos++;
        JsonVal *val = jp_parse_val(p);
        if (val == nullptr) { free(key); json_free(v); return nullptr; }
        if (v->obj.count >= cap) {
            cap = cap == 0 ? 8 : cap * 2;
            JsonPair *np = realloc(v->obj.pairs, cap * sizeof(*np));
            if (np == nullptr) abort();
            v->obj.pairs = np;
        }
        v->obj.pairs[v->obj.count++] = (JsonPair){ .key = key, .val = val };
        jp_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->pos < p->len && p->src[p->pos] == '}') {
            p->pos++;
            return v;
        }
        jp_err(p, "expected ',' or '}' in JSON object");
        json_free(v);
        return nullptr;
    }
}

static JsonVal *jp_parse_val(JsonParser *p) {
    jp_ws(p);
    if (p->pos >= p->len) {
        jp_err(p, "unexpected end of JSON input");
        return nullptr;
    }
    char c = p->src[p->pos];
    if (c == '{' || c == '[') {
        if (p->depth >= SC_JSON_MAX_DEPTH) {
            jp_err(p, "JSON nesting depth exceeded");
            return nullptr;
        }
        p->depth++;
        JsonVal *res = (c == '{') ? jp_parse_object(p) : jp_parse_array(p);
        p->depth--;
        return res;
    }
    if (c == '"') {
        char *s = jp_parse_str_raw(p);
        if (s == nullptr) return nullptr;
        JsonVal *v = calloc(1, sizeof(*v));
        if (v == nullptr) abort();
        v->kind = J_STR;
        v->str = s;
        return v;
    }
    if (p->pos + 4 <= p->len && memcmp(p->src + p->pos, "true", 4) == 0) {
        p->pos += 4;
        JsonVal *v = calloc(1, sizeof(*v));
        if (v == nullptr) abort();
        v->kind = J_BOOL;
        v->boolean = true;
        return v;
    }
    if (p->pos + 5 <= p->len && memcmp(p->src + p->pos, "false", 5) == 0) {
        p->pos += 5;
        JsonVal *v = calloc(1, sizeof(*v));
        if (v == nullptr) abort();
        v->kind = J_BOOL;
        v->boolean = false;
        return v;
    }
    if (p->pos + 4 <= p->len && memcmp(p->src + p->pos, "null", 4) == 0) {
        p->pos += 4;
        JsonVal *v = calloc(1, sizeof(*v));
        if (v == nullptr) abort();
        v->kind = J_NULL;
        return v;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        bool neg = false;
        if (c == '-') { neg = true; p->pos++; }
        if (p->pos >= p->len || p->src[p->pos] < '0' || p->src[p->pos] > '9') {
            jp_err(p, "malformed JSON number");
            return nullptr;
        }
        if (p->src[p->pos] == '0' && p->pos + 1 < p->len &&
            p->src[p->pos + 1] >= '0' && p->src[p->pos + 1] <= '9') {
            jp_err(p, "leading zero in JSON number");
            return nullptr;
        }
        uint64_t mag = 0;
        while (p->pos < p->len && p->src[p->pos] >= '0' && p->src[p->pos] <= '9') {
            uint64_t tmp = 0;
            if (ckd_mul(&tmp, mag, 10ULL) || ckd_add(&mag, tmp, (uint64_t)(p->src[p->pos] - '0'))) {
                jp_err(p, "JSON integer overflow");
                return nullptr;
            }
            p->pos++;
        }
        if (p->pos < p->len && (p->src[p->pos] == '.' || p->src[p->pos] == 'e' || p->src[p->pos] == 'E')) {
            jp_err(p, "floating-point numbers are unsupported in sparse index JSON");
            return nullptr;
        }
        int64_t val = 0;
        if (neg) {
            if (mag > (uint64_t)INT64_MAX + 1ULL) { jp_err(p, "JSON integer underflow"); return nullptr; }
            val = (mag == (uint64_t)INT64_MAX + 1ULL) ? INT64_MIN : -(int64_t)mag;
        } else {
            if (mag > (uint64_t)INT64_MAX) { jp_err(p, "JSON integer overflow"); return nullptr; }
            val = (int64_t)mag;
        }
        JsonVal *v = calloc(1, sizeof(*v));
        if (v == nullptr) abort();
        v->kind = J_INT;
        v->integer = val;
        return v;
    }
    jp_err(p, "unexpected token in JSON");
    return nullptr;
}

static JsonVal *json_parse(const char *src, size_t len, char *err, size_t err_cap) {
    if (len > SC_JSON_MAX_BYTES) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "JSON payload exceeds %zu-byte limit", SC_JSON_MAX_BYTES);
        return nullptr;
    }
    if (len > 0 && memchr(src, '\0', len) != nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "NUL byte forbidden in sparse index JSON");
        return nullptr;
    }
    JsonParser p = { .src = src, .len = len, .err = err, .err_cap = err_cap };
    JsonVal *v = jp_parse_val(&p);
    if (v == nullptr) return nullptr;
    jp_ws(&p);
    if (p.pos != p.len) {
        jp_err(&p, "unexpected trailing characters after JSON value");
        json_free(v);
        return nullptr;
    }
    return v;
}

/* ==== URL & bucket path helpers ==== */

bool sc_pkg_index_normalize_url(const char *raw_url,
                                bool allow_file_urls,
                                char *out_base, size_t base_cap,
                                char *out_source, size_t src_cap,
                                char *err, size_t err_cap) {
    if (raw_url == nullptr || raw_url[0] == '\0') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "empty registry index URL");
        return false;
    }
    const char *u = raw_url;
    if (strncmp(u, "sparse+", 7) == 0) u += 7;

    if (strncmp(u, "https://", 8) == 0 && u[8] != '\0') {
        /* ok */
    } else if (strncmp(u, "http://", 7) == 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "plain http:// registry URLs are forbidden (use sparse+https://): '%s'", raw_url);
        return false;
    } else if (strncmp(u, "file://", 7) == 0 && u[7] != '\0') {
        if (!allow_file_urls) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "file:// registry URLs require --allow-file-url: '%s'", raw_url);
            return false;
        }
    } else {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "unsupported registry URL scheme (expected sparse+https://): '%s'", raw_url);
        return false;
    }

    size_t len = strlen(u);
    while (len > 0 && u[len - 1] == '/') len--;
    if (len == 0 || (strncmp(u, "https://", 8) == 0 && len <= 8) ||
        (strncmp(u, "file://", 7) == 0 && len <= 7)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "malformed registry URL '%s'", raw_url);
        return false;
    }
    if (out_base != nullptr) {
        if (len >= base_cap) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry URL too long");
            return false;
        }
        memcpy(out_base, u, len);
        out_base[len] = '\0';
    }
    if (out_source != nullptr) {
        int n = snprintf(out_source, src_cap, "sparse+%.*s", (int)len, u);
        if (n <= 0 || (size_t)n >= src_cap) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry source string too long");
            return false;
        }
    }
    return true;
}

bool sc_pkg_index_bucket_path(const char *pkg_name,
                              char *out_rel, size_t cap,
                              char *err, size_t err_cap) {
    if (!sc_pkg_valid_name(pkg_name)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid package name '%s'", pkg_name ? pkg_name : "");
        return false;
    }
    size_t len = strlen(pkg_name);
    int n = 0;
    if (len == 1) n = snprintf(out_rel, cap, "1/%s", pkg_name);
    else if (len == 2) n = snprintf(out_rel, cap, "2/%s", pkg_name);
    else if (len == 3) n = snprintf(out_rel, cap, "3/%c/%s", pkg_name[0], pkg_name);
    else n = snprintf(out_rel, cap, "%.2s/%.2s/%s", pkg_name, pkg_name + 2, pkg_name);
    if (n <= 0 || (size_t)n >= cap) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "index bucket path too long");
        return false;
    }
    return true;
}

/* ==== Cache & transport (curl with ETag / 304, or file:// in test mode) ==== */

static void index_url_id(const char *base_url, char out_id[17]) {
    char full_hex[65];
    sc_pkg_sha256_hex((const uint8_t *)base_url, strlen(base_url), full_hex);
    memcpy(out_id, full_hex, 16);
    out_id[16] = '\0';
}

static bool read_file_bounded(const char *path, char **out_buf, size_t *out_len,
                              char *err, size_t err_cap) {
    struct stat st;
    if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot read index file '%s'", path);
        return false;
    }
    if (st.st_size < 0 || (size_t)st.st_size > SC_JSON_MAX_BYTES) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "index file '%s' exceeds size limit", path);
        return false;
    }
    size_t sz = (size_t)st.st_size;
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot open '%s'", path);
        return false;
    }
    char *buf = malloc(sz + 1);
    if (buf == nullptr) abort();
    size_t got = sz > 0 ? fread(buf, 1, sz, fp) : 0;
    bool ok = (got == sz) && !ferror(fp);
    if (fclose(fp) != 0) ok = false;
    if (!ok) {
        free(buf);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "I/O error reading '%s'", path);
        return false;
    }
    if (sz > 0 && memchr(buf, '\0', sz) != nullptr) {
        free(buf);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "NUL byte forbidden in sparse index file '%s'", path);
        return false;
    }
    buf[sz] = '\0';
    *out_buf = buf;
    *out_len = sz;
    return true;
}

static bool write_atomic_bytes(const char *dst_path, const uint8_t *data, size_t len,
                               char *err, size_t err_cap) {
    const char *sl = strrchr(dst_path, '/');
    if (sl != nullptr && sl > dst_path) {
        char parent[PATH_MAX];
        size_t plen = (size_t)(sl - dst_path);
        if (plen >= sizeof(parent)) return false;
        memcpy(parent, dst_path, plen);
        parent[plen] = '\0';
        if (!sc_pkg_mkdir_p(parent, 0755, err, err_cap)) return false;
    }
    char tmp[PATH_MAX];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp.XXXXXX", dst_path);
    if (n <= 0 || (size_t)n >= sizeof(tmp)) return false;
    int fd = mkstemp(tmp);
    if (fd < 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create temp cache file for '%s'", dst_path);
        return false;
    }
    size_t off = 0;
    bool ok = true;
    while (off < len) {
        ssize_t w = write(fd, data + off, len - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        off += (size_t)w;
    }
    if (close(fd) != 0) ok = false;
    if (!ok || rename(tmp, dst_path) != 0) {
        unlink(tmp);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot publish cached index file '%s'", dst_path);
        return false;
    }
    return true;
}

static bool valid_etag_header_val(const char *s, size_t n) {
    if (n == 0) return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c >= 0x7F) return false;
    }
    return true;
}

static bool read_etag(const char *etag_path, char *out, size_t cap) {
    out[0] = '\0';
    FILE *fp = fopen(etag_path, "rb");
    if (fp == nullptr) return false;
    size_t n = fread(out, 1, cap - 1, fp);
    fclose(fp);
    out[n] = '\0';
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) {
        out[--n] = '\0';
    }
    if (!valid_etag_header_val(out, n)) {
        out[0] = '\0';
        return false;
    }
    return true;
}

static bool ascii_starts_with_icase(const char *s, const char *prefix) {
    for (; *prefix != '\0'; ++s, ++prefix) {
        if (*s == '\0') return false;
        if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return false;
    }
    return true;
}

static void extract_etag_from_headers(const char *hdr_path, char *out, size_t cap) {
    out[0] = '\0';
    FILE *fp = fopen(hdr_path, "rb");
    if (fp == nullptr) return;
    char line[1024];
    while (fgets(line, sizeof(line), fp) != nullptr) {
        if (ascii_starts_with_icase(line, "etag:")) {
            const char *v = line + 5;
            while (*v == ' ' || *v == '\t') v++;
            size_t n = strlen(v);
            while (n > 0 && (v[n - 1] == '\n' || v[n - 1] == '\r' || v[n - 1] == ' ')) n--;
            if (n > 0 && n < cap && valid_etag_header_val(v, n)) {
                memcpy(out, v, n);
                out[n] = '\0';
            }
        }
    }
    fclose(fp);
}

static bool curl_fetch_with_etag(const char *url,
                                 const char *cache_path,
                                 const char *etag_path,
                                 char *err, size_t err_cap) {
    const char *sl = strrchr(cache_path, '/');
    if (sl != nullptr && sl > cache_path) {
        char parent[PATH_MAX];
        size_t plen = (size_t)(sl - cache_path);
        if (plen >= sizeof(parent)) return false;
        memcpy(parent, cache_path, plen);
        parent[plen] = '\0';
        if (!sc_pkg_mkdir_p(parent, 0755, err, err_cap)) return false;
    }

    char tmp_body[PATH_MAX], tmp_hdr[PATH_MAX];
    int bn = snprintf(tmp_body, sizeof(tmp_body), "%s.body.XXXXXX", cache_path);
    int hn = snprintf(tmp_hdr, sizeof(tmp_hdr), "%s.hdr.XXXXXX", cache_path);
    if (bn <= 0 || (size_t)bn >= sizeof(tmp_body) || hn <= 0 || (size_t)hn >= sizeof(tmp_hdr)) return false;
    int bfd = mkstemp(tmp_body);
    if (bfd < 0) return false;
    close(bfd);
    int hfd = mkstemp(tmp_hdr);
    if (hfd < 0) { unlink(tmp_body); return false; }
    close(hfd);

    char etag_val[512] = {};
    char if_none_match[600] = {};
    struct stat st;
    bool have_cached = (lstat(cache_path, &st) == 0 && S_ISREG(st.st_mode));
    bool send_etag = have_cached && read_etag(etag_path, etag_val, sizeof(etag_val));
    if (send_etag) snprintf(if_none_match, sizeof(if_none_match), "If-None-Match: %s", etag_val);

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        unlink(tmp_body);
        unlink(tmp_hdr);
        return false;
    }

    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        unlink(tmp_body);
        unlink(tmp_hdr);
        return false;
    }
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        char *argv[24];
        size_t k = 0;
        argv[k++] = (char *)"curl";
        argv[k++] = (char *)"-sSL";
        argv[k++] = (char *)"--proto";
        argv[k++] = (char *)"=https";
        argv[k++] = (char *)"--retry";
        argv[k++] = (char *)"3";
        argv[k++] = (char *)"-D";
        argv[k++] = tmp_hdr;
        argv[k++] = (char *)"-o";
        argv[k++] = tmp_body;
        argv[k++] = (char *)"-w";
        argv[k++] = (char *)"%{http_code}";
        if (send_etag) {
            argv[k++] = (char *)"-H";
            argv[k++] = if_none_match;
        }
        argv[k++] = (char *)"--";
        argv[k++] = (char *)url;
        argv[k] = nullptr;
        execvp("curl", argv);
        _exit(127);
    }
    close(pipefd[1]);

    char code_buf[32] = {};
    size_t got = 0;
    while (got + 1 < sizeof(code_buf)) {
        ssize_t r = read(pipefd[0], code_buf + got, sizeof(code_buf) - 1 - got);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(pipefd[0]);
    code_buf[got] = '\0';

    int status = 0;
    pid_t wp;
    do wp = waitpid(pid, &status, 0); while (wp < 0 && errno == EINTR);
    bool exec_ok = (wp == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    int http_code = atoi(code_buf);

    if (!exec_ok) {
        unlink(tmp_body);
        unlink(tmp_hdr);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "curl failed fetching index URL '%s'", url);
        return false;
    }
    if (http_code == 304 && have_cached) {
        unlink(tmp_body);
        unlink(tmp_hdr);
        return true;
    }
    if (http_code != 200) {
        unlink(tmp_body);
        unlink(tmp_hdr);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index HTTP %d for '%s'", http_code, url);
        return false;
    }

    struct stat body_st;
    if (lstat(tmp_body, &body_st) != 0 || !S_ISREG(body_st.st_mode) ||
        body_st.st_size < 0 || (size_t)body_st.st_size > SC_JSON_MAX_BYTES) {
        unlink(tmp_body);
        unlink(tmp_hdr);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index response exceeds %zu-byte limit", SC_JSON_MAX_BYTES);
        return false;
    }

    char new_etag[512] = {};
    extract_etag_from_headers(tmp_hdr, new_etag, sizeof(new_etag));
    unlink(tmp_hdr);

    if (rename(tmp_body, cache_path) != 0) {
        unlink(tmp_body);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot save cached index file '%s'", cache_path);
        return false;
    }
    if (new_etag[0] != '\0') {
        (void)write_atomic_bytes(etag_path, (const uint8_t *)new_etag, strlen(new_etag), nullptr, 0);
    }
    return true;
}

static bool ensure_index_file(const char *cache_root,
                              const char *base_url,
                              const char *rel_url_path,
                              const char *cache_rel_path,
                              const char *etag_name,
                              bool allow_file_urls,
                              bool refresh,
                              char *out_cache_path,
                              size_t out_cap,
                              char *err, size_t err_cap) {
    if (!sc_pkg_valid_rel_path(rel_url_path) || !sc_pkg_valid_rel_path(cache_rel_path) ||
        !valid_url_token(etag_name)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid sparse index relative or etag path");
        return false;
    }

    char idx_id[17];
    index_url_id(base_url, idx_id);

    int cn = snprintf(out_cache_path, out_cap, "%s/index/%s/%s", cache_root, idx_id, cache_rel_path);
    char etag_path[PATH_MAX];
    int en = snprintf(etag_path, sizeof(etag_path), "%s/index/%s/etags/%s.etag", cache_root, idx_id, etag_name);
    if (cn <= 0 || (size_t)cn >= out_cap || en <= 0 || (size_t)en >= sizeof(etag_path)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "index cache path too long");
        return false;
    }

    struct stat st;
    if (!refresh) {
        if (lstat(out_cache_path, &st) == 0 && S_ISREG(st.st_mode)) return true;
        if (err != nullptr && err_cap > 0) {
            snprintf(err, err_cap, "sparse index entry '%s' not in cache; run 'safec23 pkg fetch'", rel_url_path);
        }
        return false;
    }

    if (strncmp(base_url, "file://", 7) == 0) {
        if (!allow_file_urls) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "file:// registry URLs require --allow-file-url");
            return false;
        }
        char src_file[PATH_MAX];
        int sn = snprintf(src_file, sizeof(src_file), "%s/%s", base_url + 7, rel_url_path);
        if (sn <= 0 || (size_t)sn >= sizeof(src_file)) return false;
        char *buf = nullptr;
        size_t len = 0;
        if (!read_file_bounded(src_file, &buf, &len, err, err_cap)) return false;
        bool ok = write_atomic_bytes(out_cache_path, (const uint8_t *)buf, len, err, err_cap);
        if (ok) {
            char digest[65];
            sc_pkg_sha256_hex((const uint8_t *)buf, len, digest);
            char synthetic_etag[72];
            snprintf(synthetic_etag, sizeof(synthetic_etag), "\"%s\"", digest);
            (void)write_atomic_bytes(etag_path, (const uint8_t *)synthetic_etag, strlen(synthetic_etag), nullptr, 0);
        }
        free(buf);
        return ok;
    }

    if (strncmp(base_url, "https://", 8) == 0) {
        char full_url[PATH_MAX + 256];
        int un = snprintf(full_url, sizeof(full_url), "%s/%s", base_url, rel_url_path);
        if (un <= 0 || (size_t)un >= sizeof(full_url)) return false;
        return curl_fetch_with_etag(full_url, out_cache_path, etag_path, err, err_cap);
    }

    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "unsupported index URL '%s'", base_url);
    return false;
}

/* ==== config.json & download URL ==== */

void sc_pkg_index_config_destroy(ScPkgIndexConfig *cfg) {
    if (cfg == nullptr) return;
    free(cfg->dl);
    *cfg = (ScPkgIndexConfig){};
}

bool sc_pkg_index_parse_config_file(const char *config_path,
                                    bool allow_file_urls,
                                    ScPkgIndexConfig *out,
                                    char *err, size_t err_cap) {
    *out = (ScPkgIndexConfig){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    char *raw = nullptr;
    size_t len = 0;
    if (!read_file_bounded(config_path, &raw, &len, err, err_cap)) return false;

    JsonVal *root = json_parse(raw, len, err, err_cap);
    free(raw);
    if (root == nullptr) return false;
    if (root->kind != J_OBJECT) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "index config.json must be a JSON object");
        json_free(root);
        return false;
    }

    const JsonVal *dl = json_obj_get(root, "dl");
    if (dl == nullptr || dl->kind != J_STR || dl->str[0] == '\0' || !valid_dl_url_chars(dl->str)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "index config.json missing or malformed 'dl' string");
        json_free(root);
        return false;
    }
    if (strncmp(dl->str, "https://", 8) == 0 && dl->str[8] != '\0') {
        /* ok */
    } else if (strncmp(dl->str, "file://", 7) == 0 && dl->str[7] != '\0') {
        if (!allow_file_urls) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "non-HTTPS 'dl' template in config.json forbidden without --allow-file-url");
            json_free(root);
            return false;
        }
    } else {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "non-HTTPS 'dl' template forbidden in config.json: '%s'", dl->str);
        json_free(root);
        return false;
    }

    const JsonVal *api = json_obj_get(root, "api");
    if (api != nullptr && api->kind != J_NULL && api->kind != J_STR) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "index config.json 'api' must be null or string");
        json_free(root);
        return false;
    }
    const JsonVal *iv = json_obj_get(root, "index_version");
    if (iv != nullptr) {
        if (iv->kind != J_INT || iv->integer != 1) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "unsupported sparse index_version (expected 1)");
            json_free(root);
            return false;
        }
        out->index_version = iv->integer;
    } else {
        out->index_version = 1;
    }
    out->dl = idx_strdup(dl->str);
    json_free(root);
    return true;
}

bool sc_pkg_index_load_config(const char *cache_root,
                              const char *base_url,
                              bool allow_file_urls,
                              bool refresh,
                              ScPkgIndexConfig *out,
                              char *err, size_t err_cap) {
    *out = (ScPkgIndexConfig){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    char cache_path[PATH_MAX];
    if (!ensure_index_file(cache_root, base_url, "config.json", "config.json", "_config",
                           allow_file_urls, refresh, cache_path, sizeof(cache_path), err, err_cap)) {
        return false;
    }
    return sc_pkg_index_parse_config_file(cache_path, allow_file_urls, out, err, err_cap);
}

bool sc_pkg_index_dl_url(const ScPkgIndexConfig *cfg,
                         const char *pkg_name,
                         const char *version,
                         bool allow_file_urls,
                         char *out_url, size_t cap,
                         char *err, size_t err_cap) {
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (cfg == nullptr || cfg->dl == nullptr || pkg_name == nullptr || version == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid arguments to sparse index dl URL expansion");
        return false;
    }
    if (!sc_pkg_valid_name(pkg_name) || !valid_url_token(pkg_name)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid package name '%s' for download URL substitution", pkg_name);
        return false;
    }
    if (strlen(version) > SC_INDEX_MAX_VERS_LEN || !valid_url_token(version)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid version '%s' for download URL substitution", version);
        return false;
    }
    ScSemver sv_chk = {};
    if (!sc_semver_parse(version, &sv_chk, err, err_cap)) return false;
    sc_semver_destroy(&sv_chk);

    if (!valid_dl_url_chars(cfg->dl)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "malformed 'dl' template in config.json");
        return false;
    }

    const char *tpl = cfg->dl;
    bool has_placeholder = (strstr(tpl, "{crate}") != nullptr) || (strstr(tpl, "{version}") != nullptr);
    size_t out_pos = 0;

    if (!has_placeholder) {
        size_t tlen = strlen(tpl);
        while (tlen > 0 && tpl[tlen - 1] == '/') tlen--;
        int n = snprintf(out_url, cap, "%.*s/%s/%s/download", (int)tlen, tpl, pkg_name, version);
        if (n <= 0 || (size_t)n >= cap) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "download URL too long");
            return false;
        }
    } else {
        const char *p = tpl;
        while (*p != '\0') {
            const char *rep = nullptr;
            size_t adv = 0;
            if (strncmp(p, "{crate}", 7) == 0) { rep = pkg_name; adv = 7; }
            else if (strncmp(p, "{version}", 9) == 0) { rep = version; adv = 9; }
            if (rep != nullptr) {
                size_t rlen = strlen(rep);
                if (out_pos + rlen >= cap) {
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "download URL too long");
                    return false;
                }
                memcpy(out_url + out_pos, rep, rlen);
                out_pos += rlen;
                p += adv;
            } else {
                if (out_pos + 1 >= cap) {
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "download URL too long");
                    return false;
                }
                out_url[out_pos++] = *p++;
            }
        }
        out_url[out_pos] = '\0';
    }

    if (!valid_dl_url_chars(out_url)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "expanded download URL contains forbidden characters or path traversal");
        return false;
    }
    if (strncmp(out_url, "https://", 8) == 0) return true;
    if (strncmp(out_url, "file://", 7) == 0 && allow_file_urls) return true;
    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "expanded download URL '%s' is not HTTPS", out_url);
    return false;
}

/* ==== Per-package NDJSON parsing ==== */

static void index_entry_destroy(ScPkgIndexEntry *e) {
    free(e->name);
    free(e->vers);
    for (size_t i = 0; i < e->dep_count; ++i) {
        free(e->deps[i].name);
        free(e->deps[i].req);
        free(e->deps[i].kind);
    }
    free(e->deps);
    free(e->min_compiler);
    *e = (ScPkgIndexEntry){};
}

void sc_pkg_index_pkg_destroy(ScPkgIndexPkg *pkg) {
    if (pkg == nullptr) return;
    for (size_t i = 0; i < pkg->count; ++i) index_entry_destroy(&pkg->entries[i]);
    free(pkg->entries);
    *pkg = (ScPkgIndexPkg){};
}

static bool parse_index_entry_line(const char *line, size_t len, const char *expected_name,
                                   ScPkgIndexEntry *out, char *err, size_t err_cap) {
    *out = (ScPkgIndexEntry){};
    JsonVal *obj = json_parse(line, len, err, err_cap);
    if (obj == nullptr) return false;
    if (obj->kind != J_OBJECT) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index line must be a JSON object");
        json_free(obj);
        return false;
    }

    const JsonVal *vn = json_obj_get(obj, "name");
    const JsonVal *vv = json_obj_get(obj, "vers");
    const JsonVal *vc = json_obj_get(obj, "cksum");
    const JsonVal *vt = json_obj_get(obj, "tree_cksum");
    const JsonVal *vs = json_obj_get(obj, "safety_tier");
    const JsonVal *vm = json_obj_get(obj, "min_compiler");
    const JsonVal *vy = json_obj_get(obj, "yanked");
    const JsonVal *vd = json_obj_get(obj, "deps");

    if (vn == nullptr || vn->kind != J_STR || !sc_pkg_valid_name(vn->str) ||
        strcmp(vn->str, expected_name) != 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index entry name mismatch (expected '%s')", expected_name);
        goto fail;
    }
    if (vv == nullptr || vv->kind != J_STR || strlen(vv->str) > SC_INDEX_MAX_VERS_LEN ||
        !valid_url_token(vv->str)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index entry for '%s' has missing or invalid 'vers'", expected_name);
        goto fail;
    }
    ScSemver sv_chk = {};
    if (!sc_semver_parse(vv->str, &sv_chk, err, err_cap)) goto fail;
    sc_semver_destroy(&sv_chk);

    if (vc == nullptr || vc->kind != J_STR || !sc_pkg_valid_sha256_hex(vc->str)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index entry '%s %s' has invalid 'cksum'", expected_name, vv->str);
        goto fail;
    }
    if (vt != nullptr && vt->kind != J_NULL) {
        if (vt->kind != J_STR || !sc_pkg_valid_sha256_hex(vt->str)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index entry '%s %s' has invalid 'tree_cksum'", expected_name, vv->str);
            goto fail;
        }
        memcpy(out->tree_cksum, vt->str, 65);
    }

    if (vs == nullptr || vs->kind != J_STR) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index entry '%s %s' missing 'safety_tier'", expected_name, vv->str);
        goto fail;
    }
    if (strcmp(vs->str, "pure") == 0) out->safety_tier = SC_PKG_SAFETY_PURE;
    else if (strcmp(vs->str, "filc-c") == 0) out->safety_tier = SC_PKG_SAFETY_FILC_C;
    else {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid safety_tier '%s' in sparse index for '%s %s'", vs->str, expected_name, vv->str);
        goto fail;
    }

    if (vm != nullptr && vm->kind != J_NULL) {
        if (vm->kind != J_STR) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid min_compiler in sparse index for '%s %s'", expected_name, vv->str);
            goto fail;
        }
        ScSemver mc_chk = {};
        if (!sc_semver_parse(vm->str, &mc_chk, err, err_cap)) goto fail;
        sc_semver_destroy(&mc_chk);
        out->min_compiler = idx_strdup(vm->str);
    }

    if (vy != nullptr) {
        if (vy->kind != J_BOOL) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid 'yanked' boolean in sparse index for '%s %s'", expected_name, vv->str);
            goto fail;
        }
        out->yanked = vy->boolean;
    }

    if (vd != nullptr) {
        if (vd->kind != J_ARRAY) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid 'deps' array in sparse index for '%s %s'", expected_name, vv->str);
            goto fail;
        }
        if (vd->arr.count > 0) {
            out->deps = calloc(vd->arr.count, sizeof(*out->deps));
            if (out->deps == nullptr) abort();
            for (size_t i = 0; i < vd->arr.count; ++i) {
                const JsonVal *d = vd->arr.items[i];
                if (d->kind != J_OBJECT) goto fail;
                const JsonVal *dn = json_obj_get(d, "name");
                const JsonVal *dr = json_obj_get(d, "req");
                const JsonVal *dk = json_obj_get(d, "kind");
                if (dn == nullptr || dn->kind != J_STR || !sc_pkg_valid_name(dn->str) ||
                    dr == nullptr || dr->kind != J_STR) {
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "malformed dep in sparse index for '%s %s'", expected_name, vv->str);
                    goto fail;
                }
                ScSemverReq rq_chk = {};
                if (!sc_semver_req_parse(dr->str, &rq_chk, err, err_cap)) goto fail;
                sc_semver_req_destroy(&rq_chk);
                const char *kstr = "normal";
                if (dk != nullptr && dk->kind != J_NULL) {
                    if (dk->kind != J_STR) goto fail;
                    kstr = dk->str;
                }
                out->deps[out->dep_count++] = (ScPkgIndexDep){
                    .name = idx_strdup(dn->str),
                    .req = idx_strdup(dr->str),
                    .kind = idx_strdup(kstr),
                };
            }
        }
    }

    out->name = idx_strdup(vn->str);
    out->vers = idx_strdup(vv->str);
    memcpy(out->cksum, vc->str, 65);
    json_free(obj);
    return true;

fail:
    json_free(obj);
    index_entry_destroy(out);
    return false;
}

bool sc_pkg_index_parse_pkg_file(const char *bucket_file_path,
                                 const char *pkg_name,
                                 bool reject_duplicates,
                                 ScPkgIndexPkg *out,
                                 char *err, size_t err_cap) {
    *out = (ScPkgIndexPkg){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (!sc_pkg_valid_name(pkg_name)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid package name '%s'", pkg_name ? pkg_name : "");
        return false;
    }

    char *raw = nullptr;
    size_t len = 0;
    if (!read_file_bounded(bucket_file_path, &raw, &len, err, err_cap)) return false;

    size_t cap = 0;
    size_t pos = 0;
    size_t total_lines = 0;
    while (pos < len) {
        size_t start = pos;
        while (pos < len && raw[pos] != '\n') pos++;
        size_t end = pos;
        if (pos < len && raw[pos] == '\n') pos++;
        if (end - start > SC_JSON_MAX_LINE_BYTES) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index line exceeds %zu-byte limit for '%s'", SC_JSON_MAX_LINE_BYTES, pkg_name);
            free(raw);
            sc_pkg_index_pkg_destroy(out);
            return false;
        }
        while (end > start && (raw[end - 1] == '\r' || raw[end - 1] == ' ' || raw[end - 1] == '\t')) end--;
        while (start < end && (raw[start] == ' ' || raw[start] == '\t')) start++;
        if (start == end) continue; /* skip blank lines */

        if (++total_lines > SC_JSON_MAX_LINES || out->count >= SC_JSON_MAX_ENTRIES) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "too many index entries for '%s'", pkg_name);
            free(raw);
            sc_pkg_index_pkg_destroy(out);
            return false;
        }
        ScPkgIndexEntry ent = {};
        char *line_copy = idx_strndup(raw + start, end - start);
        bool ok = parse_index_entry_line(line_copy, end - start, pkg_name, &ent, err, err_cap);
        free(line_copy);
        if (!ok) {
            free(raw);
            sc_pkg_index_pkg_destroy(out);
            return false;
        }
        bool replaced = false;
        for (size_t i = 0; i < out->count; ++i) {
            if (strcmp(out->entries[i].vers, ent.vers) == 0) {
                if (reject_duplicates) {
                    if (err != nullptr && err_cap > 0) {
                        snprintf(err, err_cap, "duplicate version '%s' for package '%s' in sparse index",
                                 ent.vers, pkg_name);
                    }
                    index_entry_destroy(&ent);
                    free(raw);
                    sc_pkg_index_pkg_destroy(out);
                    return false;
                }
                index_entry_destroy(&out->entries[i]);
                out->entries[i] = ent;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            if (out->count >= cap) {
                cap = cap == 0 ? 8 : cap * 2;
                ScPkgIndexEntry *ne = realloc(out->entries, cap * sizeof(*ne));
                if (ne == nullptr) abort();
                out->entries = ne;
            }
            out->entries[out->count++] = ent;
        }
    }
    free(raw);
    if (out->count == 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index contains no versions for '%s'", pkg_name);
        sc_pkg_index_pkg_destroy(out);
        return false;
    }
    return true;
}

bool sc_pkg_index_load_pkg(const char *cache_root,
                           const char *base_url,
                           const char *pkg_name,
                           bool allow_file_urls,
                           bool refresh,
                           ScPkgIndexPkg *out,
                           char *err, size_t err_cap) {
    *out = (ScPkgIndexPkg){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    char bucket[128];
    if (!sc_pkg_index_bucket_path(pkg_name, bucket, sizeof(bucket), err, err_cap)) return false;

    char cache_rel[256];
    int rn = snprintf(cache_rel, sizeof(cache_rel), "entries/%s", bucket);
    if (rn <= 0 || (size_t)rn >= sizeof(cache_rel)) return false;

    char cache_path[PATH_MAX];
    if (!ensure_index_file(cache_root, base_url, bucket, cache_rel, pkg_name,
                           allow_file_urls, refresh, cache_path, sizeof(cache_path), err, err_cap)) {
        return false;
    }
    return sc_pkg_index_parse_pkg_file(cache_path, pkg_name, false, out, err, err_cap);
}

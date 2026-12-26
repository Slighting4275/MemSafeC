/*
 * The C API of index.h over the Safe C23 core in index.sc, and the transport: the
 * cache, curl and the files. The core parses and checks. This file moves the
 * bytes, owns the memory, words the errors, all but what is wrong with a
 * dependency, and applies the rules for package names (manifest.h) and versions
 * (semver.h).
 */

#define _XOPEN_SOURCE 700

#include "pkg/index.h"
#include "index_sc.h" /* Generated from index.sc by the bootstrap. */
#include "pkg/cache.h"
#include "pkg/semver.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static_assert((int)IX_PURE == SC_PKG_SAFETY_PURE && (int)IX_FILC_C == SC_PKG_SAFETY_FILC_C);

/* Same values as the limits in index.sc; selfhost_wf_test checks both sides. */
static constexpr size_t SC_JSON_MAX_BYTES = 4 * 1024 * 1024;
static constexpr size_t SC_JSON_MAX_LINE_BYTES = 128 * 1024;

static void *allocate(size_t count, size_t size) {
    void *p = calloc(count, size);
    if (p == nullptr) abort();
    return p;
}

static sc_slice_c_uint8_t view(const char *s, size_t len) {
    return (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)s, .len = len };
}

static sc_slice_c_uint8_t bytes(const char *s) {
    return view(s, s != nullptr ? strlen(s) : 0);
}

/* All of a C string's buffer but the byte for its NUL. */
static sc_slice_uint8_t room(char *buffer, size_t cap) {
    return (sc_slice_uint8_t){ .ptr = (uint8_t *)buffer, .len = cap > 0 ? cap - 1 : 0 };
}

/* Reports a message with nothing to fill in, and returns false for the caller to return. */
static bool fail(char *err, size_t err_cap, const char *message) {
    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "%s", message);
    return false;
}

/* ==== Parsed JSON ==== */

/* Strings in `bytes` do not end in a NUL. */
typedef struct Tree {
    struct IxNode *nodes;
    size_t node_count;
    char *bytes;
    size_t byte_count;
} Tree;

static void tree_free(Tree *t) {
    free(t->nodes);
    free(t->bytes);
    *t = (Tree){};
}

static sc_slice_c_struct_IxNode tree_nodes(const Tree *t) {
    return (sc_slice_c_struct_IxNode){ .ptr = t->nodes, .len = t->node_count };
}

static char *copy_span(const Tree *t, struct IxSpan span) {
    char *p = allocate(span.len + 1, 1);
    memcpy(p, t->bytes + span.at, span.len);
    return p;
}

static char *copy_string(const char *s) {
    char *p = allocate(strlen(s) + 1, 1);
    strcpy(p, s);
    return p;
}

static void copy_digest(char out[65], const Tree *t, struct IxSpan span) {
    memcpy(out, t->bytes + span.at, span.len); /* 64 or nothing. */
    out[span.len] = '\0';
}

static const char *const json_messages[] = {
    [IX_NO_ROOM] = "parser storage exhausted",
    [IX_NO_VALUE] = "unexpected end of JSON input",
    [IX_BAD_TOKEN] = "unexpected token in JSON",
    [IX_TRAILING_TEXT] = "unexpected trailing characters after JSON value",
    [IX_TOO_DEEP] = "JSON nesting depth exceeded",
    [IX_NO_QUOTE] = "expected '\"'",
    [IX_STRING_CONTROL] = "unescaped control character in JSON string",
    [IX_LONG_STRING] = "JSON string exceeds size limit",
    [IX_OPEN_STRING] = "unterminated JSON string",
    [IX_OPEN_ESCAPE] = "unterminated escape in JSON string",
    [IX_BAD_ESCAPE] = "unknown JSON escape sequence",
    [IX_BAD_HEX] = "invalid \\uXXXX escape",
    [IX_LONE_SURROGATE] = "unpaired UTF-16 surrogate",
    [IX_BAD_SURROGATE] = "invalid low UTF-16 surrogate",
    [IX_BAD_CODEPOINT] = "invalid or oversized UTF-8 codepoint in JSON string",
    [IX_BAD_NUMBER] = "malformed JSON number",
    [IX_LEADING_ZERO] = "leading zero in JSON number",
    [IX_INT_RANGE] = "JSON integer overflow",
    [IX_NEGATIVE_RANGE] = "JSON integer underflow",
    [IX_FRACTION] = "floating-point numbers are unsupported in sparse index JSON",
    [IX_LONG_ARRAY] = "JSON array exceeds entry limit",
    [IX_BAD_ARRAY] = "expected ',' or ']' in JSON array",
    [IX_LONG_OBJECT] = "JSON object exceeds entry limit",
    [IX_DUPLICATE_KEY] = "duplicate key in JSON object",
    [IX_NO_COLON] = "expected ':' after JSON object key",
    [IX_BAD_OBJECT] = "expected ',' or '}' in JSON object",
};

static bool tree_parse(sc_slice_c_uint8_t text, Tree *out, char *err, size_t err_cap) {
    size_t count = sc_index_core_nodes(text);
    *out = (Tree){ .nodes = allocate(count, sizeof(*out->nodes)), .node_count = count,
                   .bytes = allocate(text.len + 1, 1), .byte_count = text.len };
    size_t offset = 0;
    enum IxStatus status = sc_index_core_parse(text, (sc_slice_struct_IxNode){ .ptr = out->nodes, .len = count },
                                               (sc_slice_uint8_t){ .ptr = (uint8_t *)out->bytes, .len = text.len }, &offset);
    if (status == IX_OK) return true;
    tree_free(out);
    if (err != nullptr && err_cap > 0) {
        if (status == IX_INPUT_TOO_LONG) snprintf(err, err_cap, "JSON payload exceeds %zu-byte limit", SC_JSON_MAX_BYTES);
        else if (status == IX_NUL_BYTE) snprintf(err, err_cap, "NUL byte forbidden in sparse index JSON");
        else snprintf(err, err_cap, "JSON parse error at offset %zu: %s", offset, json_messages[status]);
    }
    return false;
}

/* Whether s is a version, or a requirement, by the rules of semver.h, which words
 * the error. */
static bool check_semver(const char *s, char *err, size_t err_cap) {
    ScSemver v = {};
    bool ok = sc_semver_parse(s, &v, err, err_cap);
    sc_semver_destroy(&v);
    return ok;
}

static bool check_requirement(const char *s, char *err, size_t err_cap) {
    ScSemverReq r = {};
    bool ok = sc_semver_req_parse(s, &r, err, err_cap);
    sc_semver_req_destroy(&r);
    return ok;
}

/* ==== URLs and paths ==== */

bool sc_pkg_index_normalize_url(const char *raw_url,
                                bool allow_file_urls,
                                char *out_base, size_t base_cap,
                                char *out_source, size_t src_cap,
                                char *err, size_t err_cap) {
    static const char *const formats[] = {
        [IX_EMPTY_URL] = "empty registry index URL",
        [IX_HTTP_URL] = "plain http:// registry URLs are forbidden (use sparse+https://): '%s'",
        [IX_FILE_URL] = "file:// registry URLs require --allow-file-url: '%s'",
        [IX_UNKNOWN_SCHEME] = "unsupported registry URL scheme (expected sparse+https://): '%s'",
        [IX_NO_HOST] = "malformed registry URL '%s'",
    };
    struct IxSpan base = {};
    enum IxStatus status = sc_index_core_base_url(bytes(raw_url), allow_file_urls, &base);
    if (status != IX_OK) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, formats[status], raw_url);
        return false;
    }
    const char *u = raw_url + base.at;
    if (out_base != nullptr) {
        if (base.len >= base_cap) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry URL too long");
            return false;
        }
        memcpy(out_base, u, base.len);
        out_base[base.len] = '\0';
    }
    if (out_source != nullptr) {
        int n = snprintf(out_source, src_cap, "sparse+%.*s", (int)base.len, u);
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
    size_t len = 0;
    if (sc_index_core_bucket_path(bytes(pkg_name), room(out_rel, cap), &len) != IX_OK) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "index bucket path too long");
        return false;
    }
    out_rel[len] = '\0';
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
        if (plen >= sizeof(parent)) return fail(err, err_cap, "index cache path too long");
        memcpy(parent, dst_path, plen);
        parent[plen] = '\0';
        if (!sc_pkg_mkdir_p(parent, 0755, err, err_cap)) return false;
    }
    char tmp[PATH_MAX];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp.XXXXXX", dst_path);
    if (n <= 0 || (size_t)n >= sizeof(tmp)) return fail(err, err_cap, "index cache path too long");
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

static bool read_etag(const char *etag_path, char *out, size_t cap) {
    out[0] = '\0';
    FILE *fp = fopen(etag_path, "rb");
    if (fp == nullptr) return false;
    size_t n = fread(out, 1, cap - 1, fp);
    fclose(fp);
    n = sc_index_core_cached_etag(view(out, n)).len;
    out[n] = '\0';
    return n > 0;
}

static void extract_etag_from_headers(const char *hdr_path, char *out, size_t cap) {
    out[0] = '\0';
    FILE *fp = fopen(hdr_path, "rb");
    if (fp == nullptr) return;
    char line[1024];
    while (fgets(line, sizeof(line), fp) != nullptr) {
        struct IxSpan etag = sc_index_core_header_etag(bytes(line));
        if (etag.len > 0 && etag.len < cap) {
            memcpy(out, line + etag.at, etag.len);
            out[etag.len] = '\0';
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
        if (plen >= sizeof(parent)) return fail(err, err_cap, "index cache path too long");
        memcpy(parent, cache_path, plen);
        parent[plen] = '\0';
        if (!sc_pkg_mkdir_p(parent, 0755, err, err_cap)) return false;
    }

    char tmp_body[PATH_MAX], tmp_hdr[PATH_MAX];
    int bn = snprintf(tmp_body, sizeof(tmp_body), "%s.body.XXXXXX", cache_path);
    int hn = snprintf(tmp_hdr, sizeof(tmp_hdr), "%s.hdr.XXXXXX", cache_path);
    if (bn <= 0 || (size_t)bn >= sizeof(tmp_body) || hn <= 0 || (size_t)hn >= sizeof(tmp_hdr)) {
        return fail(err, err_cap, "index cache path too long");
    }
    int bfd = mkstemp(tmp_body);
    if (bfd >= 0) close(bfd);
    int hfd = bfd >= 0 ? mkstemp(tmp_hdr) : -1;
    if (hfd < 0) {
        if (bfd >= 0) unlink(tmp_body);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create temp cache file for '%s'", cache_path);
        return false;
    }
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
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot start curl for index URL '%s'", url);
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
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot start curl for index URL '%s'", url);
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
        !sc_index_core_is_url_token(bytes(etag_name))) {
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
        if (sn <= 0 || (size_t)sn >= sizeof(src_file)) return fail(err, err_cap, "index file path too long");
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
        if (un <= 0 || (size_t)un >= sizeof(full_url)) return fail(err, err_cap, "index file URL too long");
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
    static const char *const formats[] = {
        [IX_CONFIG_NOT_OBJECT] = "index config.json must be a JSON object",
        [IX_BAD_TEMPLATE] = "index config.json missing or malformed 'dl' string",
        [IX_FILE_TEMPLATE] = "non-HTTPS 'dl' template in config.json forbidden without --allow-file-url",
        [IX_TEMPLATE_NOT_HTTPS] = "non-HTTPS 'dl' template forbidden in config.json: '%s'",
        [IX_BAD_API] = "index config.json 'api' must be null or string",
        [IX_BAD_INDEX_VERSION] = "unsupported sparse index_version (expected 1)",
    };
    *out = (ScPkgIndexConfig){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    char *raw = nullptr;
    size_t len = 0;
    if (!read_file_bounded(config_path, &raw, &len, err, err_cap)) return false;
    Tree tree = {};
    bool parsed = tree_parse(view(raw, len), &tree, err, err_cap);
    free(raw);
    if (!parsed) return false;

    struct IxSpan template = {};
    enum IxStatus status = sc_index_core_config(tree_nodes(&tree), view(tree.bytes, tree.byte_count), allow_file_urls,
                                                &template);
    char *dl = copy_span(&tree, template);
    tree_free(&tree);
    if (status != IX_OK) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, formats[status], dl);
        free(dl);
        return false;
    }
    *out = (ScPkgIndexConfig){ .dl = dl, .index_version = 1 };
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
    static const char *const formats[] = {
        [IX_BAD_TEMPLATE] = "malformed 'dl' template in config.json",
        [IX_NO_ROOM] = "download URL too long",
        [IX_BAD_URL] = "expanded download URL contains forbidden characters or path traversal",
        [IX_URL_NOT_HTTPS] = "expanded download URL '%s' is not HTTPS",
    };
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (cfg == nullptr || cfg->dl == nullptr || pkg_name == nullptr || version == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid arguments to sparse index dl URL expansion");
        return false;
    }
    if (!sc_pkg_valid_name(pkg_name)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid package name '%s' for download URL substitution", pkg_name);
        return false;
    }
    if (!sc_index_core_is_version(bytes(version))) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid version '%s' for download URL substitution", version);
        return false;
    }
    if (!check_semver(version, err, err_cap)) return false;

    size_t len = 0;
    enum IxStatus status = sc_index_core_download_url(bytes(cfg->dl), bytes(pkg_name), bytes(version), allow_file_urls,
                                                      room(out_url, cap), &len);
    if (cap > 0) out_url[len] = '\0';
    if (status == IX_OK) return true;
    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, formats[status], out_url);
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

/* The tier is for IX_BAD_TIER. report_dep words the statuses of dependencies. */
static void report_entry(char *err, size_t cap, enum IxStatus status, const char *name, const char *version,
                         const char *tier) {
    static const char *const formats[] = {
        [IX_ENTRY_NOT_OBJECT] = "sparse index line must be a JSON object",
        [IX_WRONG_NAME] = "sparse index entry name mismatch (expected '%s')",
        [IX_BAD_VERSION] = "sparse index entry for '%s' has missing or invalid 'vers'",
        [IX_BAD_CHECKSUM] = "sparse index entry '%s %s' has invalid 'cksum'",
        [IX_BAD_TREE_CHECKSUM] = "sparse index entry '%s %s' has invalid 'tree_cksum'",
        [IX_NO_TIER] = "sparse index entry '%s %s' missing 'safety_tier'",
        [IX_BAD_MIN_COMPILER] = "invalid min_compiler in sparse index for '%s %s'",
        [IX_BAD_YANKED] = "invalid 'yanked' boolean in sparse index for '%s %s'",
        [IX_BAD_DEPS] = "invalid 'deps' array in sparse index for '%s %s'",
    };
    if (err == nullptr || cap == 0) return;
    if (status == IX_BAD_TIER) snprintf(err, cap, "invalid safety_tier '%s' in sparse index for '%s %s'", tier, name, version);
    else snprintf(err, cap, formats[status], name, version);
}

static void report_dep(char *err, size_t cap, enum IxStatus status, const ScPkgIndexEntry *entry) {
    sc_slice_c_uint8_t what = sc_index_core_dep_error(status);
    if (err != nullptr && cap > 0) {
        snprintf(err, cap, "%.*s in sparse index for '%s %s'", (int)what.len, (const char *)what.ptr, entry->name, entry->vers);
    }
}

/* Adds the dependency *at and moves *at to the next. */
static bool own_dep(const Tree *t, size_t *at, ScPkgIndexEntry *out, char *err, size_t err_cap) {
    struct IxDep dep = {};
    enum IxStatus status = sc_index_core_dep(tree_nodes(t), view(t->bytes, t->byte_count), at, &dep);
    if (status == IX_OK || status == IX_BAD_DEP_KIND) {
        ScPkgIndexDep *d = &out->deps[out->dep_count++];
        *d = (ScPkgIndexDep){ .name = copy_span(t, dep.name), .req = copy_span(t, dep.requirement),
                              .kind = dep.has_kind ? copy_span(t, dep.kind) : copy_string("normal") };
        if (!sc_pkg_valid_name(d->name)) status = IX_BAD_DEP;
        else if (!check_requirement(d->req, err, err_cap)) return false;
    }
    if (status == IX_OK) return true;
    report_dep(err, err_cap, status, out);
    return false;
}

static bool own_entry(const Tree *t, const char *name, ScPkgIndexEntry *out, char *err, size_t err_cap) {
    struct IxEntry e = {};
    enum IxStatus status = sc_index_core_entry(tree_nodes(t), view(t->bytes, t->byte_count), bytes(name), &e);
    *out = (ScPkgIndexEntry){ .name = copy_string(name), .vers = copy_span(t, e.version),
                              .min_compiler = e.has_min_compiler ? copy_span(t, e.min_compiler) : nullptr,
                              .safety_tier = (ScPkgSafety)e.tier, .yanked = e.yanked };
    copy_digest(out->cksum, t, e.checksum);
    copy_digest(out->tree_cksum, t, e.tree_checksum);
    /* The core got past a version it returns, so SemVer has the first say. */
    if (e.version.len > 0 && !check_semver(out->vers, err, err_cap)) return false;
    if (out->min_compiler != nullptr && !check_semver(out->min_compiler, err, err_cap)) return false;
    if (status != IX_OK) {
        char *tier = copy_span(t, e.tier_name);
        report_entry(err, err_cap, status, name, out->vers, tier);
        free(tier);
        return false;
    }
    if (e.dep_count == 0) return true;
    out->deps = allocate(e.dep_count, sizeof(*out->deps));
    size_t at = e.first_dep;
    for (size_t i = 0; i < e.dep_count; ++i) {
        if (!own_dep(t, &at, out, err, err_cap)) return false;
    }
    return true;
}

static bool parse_index_entry_line(sc_slice_c_uint8_t line, const char *name, ScPkgIndexEntry *out, char *err, size_t err_cap) {
    Tree tree = {};
    if (!tree_parse(line, &tree, err, err_cap)) return false;
    bool ok = own_entry(&tree, name, out, err, err_cap);
    tree_free(&tree);
    if (!ok) index_entry_destroy(out);
    return ok;
}

/* Adds an entry, or puts it in the place of one with the same version unless
 * that is an error. Takes the entry either way. */
static bool add_entry(ScPkgIndexPkg *pkg, size_t *cap, ScPkgIndexEntry entry, bool reject_duplicates, char *err, size_t err_cap) {
    for (size_t i = 0; i < pkg->count; ++i) {
        if (strcmp(pkg->entries[i].vers, entry.vers) != 0) continue;
        if (reject_duplicates) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "duplicate version '%s' for package '%s' in sparse index", entry.vers, entry.name);
            }
            index_entry_destroy(&entry);
            return false;
        }
        index_entry_destroy(&pkg->entries[i]);
        pkg->entries[i] = entry;
        return true;
    }
    if (pkg->count >= *cap) {
        *cap = *cap == 0 ? 8 : *cap * 2;
        ScPkgIndexEntry *entries = realloc(pkg->entries, *cap * sizeof(*entries));
        if (entries == nullptr) abort();
        pkg->entries = entries;
    }
    pkg->entries[pkg->count++] = entry;
    return true;
}

static bool parse_lines(const char *raw, size_t len, const char *pkg_name, bool reject_duplicates, ScPkgIndexPkg *out,
                        char *err, size_t err_cap) {
    struct IxLines lines = {};
    size_t cap = 0;
    for (;;) {
        struct IxSpan line = {};
        enum IxStatus status = sc_index_core_next_line(view(raw, len), out->count, &lines, &line);
        if (status == IX_NO_MORE_LINES) break;
        if (status != IX_OK) {
            if (err != nullptr && err_cap > 0) {
                if (status == IX_LONG_LINE) snprintf(err, err_cap, "sparse index line exceeds %zu-byte limit for '%s'", SC_JSON_MAX_LINE_BYTES, pkg_name);
                else snprintf(err, err_cap, "too many index entries for '%s'", pkg_name);
            }
            return false;
        }
        ScPkgIndexEntry entry = {};
        if (!parse_index_entry_line(view(raw + line.at, line.len), pkg_name, &entry, err, err_cap) ||
            !add_entry(out, &cap, entry, reject_duplicates, err, err_cap)) {
            return false;
        }
    }
    if (out->count > 0) return true;
    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "sparse index contains no versions for '%s'", pkg_name);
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
    bool ok = parse_lines(raw, len, pkg_name, reject_duplicates, out, err, err_cap);
    free(raw);
    if (!ok) sc_pkg_index_pkg_destroy(out);
    return ok;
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
    if (rn <= 0 || (size_t)rn >= sizeof(cache_rel)) return fail(err, err_cap, "index cache path too long");

    char cache_path[PATH_MAX];
    if (!ensure_index_file(cache_root, base_url, bucket, cache_rel, pkg_name,
                           allow_file_urls, refresh, cache_path, sizeof(cache_path), err, err_cap)) {
        return false;
    }
    return sc_pkg_index_parse_pkg_file(cache_path, pkg_name, false, out, err, err_cap);
}

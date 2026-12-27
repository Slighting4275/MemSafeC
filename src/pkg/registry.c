#define _XOPEN_SOURCE 700

#include "pkg/registry.h"
#include "pkg/cache.h"
#include "pkg/fetch.h"
#include "pkg/index.h"
#include "pkg/lockfile.h"
#include "pkg/manifest.h"
#include "pkg/semver.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static constexpr size_t SC_REG_MAX_PKGS = 8192;

static char *reg_strdup(const char *s) {
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    if (p == nullptr) abort();
    memcpy(p, s, n + 1);
    return p;
}

/* ==== Dynamic string builder with strict JSON and HTML escaping ==== */

typedef struct StrBuf {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

static void sb_reserve(StrBuf *sb, size_t add) {
    if (sb->len + add + 1 <= sb->cap) return;
    size_t nc = sb->cap == 0 ? 512 : sb->cap * 2;
    while (nc < sb->len + add + 1) nc *= 2;
    char *nd = realloc(sb->data, nc);
    if (nd == nullptr) abort();
    sb->data = nd;
    sb->cap = nc;
}

static void sb_append_n(StrBuf *sb, const char *s, size_t n) {
    if (n == 0) {
        if (sb->data == nullptr) {
            sb_reserve(sb, 1);
            sb->data[0] = '\0';
        }
        return;
    }
    sb_reserve(sb, n);
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

static void sb_append(StrBuf *sb, const char *s) {
    sb_append_n(sb, s, strlen(s));
}

static void sb_append_u64(StrBuf *sb, uint64_t v) {
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%llu", (unsigned long long)v);
    if (n > 0) sb_append_n(sb, buf, (size_t)n);
}

static void sb_append_json_str(StrBuf *sb, const char *s) {
    sb_append_n(sb, "\"", 1);
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; ++p) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', (char)*p };
            sb_append_n(sb, esc, 2);
        } else if (*p == '\n') sb_append(sb, "\\n");
        else if (*p == '\r') sb_append(sb, "\\r");
        else if (*p == '\t') sb_append(sb, "\\t");
        else if (*p < 0x20) {
            char u[7];
            snprintf(u, sizeof(u), "\\u%04x", (unsigned)*p);
            sb_append(sb, u);
        } else {
            char c = (char)*p;
            sb_append_n(sb, &c, 1);
        }
    }
    sb_append_n(sb, "\"", 1);
}

static void sb_append_html(StrBuf *sb, const char *s) {
    if (s == nullptr) return;
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; ++p) {
        switch (*p) {
        case '&':  sb_append(sb, "&amp;"); break;
        case '<':  sb_append(sb, "&lt;"); break;
        case '>':  sb_append(sb, "&gt;"); break;
        case '"':  sb_append(sb, "&quot;"); break;
        case '\'': sb_append(sb, "&#39;"); break;
        default: {
            char c = (char)*p;
            sb_append_n(sb, &c, 1);
            break;
        }
        }
    }
}

bool sc_pkg_html_escape(const char *src, char *dst, size_t dst_cap) {
    if (src == nullptr || dst == nullptr || dst_cap == 0) return false;
    StrBuf sb = {};
    sb_append_html(&sb, src);
    if (sb.len >= dst_cap) {
        free(sb.data);
        return false;
    }
    if (sb.len > 0) memcpy(dst, sb.data, sb.len);
    dst[sb.len] = '\0';
    free(sb.data);
    return true;
}

static bool write_atomic_file(const char *dst_path, const char *data, size_t len,
                              char *err, size_t err_cap) {
    const char *sl = strrchr(dst_path, '/');
    if (sl != nullptr && sl > dst_path) {
        char parent[PATH_MAX];
        size_t plen = (size_t)(sl - dst_path);
        if (plen >= sizeof(parent)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "parent path too long");
            return false;
        }
        memcpy(parent, dst_path, plen);
        parent[plen] = '\0';
        if (!sc_pkg_mkdir_p(parent, 0755, err, err_cap)) return false;
    }

    char tmp[PATH_MAX];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp.XXXXXX", dst_path);
    if (n <= 0 || (size_t)n >= sizeof(tmp)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "path too long for atomic write: '%s'", dst_path);
        return false;
    }
    int fd = mkstemp(tmp);
    if (fd < 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create temp file for '%s'", dst_path);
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
    if (ok) (void)chmod(tmp, 0644);
    if (!ok || rename(tmp, dst_path) != 0) {
        unlink(tmp);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot atomically publish '%s'", dst_path);
        return false;
    }
    return true;
}

static void append_index_entry_json(StrBuf *sb, const ScPkgIndexEntry *e) {
    sb_append(sb, "{\"name\":");
    sb_append_json_str(sb, e->name);
    sb_append(sb, ",\"vers\":");
    sb_append_json_str(sb, e->vers);
    sb_append(sb, ",\"deps\":[");
    for (size_t i = 0; i < e->dep_count; ++i) {
        if (i > 0) sb_append(sb, ",");
        sb_append(sb, "{\"name\":");
        sb_append_json_str(sb, e->deps[i].name);
        sb_append(sb, ",\"req\":");
        sb_append_json_str(sb, e->deps[i].req);
        sb_append(sb, ",\"kind\":");
        sb_append_json_str(sb, e->deps[i].kind != nullptr ? e->deps[i].kind : "normal");
        sb_append(sb, "}");
    }
    sb_append(sb, "],\"cksum\":");
    sb_append_json_str(sb, e->cksum);
    sb_append(sb, ",\"tree_cksum\":");
    if (e->tree_cksum[0] != '\0') sb_append_json_str(sb, e->tree_cksum);
    else sb_append(sb, "null");
    sb_append(sb, ",\"safety_tier\":");
    sb_append_json_str(sb, sc_pkg_safety_str(e->safety_tier));
    sb_append(sb, ",\"min_compiler\":");
    if (e->min_compiler != nullptr) sb_append_json_str(sb, e->min_compiler);
    else sb_append(sb, "null");
    sb_append(sb, ",\"yanked\":");
    sb_append(sb, e->yanked ? "true" : "false");
    sb_append(sb, "}");
}

static void append_manifest_entry_json(StrBuf *sb, const ScPkgManifest *m,
                                       const char archive_sha256[65],
                                       const char tree_sha256[65]) {
    size_t *order = m->dep_count > 0 ? malloc(m->dep_count * sizeof(*order)) : nullptr;
    if (m->dep_count > 0 && order == nullptr) abort();
    for (size_t i = 0; i < m->dep_count; ++i) order[i] = i;
    for (size_t a = 0; a < m->dep_count; ++a) {
        for (size_t b = a + 1; b < m->dep_count; ++b) {
            if (strcmp(m->deps[order[a]].name, m->deps[order[b]].name) > 0) {
                size_t t = order[a]; order[a] = order[b]; order[b] = t;
            }
        }
    }

    sb_append(sb, "{\"name\":");
    sb_append_json_str(sb, m->name);
    sb_append(sb, ",\"vers\":");
    sb_append_json_str(sb, m->version);
    sb_append(sb, ",\"deps\":[");
    bool first_dep = true;
    for (size_t i = 0; i < m->dep_count; ++i) {
        const ScPkgDep *d = &m->deps[order[i]];
        if (d->kind != SC_PKG_DEP_REGISTRY) continue;
        if (!first_dep) sb_append(sb, ",");
        first_dep = false;
        sb_append(sb, "{\"name\":");
        sb_append_json_str(sb, d->name);
        sb_append(sb, ",\"req\":");
        sb_append_json_str(sb, d->version_req);
        sb_append(sb, ",\"kind\":\"normal\"}");
    }
    free(order);
    sb_append(sb, "],\"cksum\":");
    sb_append_json_str(sb, archive_sha256);
    sb_append(sb, ",\"tree_cksum\":");
    sb_append_json_str(sb, tree_sha256);
    sb_append(sb, ",\"safety_tier\":");
    sb_append_json_str(sb, sc_pkg_safety_str(m->safety));
    sb_append(sb, ",\"min_compiler\":");
    if (m->min_compiler != nullptr) sb_append_json_str(sb, m->min_compiler);
    else sb_append(sb, "null");
    sb_append(sb, ",\"yanked\":false}");
}

/* ==== 1. registry-init ==== */

bool sc_pkg_registry_init(const char *index_dir,
                          const char *dl_template,
                          bool allow_file_urls,
                          char *err, size_t err_cap) {
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (index_dir == nullptr || index_dir[0] == '\0') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry-init requires an index directory");
        return false;
    }
    if (dl_template == nullptr || dl_template[0] == '\0') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry-init requires --dl <https-template>");
        return false;
    }

    /* Validate dl template using sc_pkg_index_dl_url with a dummy valid package. */
    ScPkgIndexConfig probe = { .dl = (char *)dl_template, .index_version = 1 };
    char test_url[PATH_MAX + 256];
    if (!sc_pkg_index_dl_url(&probe, "sample", "1.0.0", allow_file_urls, test_url, sizeof(test_url), err, err_cap)) {
        return false;
    }

    if (!sc_pkg_mkdir_p(index_dir, 0755, err, err_cap)) return false;

    char cfg_path[PATH_MAX];
    int cn = snprintf(cfg_path, sizeof(cfg_path), "%s/config.json", index_dir);
    if (cn <= 0 || (size_t)cn >= sizeof(cfg_path)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "config.json path too long");
        return false;
    }
    struct stat st;
    if (lstat(cfg_path, &st) == 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry already initialized ('%s' exists)", cfg_path);
        return false;
    }

    StrBuf sb = {};
    sb_append(&sb, "{\n  \"dl\": ");
    sb_append_json_str(&sb, dl_template);
    sb_append(&sb, ",\n  \"api\": null,\n  \"index_version\": 1\n}\n");

    bool ok = write_atomic_file(cfg_path, sb.data, sb.len, err, err_cap);
    free(sb.data);
    return ok;
}

/* ==== 2. registry-add ==== */

bool sc_pkg_registry_add(const char *index_dir,
                         const char *tar_gz_path,
                         bool allow_file_urls,
                         ScPkgCheckDirFn check_fn,
                         void *check_ctx,
                         char *out_name, size_t name_cap,
                         char *out_ver, size_t ver_cap,
                         char *out_bucket_path, size_t bucket_cap,
                         char *err, size_t err_cap) {
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    char canon_idx[PATH_MAX];
    if (realpath(index_dir, canon_idx) == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot resolve registry index directory '%s'", index_dir);
        return false;
    }
    char cfg_path[PATH_MAX];
    int cn = snprintf(cfg_path, sizeof(cfg_path), "%s/config.json", canon_idx);
    if (cn <= 0 || (size_t)cn >= sizeof(cfg_path)) return false;

    ScPkgIndexConfig cfg = {};
    if (!sc_pkg_index_parse_config_file(cfg_path, allow_file_urls, &cfg, err, err_cap)) {
        return false;
    }
    sc_pkg_index_config_destroy(&cfg);

    char archive_sha256[65] = {};
    if (!sc_pkg_sha256_file(tar_gz_path, archive_sha256, err, err_cap)) return false;

    /* Extract through fetch.c's strict streaming tar validator/extractor into an isolated temp dir. */
    char stage[] = "/tmp/sc_reg_add_XXXXXX";
    if (mkdtemp(stage) == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create temp staging directory for registry-add");
        return false;
    }

    char pkg_root[PATH_MAX];
    if (!sc_pkg_extract_tar_gz_validated(tar_gz_path, stage, pkg_root, sizeof(pkg_root), err, err_cap)) {
        sc_pkg_rm_rf(stage);
        return false;
    }

    ScPkgManifestOpts mopts = { .allow_file_urls = allow_file_urls };
    ScPkgManifest m = {};
    if (!sc_pkg_manifest_load(pkg_root, &mopts, &m, err, err_cap)) {
        sc_pkg_rm_rf(stage);
        return false;
    }

    for (size_t i = 0; i < m.dep_count; ++i) {
        if (m.deps[i].kind == SC_PKG_DEP_PATH) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "registry package '%s' cannot declare local path dependency '%s'",
                         m.name, m.deps[i].name);
            }
            sc_pkg_manifest_destroy(&m);
            sc_pkg_rm_rf(stage);
            return false;
        }
    }
    if (!sc_pkg_manifest_one_registry(&m, err, err_cap)) {
        sc_pkg_manifest_destroy(&m);
        sc_pkg_rm_rf(stage);
        return false;
    }

    char tree_sha256[65] = {};
    if (!sc_pkg_compute_tree_sha256(pkg_root, &m, tree_sha256, err, err_cap)) {
        sc_pkg_manifest_destroy(&m);
        sc_pkg_rm_rf(stage);
        return false;
    }

    /* Check duplicate (name, version) BEFORE compiling so immutable violations fail fast. */
    char bucket_rel[128], bucket_full[PATH_MAX];
    if (!sc_pkg_index_bucket_path(m.name, bucket_rel, sizeof(bucket_rel), err, err_cap)) {
        sc_pkg_manifest_destroy(&m);
        sc_pkg_rm_rf(stage);
        return false;
    }
    int bn = snprintf(bucket_full, sizeof(bucket_full), "%s/%s", canon_idx, bucket_rel);
    if (bn <= 0 || (size_t)bn >= sizeof(bucket_full)) {
        sc_pkg_manifest_destroy(&m);
        sc_pkg_rm_rf(stage);
        return false;
    }

    ScPkgIndexPkg existing = {};
    bool have_existing = false;
    struct stat st;
    if (lstat(bucket_full, &st) == 0) {
        if (!S_ISREG(st.st_mode)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "bucket path '%s' is not a regular file", bucket_full);
            sc_pkg_manifest_destroy(&m);
            sc_pkg_rm_rf(stage);
            return false;
        }
        if (!sc_pkg_index_parse_pkg_file(bucket_full, m.name, true, &existing, err, err_cap)) {
            sc_pkg_manifest_destroy(&m);
            sc_pkg_rm_rf(stage);
            return false;
        }
        have_existing = true;
        for (size_t i = 0; i < existing.count; ++i) {
            if (strcmp(existing.entries[i].vers, m.version) == 0) {
                if (err != nullptr && err_cap > 0) {
                    snprintf(err, err_cap, "duplicate release '%s %s' already exists in registry (releases are immutable)",
                             m.name, m.version);
                }
                sc_pkg_index_pkg_destroy(&existing);
                sc_pkg_manifest_destroy(&m);
                sc_pkg_rm_rf(stage);
                return false;
            }
        }
    }

    /* Compile/check the extracted package via safec23 (`pkg check`), resolving
     * registry dependencies against this target index directory. */
    if (check_fn != nullptr) {
        const char *prev_env = getenv("SAFEC23_REGISTRY_URL");
        char *saved_env = prev_env != nullptr ? reg_strdup(prev_env) : nullptr;
        char local_reg[PATH_MAX + 24];
        snprintf(local_reg, sizeof(local_reg), "sparse+file://%s", canon_idx);
        (void)setenv("SAFEC23_REGISTRY_URL", local_reg, 1);

        bool chk_ok = check_fn(pkg_root, true, check_ctx, err, err_cap);

        if (saved_env != nullptr) {
            (void)setenv("SAFEC23_REGISTRY_URL", saved_env, 1);
            free(saved_env);
        } else {
            unsetenv("SAFEC23_REGISTRY_URL");
        }

        if (!chk_ok) {
            if (have_existing) sc_pkg_index_pkg_destroy(&existing);
            sc_pkg_manifest_destroy(&m);
            sc_pkg_rm_rf(stage);
            return false;
        }
    }

    /* Atomically write existing entries + newly appended canonical NDJSON line. */
    StrBuf sb = {};
    if (have_existing) {
        for (size_t i = 0; i < existing.count; ++i) {
            append_index_entry_json(&sb, &existing.entries[i]);
            sb_append(&sb, "\n");
        }
        sc_pkg_index_pkg_destroy(&existing);
    }
    append_manifest_entry_json(&sb, &m, archive_sha256, tree_sha256);
    sb_append(&sb, "\n");

    bool wrote = write_atomic_file(bucket_full, sb.data, sb.len, err, err_cap);
    free(sb.data);

    if (wrote) {
        if (out_name != nullptr && name_cap > 0) snprintf(out_name, name_cap, "%s", m.name);
        if (out_ver != nullptr && ver_cap > 0) snprintf(out_ver, ver_cap, "%s", m.version);
        if (out_bucket_path != nullptr && bucket_cap > 0) snprintf(out_bucket_path, bucket_cap, "%s", bucket_full);
    }

    sc_pkg_manifest_destroy(&m);
    sc_pkg_rm_rf(stage);
    return wrote;
}

/* ==== 3. registry-yank ==== */

bool sc_pkg_registry_yank(const char *index_dir,
                          const char *pkg_name,
                          const char *version,
                          bool undo,
                          bool allow_file_urls,
                          char *err, size_t err_cap) {
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (!sc_pkg_valid_name(pkg_name)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid package name '%s'", pkg_name ? pkg_name : "");
        return false;
    }
    ScSemver sv = {};
    if (!sc_semver_parse(version, &sv, err, err_cap)) return false;
    sc_semver_destroy(&sv);

    char canon_idx[PATH_MAX];
    if (realpath(index_dir, canon_idx) == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot resolve registry index directory '%s'", index_dir);
        return false;
    }
    char cfg_path[PATH_MAX];
    int cn = snprintf(cfg_path, sizeof(cfg_path), "%s/config.json", canon_idx);
    if (cn <= 0 || (size_t)cn >= sizeof(cfg_path)) return false;
    ScPkgIndexConfig cfg = {};
    if (!sc_pkg_index_parse_config_file(cfg_path, allow_file_urls, &cfg, err, err_cap)) return false;
    sc_pkg_index_config_destroy(&cfg);

    char bucket_rel[128], bucket_full[PATH_MAX];
    if (!sc_pkg_index_bucket_path(pkg_name, bucket_rel, sizeof(bucket_rel), err, err_cap)) return false;
    int bn = snprintf(bucket_full, sizeof(bucket_full), "%s/%s", canon_idx, bucket_rel);
    if (bn <= 0 || (size_t)bn >= sizeof(bucket_full)) return false;

    ScPkgIndexPkg ipkg = {};
    if (!sc_pkg_index_parse_pkg_file(bucket_full, pkg_name, true, &ipkg, err, err_cap)) return false;

    bool found = false;
    for (size_t i = 0; i < ipkg.count; ++i) {
        if (strcmp(ipkg.entries[i].vers, version) == 0) {
            ipkg.entries[i].yanked = !undo;
            found = true;
            break;
        }
    }
    if (!found) {
        sc_pkg_index_pkg_destroy(&ipkg);
        if (err != nullptr && err_cap > 0) {
            snprintf(err, err_cap, "version '%s %s' not found in registry index", pkg_name, version);
        }
        return false;
    }

    StrBuf sb = {};
    for (size_t i = 0; i < ipkg.count; ++i) {
        append_index_entry_json(&sb, &ipkg.entries[i]);
        sb_append(&sb, "\n");
    }
    sc_pkg_index_pkg_destroy(&ipkg);

    bool ok = write_atomic_file(bucket_full, sb.data, sb.len, err, err_cap);
    free(sb.data);
    return ok;
}

/* ==== Shared index directory scanner ==== */

typedef struct BucketFile {
    char *rel_path;
    char *full_path;
    char *pkg_name;
} BucketFile;

typedef struct BucketList {
    BucketFile *items;
    size_t count;
    size_t cap;
} BucketList;

static void bucket_list_destroy(BucketList *bl) {
    for (size_t i = 0; i < bl->count; ++i) {
        free(bl->items[i].rel_path);
        free(bl->items[i].full_path);
        free(bl->items[i].pkg_name);
    }
    free(bl->items);
    *bl = (BucketList){};
}

static int cmp_bucket_file(const void *a, const void *b) {
    const BucketFile *ba = (const BucketFile *)a;
    const BucketFile *bb = (const BucketFile *)b;
    return strcmp(ba->pkg_name, bb->pkg_name);
}

static bool scan_index_dir(const char *root_dir, const char *rel_prefix, size_t depth,
                           BucketList *out, char *err, size_t err_cap) {
    if (depth > 4) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry bucket nesting too deep at '%s'", rel_prefix);
        return false;
    }
    char dir_path[PATH_MAX];
    if (rel_prefix[0] == '\0') {
        snprintf(dir_path, sizeof(dir_path), "%s", root_dir);
    } else {
        int n = snprintf(dir_path, sizeof(dir_path), "%s/%s", root_dir, rel_prefix);
        if (n <= 0 || (size_t)n >= sizeof(dir_path)) return false;
    }

    DIR *d = opendir(dir_path);
    if (d == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot open registry directory '%s'", dir_path);
        return false;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != nullptr) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        /* Allow .git metadata dir at repository root only. */
        if (depth == 0 && strcmp(ent->d_name, ".git") == 0) continue;

        char child_rel[PATH_MAX], child_full[PATH_MAX];
        int rn = rel_prefix[0] == '\0'
                     ? snprintf(child_rel, sizeof(child_rel), "%s", ent->d_name)
                     : snprintf(child_rel, sizeof(child_rel), "%s/%s", rel_prefix, ent->d_name);
        int fn = snprintf(child_full, sizeof(child_full), "%s/%s", root_dir, child_rel);
        if (rn <= 0 || (size_t)rn >= sizeof(child_rel) || fn <= 0 || (size_t)fn >= sizeof(child_full)) {
            closedir(d);
            return false;
        }
        struct stat st;
        if (lstat(child_full, &st) != 0) {
            closedir(d);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot stat '%s'", child_rel);
            return false;
        }
        if (S_ISLNK(st.st_mode)) {
            closedir(d);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "symlink forbidden in sparse registry: '%s'", child_rel);
            return false;
        }
        if (S_ISDIR(st.st_mode)) {
            if (!scan_index_dir(root_dir, child_rel, depth + 1, out, err, err_cap)) {
                closedir(d);
                return false;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (depth == 0 && strcmp(ent->d_name, "config.json") == 0) continue;
            if (!sc_pkg_valid_name(ent->d_name)) {
                closedir(d);
                if (err != nullptr && err_cap > 0) {
                    snprintf(err, err_cap, "invalid package bucket file '%s' in sparse registry", child_rel);
                }
                return false;
            }
            char expected[128];
            if (!sc_pkg_index_bucket_path(ent->d_name, expected, sizeof(expected), err, err_cap) ||
                strcmp(child_rel, expected) != 0) {
                closedir(d);
                if (err != nullptr && err_cap > 0) {
                    snprintf(err, err_cap, "misplaced bucket file '%s' (expected '%s')", child_rel, expected);
                }
                return false;
            }
            if (out->count >= SC_REG_MAX_PKGS) {
                closedir(d);
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry package count exceeds limit (%zu)", SC_REG_MAX_PKGS);
                return false;
            }
            if (out->count >= out->cap) {
                size_t nc = out->cap == 0 ? 32 : out->cap * 2;
                BucketFile *ni = realloc(out->items, nc * sizeof(*ni));
                if (ni == nullptr) abort();
                out->items = ni;
                out->cap = nc;
            }
            out->items[out->count++] = (BucketFile){
                .rel_path = reg_strdup(child_rel),
                .full_path = reg_strdup(child_full),
                .pkg_name = reg_strdup(ent->d_name),
            };
        } else {
            closedir(d);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "non-regular file forbidden in sparse registry: '%s'", child_rel);
            return false;
        }
    }
    closedir(d);
    return true;
}

/* ==== 4. registry-verify ==== */

/* Whether the index lists exactly the registry dependencies of the packed manifest, with
 * the same requirements. `registry-add` copies their text, so that must be the same too.
 * A 'url' dependency has no place in the index. */
static bool same_dependencies(const ScPkgManifest *m, const ScPkgIndexEntry *ent, char *err, size_t err_cap) {
    char why[512] = "";
    size_t listed = 0;
    for (size_t i = 0; i < m->dep_count && why[0] == '\0'; ++i) {
        const ScPkgDep *dep = &m->deps[i];
        if (dep->kind == SC_PKG_DEP_PATH) {
            snprintf(why, sizeof(why), "the manifest declares local path dependency '%s'", dep->name);
        }
        if (dep->kind != SC_PKG_DEP_REGISTRY) continue;
        ++listed;
        const ScPkgIndexDep *found = nullptr;
        for (size_t k = 0; k < ent->dep_count && found == nullptr; ++k) {
            if (strcmp(ent->deps[k].name, dep->name) == 0) found = &ent->deps[k];
        }
        if (found == nullptr) {
            snprintf(why, sizeof(why), "the index omits '%s', which the manifest requires as '%s'", dep->name, dep->version_req);
        } else if (strcmp(found->req, dep->version_req) != 0) {
            snprintf(why, sizeof(why), "the index requires '%s' as '%s', but the manifest as '%s'",
                     dep->name, found->req, dep->version_req);
        } else if (strcmp(found->kind, "normal") != 0) {
            snprintf(why, sizeof(why), "the index lists '%s' with kind '%s', but the package needs it", dep->name, found->kind);
        }
    }
    for (size_t k = 0; k < ent->dep_count && why[0] == '\0'; ++k) {
        bool found = false;
        for (size_t i = 0; i < m->dep_count && !found; ++i) {
            found = m->deps[i].kind == SC_PKG_DEP_REGISTRY && strcmp(m->deps[i].name, ent->deps[k].name) == 0;
        }
        if (!found) snprintf(why, sizeof(why), "the index adds '%s', which the manifest does not require from a registry", ent->deps[k].name);
    }
    /* Names in a manifest are unique, so what is left is a name that the index has twice. */
    if (why[0] == '\0' && listed != ent->dep_count) snprintf(why, sizeof(why), "the index lists a dependency more than once");
    if (why[0] == '\0') return true;
    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "dependency mismatch for '%s %s': %s", ent->name, ent->vers, why);
    return false;
}

bool sc_pkg_registry_verify(const char *index_dir,
                            const char *tarballs_dir,
                            bool allow_file_urls,
                            ScPkgRegistryVerifyStats *out_stats,
                            char *err, size_t err_cap) {
    if (out_stats != nullptr) *out_stats = (ScPkgRegistryVerifyStats){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    char canon_idx[PATH_MAX];
    if (realpath(index_dir, canon_idx) == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot resolve registry index directory '%s'", index_dir);
        return false;
    }
    char canon_tb[PATH_MAX] = {};
    if (tarballs_dir != nullptr && tarballs_dir[0] != '\0') {
        if (realpath(tarballs_dir, canon_tb) == nullptr) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot resolve tarballs directory '%s'", tarballs_dir);
            return false;
        }
    }

    char cfg_path[PATH_MAX];
    int cn = snprintf(cfg_path, sizeof(cfg_path), "%s/config.json", canon_idx);
    if (cn <= 0 || (size_t)cn >= sizeof(cfg_path)) return false;

    ScPkgIndexConfig cfg = {};
    if (!sc_pkg_index_parse_config_file(cfg_path, allow_file_urls, &cfg, err, err_cap)) return false;

    BucketList buckets = {};
    if (!scan_index_dir(canon_idx, "", 0, &buckets, err, err_cap)) {
        sc_pkg_index_config_destroy(&cfg);
        bucket_list_destroy(&buckets);
        return false;
    }
    qsort(buckets.items, buckets.count, sizeof(*buckets.items), cmp_bucket_file);

    ScPkgRegistryVerifyStats stats = { .package_count = buckets.count };

    for (size_t i = 0; i < buckets.count; ++i) {
        ScPkgIndexPkg ipkg = {};
        if (!sc_pkg_index_parse_pkg_file(buckets.items[i].full_path, buckets.items[i].pkg_name,
                                         true, &ipkg, err, err_cap)) {
            sc_pkg_index_config_destroy(&cfg);
            bucket_list_destroy(&buckets);
            return false;
        }

        for (size_t e = 0; e < ipkg.count; ++e) {
            const ScPkgIndexEntry *ent = &ipkg.entries[e];
            stats.version_count++;

            char dl_url[PATH_MAX + 256];
            if (!sc_pkg_index_dl_url(&cfg, ent->name, ent->vers, allow_file_urls,
                                     dl_url, sizeof(dl_url), err, err_cap)) {
                sc_pkg_index_pkg_destroy(&ipkg);
                sc_pkg_index_config_destroy(&cfg);
                bucket_list_destroy(&buckets);
                return false;
            }

            if (canon_tb[0] != '\0') {
                char tb_path[PATH_MAX];
                struct stat st;
                int tn = snprintf(tb_path, sizeof(tb_path), "%s/%s/%s/%s-%s.tar.gz",
                                  canon_tb, ent->name, ent->vers, ent->name, ent->vers);
                bool found_tb = (tn > 0 && (size_t)tn < sizeof(tb_path) &&
                                 lstat(tb_path, &st) == 0 && S_ISREG(st.st_mode));
                if (!found_tb) {
                    tn = snprintf(tb_path, sizeof(tb_path), "%s/%s-%s.tar.gz",
                                  canon_tb, ent->name, ent->vers);
                    found_tb = (tn > 0 && (size_t)tn < sizeof(tb_path) &&
                                lstat(tb_path, &st) == 0 && S_ISREG(st.st_mode));
                }
                if (!found_tb) {
                    if (err != nullptr && err_cap > 0) {
                        snprintf(err, err_cap, "missing or non-regular tarball '%s-%s.tar.gz' in '%s'",
                                 ent->name, ent->vers, canon_tb);
                    }
                    sc_pkg_index_pkg_destroy(&ipkg);
                    sc_pkg_index_config_destroy(&cfg);
                    bucket_list_destroy(&buckets);
                    return false;
                }

                char actual_sha[65] = {};
                if (!sc_pkg_sha256_file(tb_path, actual_sha, err, err_cap)) {
                    sc_pkg_index_pkg_destroy(&ipkg);
                    sc_pkg_index_config_destroy(&cfg);
                    bucket_list_destroy(&buckets);
                    return false;
                }
                if (strcmp(actual_sha, ent->cksum) != 0) {
                    if (err != nullptr && err_cap > 0) {
                        snprintf(err, err_cap, "archive_sha256 mismatch for '%s %s': index %s vs tarball %s",
                                 ent->name, ent->vers, ent->cksum, actual_sha);
                    }
                    sc_pkg_index_pkg_destroy(&ipkg);
                    sc_pkg_index_config_destroy(&cfg);
                    bucket_list_destroy(&buckets);
                    return false;
                }

                char stage[] = "/tmp/sc_reg_ver_XXXXXX";
                if (mkdtemp(stage) == nullptr) {
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create temp staging dir for verification");
                    sc_pkg_index_pkg_destroy(&ipkg);
                    sc_pkg_index_config_destroy(&cfg);
                    bucket_list_destroy(&buckets);
                    return false;
                }
                char pkg_root[PATH_MAX];
                if (!sc_pkg_extract_tar_gz_validated(tb_path, stage, pkg_root, sizeof(pkg_root), err, err_cap)) {
                    sc_pkg_rm_rf(stage);
                    sc_pkg_index_pkg_destroy(&ipkg);
                    sc_pkg_index_config_destroy(&cfg);
                    bucket_list_destroy(&buckets);
                    return false;
                }

                ScPkgManifestOpts mopts = { .allow_file_urls = allow_file_urls };
                ScPkgManifest m = {};
                if (!sc_pkg_manifest_load(pkg_root, &mopts, &m, err, err_cap)) {
                    sc_pkg_rm_rf(stage);
                    sc_pkg_index_pkg_destroy(&ipkg);
                    sc_pkg_index_config_destroy(&cfg);
                    bucket_list_destroy(&buckets);
                    return false;
                }
                bool id_ok = (strcmp(m.name, ent->name) == 0 &&
                              strcmp(m.version, ent->vers) == 0 &&
                              m.safety == ent->safety_tier);
                if (!id_ok) {
                    if (err != nullptr && err_cap > 0) {
                        snprintf(err, err_cap, "manifest metadata mismatch in '%s-%s.tar.gz' (got %s %s [%s])",
                                 ent->name, ent->vers, m.name, m.version, sc_pkg_safety_str(m.safety));
                    }
                    sc_pkg_manifest_destroy(&m);
                    sc_pkg_rm_rf(stage);
                    sc_pkg_index_pkg_destroy(&ipkg);
                    sc_pkg_index_config_destroy(&cfg);
                    bucket_list_destroy(&buckets);
                    return false;
                }
                if (!sc_pkg_manifest_one_registry(&m, err, err_cap) || !same_dependencies(&m, ent, err, err_cap)) {
                    sc_pkg_manifest_destroy(&m);
                    sc_pkg_rm_rf(stage);
                    sc_pkg_index_pkg_destroy(&ipkg);
                    sc_pkg_index_config_destroy(&cfg);
                    bucket_list_destroy(&buckets);
                    return false;
                }
                if (ent->tree_cksum[0] != '\0') {
                    char actual_tree[65] = {};
                    if (!sc_pkg_compute_tree_sha256(pkg_root, &m, actual_tree, err, err_cap) ||
                        strcmp(actual_tree, ent->tree_cksum) != 0) {
                        if (err != nullptr && err_cap > 0 && err[0] == '\0') {
                            snprintf(err, err_cap, "tree_cksum mismatch for '%s %s': index %s vs extracted %s",
                                     ent->name, ent->vers, ent->tree_cksum, actual_tree);
                        }
                        sc_pkg_manifest_destroy(&m);
                        sc_pkg_rm_rf(stage);
                        sc_pkg_index_pkg_destroy(&ipkg);
                        sc_pkg_index_config_destroy(&cfg);
                        bucket_list_destroy(&buckets);
                        return false;
                    }
                }
                sc_pkg_manifest_destroy(&m);
                sc_pkg_rm_rf(stage);
                stats.tarball_count++;
            }
        }
        sc_pkg_index_pkg_destroy(&ipkg);
    }

    sc_pkg_index_config_destroy(&cfg);
    bucket_list_destroy(&buckets);
    if (out_stats != nullptr) *out_stats = stats;
    return true;
}

/* ==== 5. registry-site (self-contained static HTML + JSON web catalog) ==== */

typedef struct RevDep {
    const char *pkg_name;
    const char *req;
} RevDep;

typedef struct SitePkg {
    char *name;
    ScPkgIndexPkg ipkg; /* entries sorted descending by SemVer 2.0.0 */
    size_t latest_idx;  /* highest non-yanked version, or 0 if all yanked */
    bool all_yanked;
    RevDep *rev_deps;
    size_t rev_dep_count;
} SitePkg;

static bool site_pkg_exists(const SitePkg *pkgs, size_t count, const char *name) {
    for (size_t i = 0; i < count; ++i) {
        if (strcmp(pkgs[i].name, name) == 0) return true;
    }
    return false;
}

static bool sort_pkg_entries_desc(ScPkgIndexPkg *ipkg, char *err, size_t err_cap) {
    if (ipkg->count <= 1) return true;
    ScSemver *sv = calloc(ipkg->count, sizeof(*sv));
    if (sv == nullptr) abort();
    for (size_t i = 0; i < ipkg->count; ++i) {
        if (!sc_semver_parse(ipkg->entries[i].vers, &sv[i], err, err_cap)) {
            for (size_t k = 0; k < i; ++k) sc_semver_destroy(&sv[k]);
            free(sv);
            return false;
        }
    }
    for (size_t i = 0; i < ipkg->count; ++i) {
        for (size_t j = i + 1; j < ipkg->count; ++j) {
            if (sc_semver_cmp(&sv[i], &sv[j]) < 0) {
                ScSemver ts = sv[i]; sv[i] = sv[j]; sv[j] = ts;
                ScPkgIndexEntry te = ipkg->entries[i]; ipkg->entries[i] = ipkg->entries[j]; ipkg->entries[j] = te;
            }
        }
    }
    for (size_t i = 0; i < ipkg->count; ++i) sc_semver_destroy(&sv[i]);
    free(sv);
    return true;
}

static const char SITE_CSS[] =
    ":root{--bg:#ffffff;--fg:#111827;--muted:#4b5563;--card:#f9fafb;--border:#d1d5db;"
    "--accent:#1d4ed8;--pure-bg:#dcfce7;--pure-fg:#166534;--filc-bg:#fef3c7;--filc-fg:#92400e;"
    "--yank-bg:#fee2e2;--yank-fg:#991b1b;--code-bg:#f3f4f6;}\n"
    "@media(prefers-color-scheme:dark){:root{--bg:#0f172a;--fg:#f1f5f9;--muted:#94a3b8;"
    "--card:#1e293b;--border:#334155;--accent:#60a5fa;--pure-bg:#064e3b;--pure-fg:#a7f3d0;"
    "--filc-bg:#78350f;--filc-fg:#fde68a;--yank-bg:#7f1d1d;--yank-fg:#fecaca;--code-bg:#0b1120;}}\n"
    "*{box-sizing:border-box;}body{margin:0;background:var(--bg);color:var(--fg);"
    "font:15px/1.55 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;}\n"
    "main{max-width:1040px;margin:0 auto;padding:2rem 1.25rem 3.5rem;}\n"
    "a{color:var(--accent);text-decoration:none;}a:hover{text-decoration:underline;}\n"
    "header{border-bottom:1px solid var(--border);padding-bottom:1rem;margin-bottom:1.5rem;}\n"
    "h1{margin:0 0 .35rem;font-size:1.75rem;}h2{margin:1.75rem 0 .75rem;font-size:1.2rem;}\n"
    ".muted{color:var(--muted);font-size:.92rem;}\n"
    ".stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(160px,1fr));gap:.75rem;margin:1rem 0 1.5rem;}\n"
    ".stat{background:var(--card);border:1px solid var(--border);border-radius:8px;padding:.75rem 1rem;}\n"
    ".stat strong{display:block;font-size:1.35rem;}\n"
    ".controls{display:flex;flex-wrap:wrap;gap:.65rem;margin-bottom:1.25rem;align-items:center;}\n"
    "input[type=search],select{background:var(--card);color:var(--fg);border:1px solid var(--border);"
    "border-radius:6px;padding:.5rem .75rem;font:inherit;}\n"
    "input[type=search]{flex:1 1 240px;}\n"
    ".pkg-list{list-style:none;padding:0;margin:0;display:grid;gap:.65rem;}\n"
    ".pkg-card{background:var(--card);border:1px solid var(--border);border-radius:8px;padding:.85rem 1rem;"
    "display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:.5rem;}\n"
    ".pkg-title{font-weight:600;font-size:1.05rem;}\n"
    ".badge{display:inline-block;padding:.12rem .5rem;border-radius:999px;font-size:.78rem;font-weight:600;}\n"
    ".badge-pure{background:var(--pure-bg);color:var(--pure-fg);}\n"
    ".badge-filc{background:var(--filc-bg);color:var(--filc-fg);}\n"
    ".badge-yanked{background:var(--yank-bg);color:var(--yank-fg);}\n"
    "pre,code{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;}\n"
    "pre{background:var(--code-bg);border:1px solid var(--border);border-radius:6px;padding:.75rem 1rem;overflow-x:auto;}\n"
    "code{font-size:.88em;}\n"
    "table{width:100%;border-collapse:collapse;font-size:.9rem;}\n"
    "th,td{text-align:left;padding:.55rem .65rem;border-bottom:1px solid var(--border);vertical-align:top;}\n"
    "th{background:var(--card);font-weight:600;}\n"
    ".table-wrap{overflow-x:auto;border:1px solid var(--border);border-radius:8px;}\n"
    ".digest{font-size:.78rem;word-break:break-all;}\n"
    ".pill-list{list-style:none;padding:0;margin:.4rem 0;display:flex;flex-wrap:wrap;gap:.5rem;}\n"
    ".pill-list li{background:var(--card);border:1px solid var(--border);border-radius:6px;padding:.25rem .6rem;font-size:.9rem;}\n"
    ".banner-warn{background:var(--yank-bg);color:var(--yank-fg);border-radius:6px;padding:.65rem .9rem;margin:.75rem 0;font-weight:600;}\n";

static bool emit_site_index_html(const char *site_dir,
                                 const ScPkgIndexConfig *cfg,
                                 const SitePkg *pkgs, size_t pkg_count,
                                 size_t total_versions,
                                 size_t pure_pkgs, size_t filc_pkgs,
                                 char *err, size_t err_cap) {
    StrBuf sb = {};
    sb_append(&sb,
        "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n"
        "<meta charset=\"utf-8\">\n"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
        "<title>Bulkheads - MemSafeC Package Registry</title>\n"
        "<link rel=\"stylesheet\" href=\"style.css\">\n"
        "</head>\n<body>\n<main>\n<header>\n"
        "<h1>Bulkheads - MemSafeC Package Registry</h1>\n"
        "<p class=\"muted\">Static sparse index catalog &middot; <code>dl</code> template: <code>");
    sb_append_html(&sb, cfg->dl);
    sb_append(&sb,
        "</code> &middot; <a href=\"registry-summary.json\">registry-summary.json</a>"
        " &middot; <a href=\"search-index.json\">search-index.json</a></p>\n"
        "</header>\n<section class=\"stats\">\n"
        "<div class=\"stat\"><span class=\"muted\">Packages</span><strong>");
    sb_append_u64(&sb, pkg_count);
    sb_append(&sb, "</strong></div>\n<div class=\"stat\"><span class=\"muted\">Versions</span><strong>");
    sb_append_u64(&sb, total_versions);
    sb_append(&sb, "</strong></div>\n<div class=\"stat\"><span class=\"muted\">Pure Safe C23</span><strong>");
    sb_append_u64(&sb, pure_pkgs);
    sb_append(&sb, "</strong></div>\n<div class=\"stat\"><span class=\"muted\">Fil-C C Bridge</span><strong>");
    sb_append_u64(&sb, filc_pkgs);
    sb_append(&sb,
        "</strong></div>\n</section>\n"
        "<section class=\"controls\" aria-label=\"Filter packages\">\n"
        "<input id=\"q\" type=\"search\" placeholder=\"Filter packages by name...\" aria-label=\"Search packages\">\n"
        "<select id=\"tier\" aria-label=\"Safety tier filter\">\n"
        "<option value=\"all\">All tiers</option>\n"
        "<option value=\"pure\">pure only</option>\n"
        "<option value=\"filc-c\">filc-c only</option>\n"
        "</select>\n"
        "<select id=\"yanked\" aria-label=\"Yanked filter\">\n"
        "<option value=\"all\">All statuses</option>\n"
        "<option value=\"active\">Active only</option>\n"
        "<option value=\"yanked\">Yanked only</option>\n"
        "</select>\n"
        "</section>\n"
        "<ul id=\"catalog\" class=\"pkg-list\">\n");

    for (size_t i = 0; i < pkg_count; ++i) {
        const SitePkg *sp = &pkgs[i];
        const ScPkgIndexEntry *lat = &sp->ipkg.entries[sp->latest_idx];
        sb_append(&sb, "<li class=\"pkg-card\"><div><a class=\"pkg-title\" href=\"pkg/");
        sb_append_html(&sb, sp->name);
        sb_append(&sb, "/index.html\">");
        sb_append_html(&sb, sp->name);
        sb_append(&sb, "</a> <span class=\"muted\">v");
        sb_append_html(&sb, lat->vers);
        sb_append(&sb, "</span></div><div>");
        if (lat->safety_tier == SC_PKG_SAFETY_PURE) {
            sb_append(&sb, "<span class=\"badge badge-pure\">pure</span> ");
        } else {
            sb_append(&sb, "<span class=\"badge badge-filc\">filc-c</span> ");
        }
        if (sp->all_yanked || lat->yanked) {
            sb_append(&sb, "<span class=\"badge badge-yanked\">yanked</span> ");
        }
        sb_append(&sb, "<span class=\"muted\">");
        sb_append_u64(&sb, sp->ipkg.count);
        sb_append(&sb, sp->ipkg.count == 1 ? " version" : " versions");
        sb_append(&sb, "</span></div></li>\n");
    }

    sb_append(&sb,
        "</ul>\n"
        "<script>\n"
        "(function(){\n"
        "  var list=document.getElementById('catalog');\n"
        "  var q=document.getElementById('q');\n"
        "  var tier=document.getElementById('tier');\n"
        "  var yanked=document.getElementById('yanked');\n"
        "  var items=[];\n"
        "  function badge(text,cls){var s=document.createElement('span');s.className='badge '+cls;s.textContent=text;return s;}\n"
        "  function render(){\n"
        "    var needle=q.value.trim().toLowerCase();\n"
        "    var tv=tier.value, yv=yanked.value;\n"
        "    list.textContent='';\n"
        "    items.forEach(function(p){\n"
        "      if(needle && p.name.toLowerCase().indexOf(needle)===-1) return;\n"
        "      if(tv!=='all' && p.safety_tier!==tv) return;\n"
        "      if(yv==='active' && p.all_yanked) return;\n"
        "      if(yv==='yanked' && !p.has_yanked && !p.all_yanked) return;\n"
        "      var li=document.createElement('li');li.className='pkg-card';\n"
        "      var left=document.createElement('div');\n"
        "      var a=document.createElement('a');a.className='pkg-title';\n"
        "      a.href='pkg/'+encodeURIComponent(p.name)+'/index.html';a.textContent=p.name;\n"
        "      var ver=document.createElement('span');ver.className='muted';ver.textContent=' v'+p.latest;\n"
        "      left.appendChild(a);left.appendChild(ver);\n"
        "      var right=document.createElement('div');\n"
        "      right.appendChild(badge(p.safety_tier,p.safety_tier==='pure'?'badge-pure':'badge-filc'));\n"
        "      right.appendChild(document.createTextNode(' '));\n"
        "      if(p.all_yanked){right.appendChild(badge('yanked','badge-yanked'));right.appendChild(document.createTextNode(' '));}\n"
        "      var vc=document.createElement('span');vc.className='muted';\n"
        "      vc.textContent=p.versions+(p.versions===1?' version':' versions');\n"
        "      right.appendChild(vc);\n"
        "      li.appendChild(left);li.appendChild(right);list.appendChild(li);\n"
        "    });\n"
        "  }\n"
        "  fetch('search-index.json').then(function(r){return r.json();}).then(function(d){\n"
        "    items=d;q.addEventListener('input',render);tier.addEventListener('change',render);yanked.addEventListener('change',render);\n"
        "  }).catch(function(){});\n"
        "})();\n"
        "</script>\n</main>\n</body>\n</html>\n");

    char path[PATH_MAX];
    int pn = snprintf(path, sizeof(path), "%s/index.html", site_dir);
    bool ok = (pn > 0 && (size_t)pn < sizeof(path)) &&
              write_atomic_file(path, sb.data, sb.len, err, err_cap);
    free(sb.data);
    return ok;
}

static bool emit_site_pkg_html(const char *site_dir,
                               const SitePkg *pkgs, size_t pkg_count,
                               size_t idx,
                               char *err, size_t err_cap) {
    const SitePkg *sp = &pkgs[idx];
    const ScPkgIndexEntry *lat = &sp->ipkg.entries[sp->latest_idx];

    StrBuf sb = {};
    sb_append(&sb,
        "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n"
        "<meta charset=\"utf-8\">\n"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
        "<title>");
    sb_append_html(&sb, sp->name);
    sb_append(&sb,
        " — Bulkheads - MemSafeC Package Registry</title>\n"
        "<link rel=\"stylesheet\" href=\"../../style.css\">\n"
        "</head>\n<body>\n<main>\n<header>\n"
        "<p class=\"muted\"><a href=\"../../index.html\">&larr; Bulkheads</a> &middot; All packages</p>\n"
        "<h1>");
    sb_append_html(&sb, sp->name);
    sb_append(&sb, " <span class=\"muted\">v");
    sb_append_html(&sb, lat->vers);
    sb_append(&sb, "</span> ");
    if (lat->safety_tier == SC_PKG_SAFETY_PURE) {
        sb_append(&sb, "<span class=\"badge badge-pure\">pure</span>");
    } else {
        sb_append(&sb, "<span class=\"badge badge-filc\">filc-c</span>");
    }
    if (sp->all_yanked) {
        sb_append(&sb, " <span class=\"badge badge-yanked\">all yanked</span>");
    }
    sb_append(&sb, "</h1>\n</header>\n");

    if (sp->all_yanked) {
        sb_append(&sb, "<div class=\"banner-warn\">All published versions of this package are yanked.</div>\n");
    }

    sb_append(&sb, "<h2>Install</h2>\n<pre><code>safec23 pkg add ");
    sb_append_html(&sb, sp->name);
    sb_append(&sb, "</code></pre>\n");

    /* Latest version dependencies */
    sb_append(&sb, "<h2>Dependencies (v");
    sb_append_html(&sb, lat->vers);
    sb_append(&sb, ")</h2>\n");
    if (lat->dep_count == 0) {
        sb_append(&sb, "<p class=\"muted\">None</p>\n");
    } else {
        sb_append(&sb, "<ul class=\"pill-list\">\n");
        for (size_t d = 0; d < lat->dep_count; ++d) {
            sb_append(&sb, "<li>");
            if (site_pkg_exists(pkgs, pkg_count, lat->deps[d].name)) {
                sb_append(&sb, "<a href=\"../");
                sb_append_html(&sb, lat->deps[d].name);
                sb_append(&sb, "/index.html\">");
                sb_append_html(&sb, lat->deps[d].name);
                sb_append(&sb, "</a>");
            } else {
                sb_append_html(&sb, lat->deps[d].name);
            }
            sb_append(&sb, " <code>");
            sb_append_html(&sb, lat->deps[d].req);
            sb_append(&sb, "</code></li>\n");
        }
        sb_append(&sb, "</ul>\n");
    }

    /* Reverse dependencies */
    sb_append(&sb, "<h2>Reverse Dependencies</h2>\n");
    if (sp->rev_dep_count == 0) {
        sb_append(&sb, "<p class=\"muted\">None</p>\n");
    } else {
        sb_append(&sb, "<ul class=\"pill-list\">\n");
        for (size_t r = 0; r < sp->rev_dep_count; ++r) {
            sb_append(&sb, "<li><a href=\"../");
            sb_append_html(&sb, sp->rev_deps[r].pkg_name);
            sb_append(&sb, "/index.html\">");
            sb_append_html(&sb, sp->rev_deps[r].pkg_name);
            sb_append(&sb, "</a> <code>");
            sb_append_html(&sb, sp->rev_deps[r].req);
            sb_append(&sb, "</code></li>\n");
        }
        sb_append(&sb, "</ul>\n");
    }

    /* Full version table */
    sb_append(&sb,
        "<h2>Versions</h2>\n<div class=\"table-wrap\">\n<table>\n"
        "<thead><tr><th>Version</th><th>Safety Tier</th><th>Min Compiler</th>"
        "<th>Dependencies</th><th>Archive SHA-256 (<code>cksum</code>)</th>"
        "<th>Tree SHA-256 (<code>tree_cksum</code>)</th></tr></thead>\n<tbody>\n");
    for (size_t e = 0; e < sp->ipkg.count; ++e) {
        const ScPkgIndexEntry *ent = &sp->ipkg.entries[e];
        sb_append(&sb, "<tr><td><code>");
        sb_append_html(&sb, ent->vers);
        sb_append(&sb, "</code>");
        if (ent->yanked) sb_append(&sb, " <span class=\"badge badge-yanked\">yanked</span>");
        sb_append(&sb, "</td><td>");
        if (ent->safety_tier == SC_PKG_SAFETY_PURE) {
            sb_append(&sb, "<span class=\"badge badge-pure\">pure</span>");
        } else {
            sb_append(&sb, "<span class=\"badge badge-filc\">filc-c</span>");
        }
        sb_append(&sb, "</td><td>");
        if (ent->min_compiler != nullptr) {
            sb_append(&sb, "<code>");
            sb_append_html(&sb, ent->min_compiler);
            sb_append(&sb, "</code>");
        } else {
            sb_append(&sb, "&mdash;");
        }
        sb_append(&sb, "</td><td>");
        if (ent->dep_count == 0) {
            sb_append(&sb, "&mdash;");
        } else {
            for (size_t d = 0; d < ent->dep_count; ++d) {
                if (d > 0) sb_append(&sb, ", ");
                if (site_pkg_exists(pkgs, pkg_count, ent->deps[d].name)) {
                    sb_append(&sb, "<a href=\"../");
                    sb_append_html(&sb, ent->deps[d].name);
                    sb_append(&sb, "/index.html\">");
                    sb_append_html(&sb, ent->deps[d].name);
                    sb_append(&sb, "</a>");
                } else {
                    sb_append_html(&sb, ent->deps[d].name);
                }
                sb_append(&sb, " <code>");
                sb_append_html(&sb, ent->deps[d].req);
                sb_append(&sb, "</code>");
            }
        }
        sb_append(&sb, "</td><td class=\"digest\"><code>");
        sb_append_html(&sb, ent->cksum);
        sb_append(&sb, "</code></td><td class=\"digest\">");
        if (ent->tree_cksum[0] != '\0') {
            sb_append(&sb, "<code>");
            sb_append_html(&sb, ent->tree_cksum);
            sb_append(&sb, "</code>");
        } else {
            sb_append(&sb, "&mdash;");
        }
        sb_append(&sb, "</td></tr>\n");
    }
    sb_append(&sb, "</tbody>\n</table>\n</div>\n</main>\n</body>\n</html>\n");

    char path[PATH_MAX];
    int pn = snprintf(path, sizeof(path), "%s/pkg/%s/index.html", site_dir, sp->name);
    bool ok = (pn > 0 && (size_t)pn < sizeof(path)) &&
              write_atomic_file(path, sb.data, sb.len, err, err_cap);
    free(sb.data);
    return ok;
}

bool sc_pkg_registry_site(const char *index_dir,
                          const char *site_dir,
                          bool allow_file_urls,
                          ScPkgRegistrySiteStats *out_stats,
                          char *err, size_t err_cap) {
    if (out_stats != nullptr) *out_stats = (ScPkgRegistrySiteStats){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (site_dir == nullptr || site_dir[0] == '\0') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry-site requires -o <site-dir>");
        return false;
    }

    char canon_idx[PATH_MAX];
    if (realpath(index_dir, canon_idx) == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot resolve registry index directory '%s'", index_dir);
        return false;
    }
    char cfg_path[PATH_MAX];
    int cn = snprintf(cfg_path, sizeof(cfg_path), "%s/config.json", canon_idx);
    if (cn <= 0 || (size_t)cn >= sizeof(cfg_path)) return false;

    ScPkgIndexConfig cfg = {};
    if (!sc_pkg_index_parse_config_file(cfg_path, allow_file_urls, &cfg, err, err_cap)) return false;

    BucketList buckets = {};
    if (!scan_index_dir(canon_idx, "", 0, &buckets, err, err_cap)) {
        sc_pkg_index_config_destroy(&cfg);
        bucket_list_destroy(&buckets);
        return false;
    }
    qsort(buckets.items, buckets.count, sizeof(*buckets.items), cmp_bucket_file);

    SitePkg *pkgs = buckets.count > 0 ? calloc(buckets.count, sizeof(*pkgs)) : nullptr;
    if (buckets.count > 0 && pkgs == nullptr) abort();

    size_t total_versions = 0;
    size_t pure_pkgs = 0, filc_pkgs = 0;
    size_t pure_vers = 0, filc_vers = 0, yanked_vers = 0;

    for (size_t i = 0; i < buckets.count; ++i) {
        pkgs[i].name = reg_strdup(buckets.items[i].pkg_name);
        if (!sc_pkg_index_parse_pkg_file(buckets.items[i].full_path, pkgs[i].name, true,
                                         &pkgs[i].ipkg, err, err_cap) ||
            !sort_pkg_entries_desc(&pkgs[i].ipkg, err, err_cap)) {
            for (size_t k = 0; k <= i; ++k) {
                free(pkgs[k].name);
                sc_pkg_index_pkg_destroy(&pkgs[k].ipkg);
            }
            free(pkgs);
            sc_pkg_index_config_destroy(&cfg);
            bucket_list_destroy(&buckets);
            return false;
        }
        pkgs[i].all_yanked = true;
        pkgs[i].latest_idx = 0;
        for (size_t e = 0; e < pkgs[i].ipkg.count; ++e) {
            const ScPkgIndexEntry *ent = &pkgs[i].ipkg.entries[e];
            total_versions++;
            if (ent->safety_tier == SC_PKG_SAFETY_PURE) pure_vers++;
            else filc_vers++;
            if (ent->yanked) {
                yanked_vers++;
            } else if (pkgs[i].all_yanked) {
                pkgs[i].latest_idx = e;
                pkgs[i].all_yanked = false;
            }
        }
        if (pkgs[i].ipkg.entries[pkgs[i].latest_idx].safety_tier == SC_PKG_SAFETY_PURE) pure_pkgs++;
        else filc_pkgs++;
    }

    /* Compute reverse dependencies from each package's latest release. */
    for (size_t i = 0; i < buckets.count; ++i) {
        const ScPkgIndexEntry *lat = &pkgs[i].ipkg.entries[pkgs[i].latest_idx];
        for (size_t d = 0; d < lat->dep_count; ++d) {
            for (size_t target = 0; target < buckets.count; ++target) {
                if (strcmp(pkgs[target].name, lat->deps[d].name) != 0) continue;
                bool dup = false;
                for (size_t r = 0; r < pkgs[target].rev_dep_count; ++r) {
                    if (strcmp(pkgs[target].rev_deps[r].pkg_name, pkgs[i].name) == 0) { dup = true; break; }
                }
                if (!dup) {
                    RevDep *nr = realloc(pkgs[target].rev_deps, (pkgs[target].rev_dep_count + 1) * sizeof(*nr));
                    if (nr == nullptr) abort();
                    pkgs[target].rev_deps = nr;
                    pkgs[target].rev_deps[pkgs[target].rev_dep_count++] = (RevDep){
                        .pkg_name = pkgs[i].name,
                        .req = lat->deps[d].req,
                    };
                }
                break;
            }
        }
    }

    bool ok = sc_pkg_mkdir_p(site_dir, 0755, err, err_cap);

    /* 1. style.css */
    if (ok) {
        char css_path[PATH_MAX];
        int pn = snprintf(css_path, sizeof(css_path), "%s/style.css", site_dir);
        ok = (pn > 0 && (size_t)pn < sizeof(css_path)) &&
             write_atomic_file(css_path, SITE_CSS, sizeof(SITE_CSS) - 1, err, err_cap);
    }

    /* 2. search-index.json */
    if (ok) {
        StrBuf sb = {};
        sb_append(&sb, "[\n");
        for (size_t i = 0; i < buckets.count; ++i) {
            const SitePkg *sp = &pkgs[i];
            const ScPkgIndexEntry *lat = &sp->ipkg.entries[sp->latest_idx];
            bool has_yanked = false;
            for (size_t e = 0; e < sp->ipkg.count; ++e) {
                if (sp->ipkg.entries[e].yanked) { has_yanked = true; break; }
            }
            if (i > 0) sb_append(&sb, ",\n");
            sb_append(&sb, "  {\"name\":");
            sb_append_json_str(&sb, sp->name);
            sb_append(&sb, ",\"latest\":");
            sb_append_json_str(&sb, lat->vers);
            sb_append(&sb, ",\"safety_tier\":");
            sb_append_json_str(&sb, sc_pkg_safety_str(lat->safety_tier));
            sb_append(&sb, ",\"yanked\":");
            sb_append(&sb, lat->yanked ? "true" : "false");
            sb_append(&sb, ",\"has_yanked\":");
            sb_append(&sb, has_yanked ? "true" : "false");
            sb_append(&sb, ",\"all_yanked\":");
            sb_append(&sb, sp->all_yanked ? "true" : "false");
            sb_append(&sb, ",\"versions\":");
            sb_append_u64(&sb, sp->ipkg.count);
            sb_append(&sb, ",\"min_compiler\":");
            if (lat->min_compiler != nullptr) sb_append_json_str(&sb, lat->min_compiler);
            else sb_append(&sb, "null");
            sb_append(&sb, ",\"deps\":[");
            for (size_t d = 0; d < lat->dep_count; ++d) {
                if (d > 0) sb_append(&sb, ",");
                sb_append_json_str(&sb, lat->deps[d].name);
            }
            sb_append(&sb, "],\"rev_deps\":[");
            for (size_t r = 0; r < sp->rev_dep_count; ++r) {
                if (r > 0) sb_append(&sb, ",");
                sb_append_json_str(&sb, sp->rev_deps[r].pkg_name);
            }
            sb_append(&sb, "]}");
        }
        sb_append(&sb, "\n]\n");
        char path[PATH_MAX];
        int pn = snprintf(path, sizeof(path), "%s/search-index.json", site_dir);
        ok = (pn > 0 && (size_t)pn < sizeof(path)) &&
             write_atomic_file(path, sb.data, sb.len, err, err_cap);
        free(sb.data);
    }

    /* 3. registry-summary.json */
    if (ok) {
        StrBuf sb = {};
        sb_append(&sb, "{\n  \"index_version\": 1,\n  \"dl\": ");
        sb_append_json_str(&sb, cfg.dl);
        sb_append(&sb, ",\n  \"total_packages\": ");
        sb_append_u64(&sb, buckets.count);
        sb_append(&sb, ",\n  \"total_versions\": ");
        sb_append_u64(&sb, total_versions);
        sb_append(&sb, ",\n  \"pure_packages\": ");
        sb_append_u64(&sb, pure_pkgs);
        sb_append(&sb, ",\n  \"filc_c_packages\": ");
        sb_append_u64(&sb, filc_pkgs);
        sb_append(&sb, ",\n  \"pure_versions\": ");
        sb_append_u64(&sb, pure_vers);
        sb_append(&sb, ",\n  \"filc_c_versions\": ");
        sb_append_u64(&sb, filc_vers);
        sb_append(&sb, ",\n  \"yanked_versions\": ");
        sb_append_u64(&sb, yanked_vers);
        sb_append(&sb, "\n}\n");
        char path[PATH_MAX];
        int pn = snprintf(path, sizeof(path), "%s/registry-summary.json", site_dir);
        ok = (pn > 0 && (size_t)pn < sizeof(path)) &&
             write_atomic_file(path, sb.data, sb.len, err, err_cap);
        free(sb.data);
    }

    /* 4. index.html */
    if (ok) {
        ok = emit_site_index_html(site_dir, &cfg, pkgs, buckets.count, total_versions,
                                  pure_pkgs, filc_pkgs, err, err_cap);
    }

    /* 5. pkg/<name>/index.html */
    for (size_t i = 0; ok && i < buckets.count; ++i) {
        ok = emit_site_pkg_html(site_dir, pkgs, buckets.count, i, err, err_cap);
    }

    if (ok && out_stats != nullptr) {
        *out_stats = (ScPkgRegistrySiteStats){
            .package_count = buckets.count,
            .version_count = total_versions,
            .pure_packages = pure_pkgs,
            .filc_c_packages = filc_pkgs,
        };
    }

    for (size_t i = 0; i < buckets.count; ++i) {
        free(pkgs[i].name);
        free(pkgs[i].rev_deps);
        sc_pkg_index_pkg_destroy(&pkgs[i].ipkg);
    }
    free(pkgs);
    sc_pkg_index_config_destroy(&cfg);
    bucket_list_destroy(&buckets);
    return ok;
}

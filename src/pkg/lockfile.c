#define _XOPEN_SOURCE 700

#include "pkg/lockfile.h"
#include "pkg/cache.h"
#include "pkg/toml.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *lf_strdup(const char *s) {
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    if (p == nullptr) abort();
    memcpy(p, s, n + 1);
    return p;
}

typedef struct RelPathList {
    char **items;
    size_t count;
    size_t cap;
} RelPathList;

static void rpl_free(RelPathList *list) {
    for (size_t i = 0; i < list->count; ++i) free(list->items[i]);
    free(list->items);
    *list = (RelPathList){};
}

static bool rpl_add(RelPathList *list, const char *rel) {
    for (size_t i = 0; i < list->count; ++i) {
        if (strcmp(list->items[i], rel) == 0) return true;
    }
    if (list->count >= list->cap) {
        size_t nc = list->cap == 0 ? 16 : list->cap * 2;
        char **ni = realloc(list->items, nc * sizeof(*ni));
        if (ni == nullptr) abort();
        list->items = ni;
        list->cap = nc;
    }
    list->items[list->count++] = lf_strdup(rel);
    return true;
}

static int cmp_str_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static bool check_no_symlinks_in_rel(const char *pkg_root, const char *rel, bool must_exist,
                                     char *err, size_t err_cap) {
    if (!sc_pkg_valid_rel_path(rel)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid or escaping package path '%s'", rel ? rel : "");
        return false;
    }
    char walk[PATH_MAX];
    int wn = snprintf(walk, sizeof(walk), "%s", pkg_root);
    if (wn <= 0 || (size_t)wn >= sizeof(walk)) return false;
    size_t wlen = (size_t)wn;
    const char *p = rel;
    while (*p != '\0') {
        const char *slash = strchr(p, '/');
        size_t slen = slash != nullptr ? (size_t)(slash - p) : strlen(p);
        if (wlen + 1 + slen >= sizeof(walk)) return false;
        walk[wlen++] = '/';
        memcpy(walk + wlen, p, slen);
        wlen += slen;
        walk[wlen] = '\0';
        struct stat st;
        if (lstat(walk, &st) != 0) {
            if (must_exist) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "missing package path '%s'", rel);
                return false;
            }
            return true;
        }
        if (S_ISLNK(st.st_mode)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "forbidden symlink '%s' inside package tree", rel);
            return false;
        }
        if (slash == nullptr) break;
        p = slash + 1;
    }
    return true;
}

static bool collect_dir_files(const char *pkg_root, const char *rel_dir, size_t depth,
                              RelPathList *list, char *err, size_t err_cap) {
    if (depth > 32) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "directory nesting depth exceeded in '%s'", rel_dir);
        return false;
    }
    if (!check_no_symlinks_in_rel(pkg_root, rel_dir, false, err, err_cap)) return false;
    char full[PATH_MAX];
    int n = snprintf(full, sizeof(full), "%s/%s", pkg_root, rel_dir);
    if (n <= 0 || (size_t)n >= sizeof(full)) return false;
    struct stat st;
    if (lstat(full, &st) != 0) return true; /* Optional dir absent */
    if (S_ISLNK(st.st_mode)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "symlink directory '%s' forbidden in package tree", rel_dir);
        return false;
    }
    if (!S_ISDIR(st.st_mode)) return true;

    DIR *d = opendir(full);
    if (d == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot open directory '%s'", full);
        return false;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != nullptr) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char child_rel[PATH_MAX], child_full[PATH_MAX];
        int rn = snprintf(child_rel, sizeof(child_rel), "%s/%s", rel_dir, ent->d_name);
        int fn = snprintf(child_full, sizeof(child_full), "%s/%s", pkg_root, child_rel);
        if (rn <= 0 || (size_t)rn >= sizeof(child_rel) || fn <= 0 || (size_t)fn >= sizeof(child_full)) {
            closedir(d);
            return false;
        }
        if (lstat(child_full, &st) != 0) {
            closedir(d);
            return false;
        }
        if (S_ISLNK(st.st_mode)) {
            closedir(d);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "forbidden symlink '%s' inside package tree", child_rel);
            return false;
        }
        if (S_ISDIR(st.st_mode)) {
            if (!collect_dir_files(pkg_root, child_rel, depth + 1, list, err, err_cap)) {
                closedir(d);
                return false;
            }
        } else if (S_ISREG(st.st_mode)) {
            rpl_add(list, child_rel);
        }
    }
    closedir(d);
    return true;
}

typedef struct ByteBuf {
    uint8_t *data;
    size_t len;
    size_t cap;
} ByteBuf;

static bool bb_append(ByteBuf *b, const void *src, size_t n) {
    if (n == 0) return true;
    size_t need = 0;
    if (ckd_add(&need, b->len, n) || need > SC_PKG_MAX_ARCHIVE_BYTES) return false;
    if (need > b->cap) {
        size_t nc = b->cap == 0 ? 4096 : b->cap * 2;
        while (nc < need) {
            if (nc > SC_PKG_MAX_ARCHIVE_BYTES / 2) { nc = need; break; }
            nc *= 2;
        }
        uint8_t *nd = realloc(b->data, nc);
        if (nd == nullptr) abort();
        b->data = nd;
        b->cap = nc;
    }
    memcpy(b->data + b->len, src, n);
    b->len = need;
    return true;
}

void sc_pkg_free_file_list(char **paths, size_t count) {
    if (paths == nullptr) return;
    for (size_t i = 0; i < count; ++i) free(paths[i]);
    free(paths);
}

bool sc_pkg_collect_tree_files(const char *pkg_root,
                               const ScPkgManifest *m,
                               char ***out_paths,
                               size_t *out_count,
                               char *err,
                               size_t err_cap) {
    *out_paths = nullptr;
    *out_count = 0;
    RelPathList list = {};
    rpl_add(&list, "safec23.toml");

    if (m->has_lib) {
        if (m->lib_include_dir != nullptr) {
            if (!collect_dir_files(pkg_root, m->lib_include_dir, 0, &list, err, err_cap)) {
                rpl_free(&list);
                return false;
            }
        }
        for (size_t i = 0; i < m->lib_source_count; ++i) rpl_add(&list, m->lib_sources[i]);
    }
    for (size_t i = 0; i < m->bin_count; ++i) rpl_add(&list, m->bins[i].entry);
    /* Include private headers/sources under src/ so private header drift is caught. */
    if (!collect_dir_files(pkg_root, "src", 0, &list, err, err_cap)) {
        rpl_free(&list);
        return false;
    }
    if (m->has_filc_c) {
        for (size_t i = 0; i < m->filc_c_source_count; ++i) rpl_add(&list, m->filc_c_sources[i]);
        for (size_t i = 0; i < m->filc_c_header_count; ++i) rpl_add(&list, m->filc_c_headers[i]);
        for (size_t i = 0; i < m->filc_c_include_dir_count; ++i) {
            if (!collect_dir_files(pkg_root, m->filc_c_include_dirs[i], 0, &list, err, err_cap)) {
                rpl_free(&list);
                return false;
            }
        }
    }

    qsort(list.items, list.count, sizeof(list.items[0]), cmp_str_ptr);
    *out_paths = list.items;
    *out_count = list.count;
    return true;
}

bool sc_pkg_compute_tree_sha256(const char *pkg_root,
                                const ScPkgManifest *m,
                                char out_hex[65],
                                char *err,
                                size_t err_cap) {
    char **paths = nullptr;
    size_t count = 0;
    if (!sc_pkg_collect_tree_files(pkg_root, m, &paths, &count, err, err_cap)) return false;

    ByteBuf preimage = {};
    static const char HEADER[] = "safec23-tree-v1\n";
    if (!bb_append(&preimage, HEADER, sizeof(HEADER) - 1)) {
        sc_pkg_free_file_list(paths, count);
        free(preimage.data);
        return false;
    }

    for (size_t i = 0; i < count; ++i) {
        const char *rel = paths[i];
        if (!check_no_symlinks_in_rel(pkg_root, rel, true, err, err_cap)) {
            sc_pkg_free_file_list(paths, count);
            free(preimage.data);
            return false;
        }
        char full[PATH_MAX];
        int fn = snprintf(full, sizeof(full), "%s/%s", pkg_root, rel);
        if (fn <= 0 || (size_t)fn >= sizeof(full)) {
            sc_pkg_free_file_list(paths, count);
            free(preimage.data);
            return false;
        }
        struct stat st;
        if (lstat(full, &st) != 0 || !S_ISREG(st.st_mode)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot hash package file '%s' (missing or non-regular)", rel);
            sc_pkg_free_file_list(paths, count);
            free(preimage.data);
            return false;
        }
        if (st.st_size < 0 || (uint64_t)st.st_size > SC_PKG_MAX_ARCHIVE_BYTES) {
            sc_pkg_free_file_list(paths, count);
            free(preimage.data);
            return false;
        }
        size_t fsz = (size_t)st.st_size;
        char meta[PATH_MAX + 64];
        int mn = snprintf(meta, sizeof(meta), "file %zu %s %zu\n", strlen(rel), rel, fsz);
        if (mn <= 0 || (size_t)mn >= sizeof(meta) || !bb_append(&preimage, meta, (size_t)mn)) {
            sc_pkg_free_file_list(paths, count);
            free(preimage.data);
            return false;
        }
        if (fsz > 0) {
            FILE *fp = fopen(full, "rb");
            if (fp == nullptr) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot open '%s' for tree hash", full);
                sc_pkg_free_file_list(paths, count);
                free(preimage.data);
                return false;
            }
            uint8_t *fbuf = malloc(fsz);
            if (fbuf == nullptr) abort();
            size_t got = fread(fbuf, 1, fsz, fp);
            bool ok = (got == fsz) && !ferror(fp);
            if (fclose(fp) != 0) ok = false;
            if (!ok || !bb_append(&preimage, fbuf, fsz)) {
                free(fbuf);
                sc_pkg_free_file_list(paths, count);
                free(preimage.data);
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "I/O error hashing '%s'", rel);
                return false;
            }
            free(fbuf);
        }
        if (!bb_append(&preimage, "\n", 1)) {
            sc_pkg_free_file_list(paths, count);
            free(preimage.data);
            return false;
        }
    }

    sc_pkg_sha256_hex(preimage.data, preimage.len, out_hex);
    free(preimage.data);
    sc_pkg_free_file_list(paths, count);
    return true;
}

void sc_pkg_lockfile_destroy(ScPkgLockfile *lf) {
    if (lf == nullptr) return;
    free(lf->root);
    for (size_t i = 0; i < lf->package_count; ++i) {
        free(lf->packages[i].name);
        free(lf->packages[i].version);
        free(lf->packages[i].source);
        for (size_t d = 0; d < lf->packages[i].dep_count; ++d) free(lf->packages[i].dependencies[d]);
        free(lf->packages[i].dependencies);
    }
    free(lf->packages);
    *lf = (ScPkgLockfile){};
}

static bool lf_reject_unknown(const ScTomlTable *t, const char *sec,
                              const char *const *allowed, size_t n,
                              char *err, size_t err_cap) {
    for (size_t i = 0; i < t->count; ++i) {
        bool ok = false;
        for (size_t j = 0; j < n; ++j) {
            if (strcmp(t->entries[i].key, allowed[j]) == 0) { ok = true; break; }
        }
        if (!ok) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "unknown key '%s' in lockfile %s", t->entries[i].key, sec);
            return false;
        }
    }
    return true;
}

bool sc_pkg_lockfile_read(const char *path, ScPkgLockfile *out, char *err, size_t err_cap) {
    *out = (ScPkgLockfile){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    ScTomlValue *root = nullptr;
    if (!sc_toml_parse_file(path, &root, err, err_cap)) return false;

    static const char *const TOP[] = { "schema", "root", "effective_safety", "package" };
    if (!lf_reject_unknown(&root->table, "root", TOP, sizeof(TOP) / sizeof(TOP[0]), err, err_cap)) goto fail;

    const ScTomlValue *sc = sc_toml_table_get(&root->table, "schema");
    const ScTomlValue *rn = sc_toml_table_get(&root->table, "root");
    const ScTomlValue *es = sc_toml_table_get(&root->table, "effective_safety");
    const ScTomlValue *pkgs = sc_toml_table_get(&root->table, "package");
    if (sc == nullptr || sc->kind != SC_TOML_INT || sc->integer != 1 ||
        rn == nullptr || rn->kind != SC_TOML_STRING || !sc_pkg_valid_name(rn->str) ||
        es == nullptr || es->kind != SC_TOML_STRING ||
        pkgs == nullptr || pkgs->kind != SC_TOML_ARRAY || !pkgs->is_aot) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "malformed safec23.lock header");
        goto fail;
    }
    out->schema = 1;
    out->root = lf_strdup(rn->str);
    if (strcmp(es->str, "pure") == 0) out->effective_safety = SC_PKG_SAFETY_PURE;
    else if (strcmp(es->str, "filc-c") == 0) out->effective_safety = SC_PKG_SAFETY_FILC_C;
    else {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid effective_safety '%s' in safec23.lock", es->str);
        goto fail;
    }

    if (pkgs->array.count > 0) {
        out->packages = calloc(pkgs->array.count, sizeof(*out->packages));
        if (out->packages == nullptr) abort();
    }
    static const char *const PKG_KEYS[] = {
        "name", "version", "source", "safety", "archive_sha256", "tree_sha256", "dependencies"
    };
    for (size_t i = 0; i < pkgs->array.count; ++i) {
        const ScTomlValue *pv = pkgs->array.items[i];
        if (pv->kind != SC_TOML_TABLE) goto fail;
        if (!lf_reject_unknown(&pv->table, "[[package]]", PKG_KEYS, sizeof(PKG_KEYS) / sizeof(PKG_KEYS[0]), err, err_cap)) goto fail;
        const ScTomlValue *vn = sc_toml_table_get(&pv->table, "name");
        const ScTomlValue *vv = sc_toml_table_get(&pv->table, "version");
        const ScTomlValue *vs = sc_toml_table_get(&pv->table, "source");
        const ScTomlValue *vsf = sc_toml_table_get(&pv->table, "safety");
        const ScTomlValue *va = sc_toml_table_get(&pv->table, "archive_sha256");
        const ScTomlValue *vt = sc_toml_table_get(&pv->table, "tree_sha256");
        const ScTomlValue *vd = sc_toml_table_get(&pv->table, "dependencies");
        if (vn == nullptr || vn->kind != SC_TOML_STRING ||
            vv == nullptr || vv->kind != SC_TOML_STRING ||
            vs == nullptr || vs->kind != SC_TOML_STRING ||
            vsf == nullptr || vsf->kind != SC_TOML_STRING ||
            va == nullptr || va->kind != SC_TOML_STRING ||
            vt == nullptr || vt->kind != SC_TOML_STRING ||
            vd == nullptr || vd->kind != SC_TOML_ARRAY) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "missing or invalid field in lockfile [[package]][%zu]", i);
            goto fail;
        }
        if ((va->str[0] != '\0' && !sc_pkg_valid_sha256_hex(va->str)) || !sc_pkg_valid_sha256_hex(vt->str)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid sha256 digest in lockfile for '%s'", vn->str);
            goto fail;
        }
        ScPkgSafety saf;
        if (strcmp(vsf->str, "pure") == 0) saf = SC_PKG_SAFETY_PURE;
        else if (strcmp(vsf->str, "filc-c") == 0) saf = SC_PKG_SAFETY_FILC_C;
        else {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid safety tier in lockfile for '%s'", vn->str);
            goto fail;
        }
        ScPkgLockEntry ent = {
            .name = lf_strdup(vn->str),
            .version = lf_strdup(vv->str),
            .source = lf_strdup(vs->str),
            .safety = saf,
        };
        if (va->str[0] != '\0') memcpy(ent.archive_sha256, va->str, 65);
        memcpy(ent.tree_sha256, vt->str, 65);
        if (vd->array.count > 0) {
            ent.dependencies = calloc(vd->array.count, sizeof(*ent.dependencies));
            if (ent.dependencies == nullptr) abort();
            for (size_t d = 0; d < vd->array.count; ++d) {
                if (vd->array.items[d]->kind != SC_TOML_STRING) {
                    out->packages[out->package_count++] = ent;
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "non-string dependency in lockfile for '%s'", vn->str);
                    goto fail;
                }
                ent.dependencies[ent.dep_count++] = lf_strdup(vd->array.items[d]->str);
            }
        }
        out->packages[out->package_count++] = ent;
    }

    sc_toml_free(root);
    return true;

fail:
    sc_toml_free(root);
    sc_pkg_lockfile_destroy(out);
    return false;
}

static void write_toml_escaped(FILE *fp, const char *s) {
    fputc('"', fp);
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; ++p) {
        if (*p == '"' || *p == '\\') { fputc('\\', fp); fputc((char)*p, fp); }
        else if (*p == '\n') fputs("\\n", fp);
        else if (*p == '\r') fputs("\\r", fp);
        else if (*p == '\t') fputs("\\t", fp);
        else fputc((char)*p, fp);
    }
    fputc('"', fp);
}

static const ScPkgGraph *g_sort_ctx = nullptr;
static int cmp_node_idx_by_name(const void *a, const void *b) {
    size_t ia = *(const size_t *)a;
    size_t ib = *(const size_t *)b;
    return strcmp(g_sort_ctx->nodes[ia].manifest.name, g_sort_ctx->nodes[ib].manifest.name);
}

bool sc_pkg_lockfile_write(const char *path, const ScPkgGraph *g, char *err, size_t err_cap) {
    if (g->count == 0) return false;
    size_t *order = malloc(g->count * sizeof(*order));
    if (order == nullptr) abort();
    for (size_t i = 0; i < g->count; ++i) order[i] = i;
    g_sort_ctx = g;
    qsort(order, g->count, sizeof(*order), cmp_node_idx_by_name);
    g_sort_ctx = nullptr;

    char tmp_path[PATH_MAX];
    int tn = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.XXXXXX", path);
    if (tn <= 0 || (size_t)tn >= sizeof(tmp_path)) {
        free(order);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "lockfile path too long");
        return false;
    }
    int fd = mkstemp(tmp_path);
    if (fd < 0) {
        free(order);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot create temp lockfile '%s'", tmp_path);
        return false;
    }
    FILE *fp = fdopen(fd, "wb");
    if (fp == nullptr) {
        close(fd);
        unlink(tmp_path);
        free(order);
        return false;
    }

    fputs("# Generated by safec23 pkg — deterministic lockfile\n", fp);
    fputs("schema = 1\n", fp);
    fputs("root = ", fp);
    write_toml_escaped(fp, g->nodes[g->root_index].manifest.name);
    fputc('\n', fp);
    fputs("effective_safety = ", fp);
    write_toml_escaped(fp, sc_pkg_safety_str(g->effective_safety));
    fputc('\n', fp);

    for (size_t i = 0; i < g->count; ++i) {
        const ScPkgNode *n = &g->nodes[order[i]];
        fputs("\n[[package]]\n", fp);
        fputs("name = ", fp); write_toml_escaped(fp, n->manifest.name); fputc('\n', fp);
        fputs("version = ", fp); write_toml_escaped(fp, n->manifest.version); fputc('\n', fp);
        fputs("source = ", fp); write_toml_escaped(fp, n->source); fputc('\n', fp);
        fputs("safety = ", fp); write_toml_escaped(fp, sc_pkg_safety_str(n->manifest.safety)); fputc('\n', fp);
        fputs("archive_sha256 = ", fp); write_toml_escaped(fp, n->archive_sha256); fputc('\n', fp);
        fputs("tree_sha256 = ", fp); write_toml_escaped(fp, n->tree_sha256); fputc('\n', fp);
        fputs("dependencies = [", fp);
        for (size_t d = 0; d < n->dep_count; ++d) {
            if (d > 0) fputs(", ", fp);
            write_toml_escaped(fp, g->nodes[n->dep_indices[d]].manifest.name);
        }
        fputs("]\n", fp);
    }

    bool ok = !ferror(fp) && fflush(fp) == 0;
    if (fclose(fp) != 0) ok = false;
    free(order);
    if (!ok) {
        unlink(tmp_path);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "I/O error writing lockfile '%s'", path);
        return false;
    }
    if (rename(tmp_path, path) != 0) {
        unlink(tmp_path);
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot atomically rename lockfile to '%s'", path);
        return false;
    }
    return true;
}

bool sc_pkg_lockfile_verify(const ScPkgGraph *g, const ScPkgLockfile *lf, char *err, size_t err_cap) {
    if (g->count == 0) return false;
    if (strcmp(g->nodes[g->root_index].manifest.name, lf->root) != 0) {
        if (err != nullptr && err_cap > 0) {
            snprintf(err, err_cap, "safec23.lock root mismatch: manifest '%s' vs lockfile '%s'",
                     g->nodes[g->root_index].manifest.name, lf->root);
        }
        return false;
    }
    if (g->effective_safety != lf->effective_safety) {
        if (err != nullptr && err_cap > 0) {
            snprintf(err, err_cap, "safec23.lock effective_safety mismatch: graph '%s' vs lockfile '%s'",
                     sc_pkg_safety_str(g->effective_safety), sc_pkg_safety_str(lf->effective_safety));
        }
        return false;
    }
    if (g->count != lf->package_count) {
        if (err != nullptr && err_cap > 0) {
            snprintf(err, err_cap, "safec23.lock package count mismatch: graph has %zu, lockfile has %zu",
                     g->count, lf->package_count);
        }
        return false;
    }

    for (size_t i = 0; i < g->count; ++i) {
        const ScPkgNode *n = &g->nodes[i];
        const ScPkgLockEntry *le = nullptr;
        for (size_t j = 0; j < lf->package_count; ++j) {
            if (strcmp(lf->packages[j].name, n->manifest.name) == 0) {
                le = &lf->packages[j];
                break;
            }
        }
        if (le == nullptr) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "package '%s' missing from safec23.lock", n->manifest.name);
            return false;
        }
        if (strcmp(n->manifest.version, le->version) != 0) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "version mismatch for '%s': manifest %s vs lockfile %s",
                         n->manifest.name, n->manifest.version, le->version);
            }
            return false;
        }
        if (strcmp(n->source, le->source) != 0) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "source mismatch for '%s': graph '%s' vs lockfile '%s'",
                         n->manifest.name, n->source, le->source);
            }
            return false;
        }
        if (n->manifest.safety != le->safety) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "safety tier mismatch for '%s': manifest '%s' vs lockfile '%s'",
                         n->manifest.name, sc_pkg_safety_str(n->manifest.safety), sc_pkg_safety_str(le->safety));
            }
            return false;
        }
        if (strcmp(n->archive_sha256, le->archive_sha256) != 0) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "archive_sha256 mismatch for '%s': expected %s, got %s",
                         n->manifest.name, le->archive_sha256, n->archive_sha256);
            }
            return false;
        }
        if (strcmp(n->tree_sha256, le->tree_sha256) != 0) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "tree_sha256 drift detected for '%s': lockfile %s vs current %s",
                         n->manifest.name, le->tree_sha256, n->tree_sha256);
            }
            return false;
        }
        if (n->dep_count != le->dep_count) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "dependency list changed for '%s'", n->manifest.name);
            return false;
        }
        for (size_t d = 0; d < n->dep_count; ++d) {
            if (strcmp(g->nodes[n->dep_indices[d]].manifest.name, le->dependencies[d]) != 0) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "dependency list mismatch for '%s'", n->manifest.name);
                return false;
            }
        }
    }
    return true;
}

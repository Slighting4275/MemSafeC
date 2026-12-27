#define _XOPEN_SOURCE 700

#include "pkg/manifest.h"
#include "pkg/index.h"
#include "pkg/semver.h"
#include "pkg/toml.h"
#include "driver/cbackend.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *pkg_strdup(const char *s) {
    size_t n = strlen(s);
    char *copy = malloc(n + 1);
    if (copy == nullptr) abort();
    memcpy(copy, s, n + 1);
    return copy;
}

const char *sc_pkg_safety_str(ScPkgSafety s) {
    return s == SC_PKG_SAFETY_FILC_C ? "filc-c" : "pure";
}

bool sc_pkg_valid_name(const char *s) {
    if (s == nullptr || s[0] == '\0') return false;
    size_t n = strlen(s);
    if (n > 64) return false;
    if (!(s[0] >= 'a' && s[0] <= 'z')) return false;
    for (size_t i = 1; i < n; ++i) {
        char c = s[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

static bool semver_uint(const char **p) {
    const char *s = *p;
    if (*s < '0' || *s > '9') return false;
    if (*s == '0' && s[1] >= '0' && s[1] <= '9') return false;
    while (*s >= '0' && *s <= '9') s++;
    *p = s;
    return true;
}

bool sc_pkg_valid_semver(const char *s) {
    if (s == nullptr || s[0] == '\0') return false;
    const char *p = s;
    if (!semver_uint(&p) || *p != '.') return false;
    p++;
    if (!semver_uint(&p) || *p != '.') return false;
    p++;
    if (!semver_uint(&p)) return false;
    if (*p == '-') {
        p++;
        for (;;) {
            const char *seg = p;
            bool all_digits = true;
            while ((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'Z') ||
                   (*p >= 'a' && *p <= 'z') || *p == '-') {
                if (*p < '0' || *p > '9') all_digits = false;
                p++;
            }
            if (p == seg) return false;
            if (all_digits && p - seg > 1 && seg[0] == '0') return false;
            if (*p == '.') { p++; continue; }
            break;
        }
    }
    if (*p == '+') {
        p++;
        for (;;) {
            const char *seg = p;
            while ((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'Z') ||
                   (*p >= 'a' && *p <= 'z') || *p == '-') {
                p++;
            }
            if (p == seg) return false;
            if (*p == '.') { p++; continue; }
            break;
        }
    }
    return *p == '\0';
}

bool sc_pkg_valid_sha256_hex(const char *s) {
    if (s == nullptr || strlen(s) != 64) return false;
    for (size_t i = 0; i < 64; ++i) {
        char c = s[i];
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        if (!ok) return false;
    }
    return true;
}

bool sc_pkg_valid_rel_path(const char *rel) {
    if (rel == nullptr || rel[0] == '\0') return false;
    if (rel[0] == '/' || strchr(rel, '\\') != nullptr) return false;
    const char *p = rel;
    while (*p != '\0') {
        const char *slash = strchr(p, '/');
        size_t len = slash != nullptr ? (size_t)(slash - p) : strlen(p);
        if (len == 0) return false; /* empty segment like a//b or trailing / */
        if (len == 1 && p[0] == '.') return false;
        if (len == 2 && p[0] == '.' && p[1] == '.') return false;
        if (slash == nullptr) break;
        p = slash + 1;
    }
    return true;
}

bool sc_pkg_confine_path(const char *pkg_root, const char *rel,
                         bool require_exists,
                         char *out_canon, size_t out_cap,
                         char *err, size_t err_cap) {
    if (!sc_pkg_valid_rel_path(rel)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "path '%s' escapes or is invalid relative to package root", rel ? rel : "");
        return false;
    }
    char canon_root[PATH_MAX];
    if (realpath(pkg_root, canon_root) == nullptr) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "cannot resolve package root '%s'", pkg_root);
        return false;
    }
    size_t rlen = strlen(canon_root);
    char joined[PATH_MAX];
    int jn = snprintf(joined, sizeof(joined), "%s/%s", canon_root, rel);
    if (jn < 0 || (size_t)jn >= sizeof(joined)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "path '%s' too long", rel);
        return false;
    }

    /* Check if target exists; if so, realpath must stay within canon_root. */
    struct stat lst;
    if (lstat(joined, &lst) == 0) {
        char canon_target[PATH_MAX];
        if (realpath(joined, canon_target) == nullptr) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "path '%s' is a broken or invalid symlink", rel);
            return false;
        }
        bool inside = (strcmp(canon_target, canon_root) == 0) ||
                      (strncmp(canon_target, canon_root, rlen) == 0 &&
                       (canon_root[rlen - 1] == '/' || canon_target[rlen] == '/'));
        if (!inside) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "path '%s' resolves outside package root via symlink", rel);
            return false;
        }
        if (out_canon != nullptr && out_cap > 0) {
            if (strlen(canon_target) >= out_cap) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "canonical path too long");
                return false;
            }
            strcpy(out_canon, canon_target);
        }
        return true;
    }

    if (require_exists) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "declared path '%s' does not exist in '%s'", rel, pkg_root);
        return false;
    }

    /* Even if leaf doesn't exist yet, verify every existing parent prefix stays inside canon_root. */
    char probe[PATH_MAX];
    strcpy(probe, joined);
    for (;;) {
        char *sl = strrchr(probe, '/');
        if (sl == nullptr || (size_t)(sl - probe) < rlen) break;
        *sl = '\0';
        if (lstat(probe, &lst) == 0) {
            char cp[PATH_MAX];
            if (realpath(probe, cp) == nullptr ||
                (strcmp(cp, canon_root) != 0 &&
                 !(strncmp(cp, canon_root, rlen) == 0 && cp[rlen] == '/'))) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "parent directory of '%s' escapes package root", rel);
                return false;
            }
            break;
        }
    }
    if (out_canon != nullptr && out_cap > 0) {
        if (strlen(joined) >= out_cap) return false;
        strcpy(out_canon, joined);
    }
    return true;
}

static bool reject_unknown_keys(const ScTomlTable *t, const char *section,
                                const char *const *allowed, size_t n_allowed,
                                char *err, size_t err_cap) {
    for (size_t i = 0; i < t->count; ++i) {
        bool found = false;
        for (size_t j = 0; j < n_allowed; ++j) {
            if (strcmp(t->entries[i].key, allowed[j]) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "unknown key '%s' in %s", t->entries[i].key, section);
            }
            return false;
        }
    }
    return true;
}

static bool get_req_str(const ScTomlTable *t, const char *section, const char *key,
                        const char **out, char *err, size_t err_cap) {
    const ScTomlValue *v = sc_toml_table_get(t, key);
    if (v == nullptr || v->kind != SC_TOML_STRING || v->str[0] == '\0') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "%s.%s must be a non-empty string", section, key);
        return false;
    }
    *out = v->str;
    return true;
}

static bool parse_rel_path_array(const ScTomlTable *t, const char *section, const char *key,
                                 bool required, const char *pkg_root, bool require_exists,
                                 char ***out_items, size_t *out_count, char *err, size_t err_cap) {
    const ScTomlValue *v = sc_toml_table_get(t, key);
    if (v == nullptr) {
        if (required) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "missing required %s.%s array", section, key);
            return false;
        }
        return true;
    }
    if (v->kind != SC_TOML_ARRAY) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "%s.%s must be an array of strings", section, key);
        return false;
    }
    if (required && v->array.count == 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "%s.%s must not be empty", section, key);
        return false;
    }
    if (v->array.count == 0) return true;
    char **items = calloc(v->array.count, sizeof(*items));
    if (items == nullptr) abort();
    for (size_t i = 0; i < v->array.count; ++i) {
        const ScTomlValue *el = v->array.items[i];
        if (el->kind != SC_TOML_STRING || el->str[0] == '\0') {
            for (size_t k = 0; k < i; ++k) free(items[k]);
            free(items);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "%s.%s[%zu] must be a non-empty string", section, key, i);
            return false;
        }
        if (!sc_pkg_confine_path(pkg_root, el->str, require_exists, nullptr, 0, err, err_cap)) {
            for (size_t k = 0; k < i; ++k) free(items[k]);
            free(items);
            return false;
        }
        items[i] = pkg_strdup(el->str);
    }
    *out_items = items;
    *out_count = v->array.count;
    return true;
}

static bool valid_dep_url(const char *url, bool allow_file_urls, char *err, size_t err_cap) {
    if (strncmp(url, "https://", 8) == 0 && url[8] != '\0') return true;
    if (strncmp(url, "http://", 7) == 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "plain http:// dependency URLs are forbidden (use https://): '%s'", url);
        return false;
    }
    if (strncmp(url, "file://", 7) == 0 && url[7] != '\0') {
        if (!allow_file_urls) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "file:// dependency URLs require explicit test mode: '%s'", url);
            return false;
        }
        return true;
    }
    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "unsupported dependency URL scheme (https:// required): '%s'", url);
    return false;
}

static bool valid_cflag(const char *flag, char *err, size_t err_cap) {
    if (flag == nullptr || flag[0] != '-') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid [filc_c] cflag '%s'", flag ? flag : "");
        return false;
    }
    for (const char *p = flag; *p != '\0'; ++p) {
        if (*p == ';' || *p == '|' || *p == '&' || *p == '`' || *p == '$' || *p == '\n' || *p == '\r') {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "disallowed character in [filc_c] cflag '%s'", flag);
            return false;
        }
    }
    return true;
}

static bool valid_c_symbol(const char *s) {
    if (s == nullptr || s[0] == '\0') return false;
    if (strcmp(s, "main") == 0 || strncmp(s, "_sc_", 4) == 0) return false;
    if (!((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z') || s[0] == '_')) return false;
    for (const char *p = s + 1; *p != '\0'; ++p) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || *p == '_')) {
            return false;
        }
    }
    return true;
}

bool sc_pkg_manifest_resolve_registry(const ScPkgManifest *m,
                                      const char *reg_name,
                                      bool allow_file_urls,
                                      char *out_base, size_t base_cap,
                                      char *out_source, size_t src_cap,
                                      char *err, size_t err_cap) {
    const char *name = (reg_name != nullptr && reg_name[0] != '\0') ? reg_name : "default";
    const char *raw = nullptr;

    if (m != nullptr) {
        for (size_t i = 0; i < m->registry_count; ++i) {
            if (strcmp(m->registries[i].name, name) == 0) {
                raw = m->registries[i].index_url;
                break;
            }
        }
    }
    if (raw == nullptr && strcmp(name, "default") == 0) {
        const char *env = getenv("SAFEC23_REGISTRY_URL");
        if (env != nullptr && env[0] != '\0') {
            raw = env;
        } else {
            raw = SC_PKG_DEFAULT_REGISTRY_URL;
        }
    }
    if (raw == nullptr) {
        if (err != nullptr && err_cap > 0) {
            snprintf(err, err_cap,
                     "registry '%s' is not configured (define [registries].%s in safec23.toml)",
                     name, name);
        }
        return false;
    }
    return sc_pkg_index_normalize_url(raw, allow_file_urls, out_base, base_cap, out_source, src_cap, err, err_cap);
}

static bool defines_registry(const ScPkgManifest *m, const char *name) {
    for (size_t i = 0; i < m->registry_count; ++i) {
        if (strcmp(m->registries[i].name, name) == 0) return true;
    }
    return false;
}

bool sc_pkg_manifest_dep_registry(const ScPkgManifest *m, const ScPkgManifest *app, const char *host,
                                  const ScPkgDep *dep, bool allow_file_urls,
                                  char *out_base, size_t base_cap,
                                  char *out_source, size_t src_cap,
                                  char *err, size_t err_cap) {
    const char *name = dep->registry != nullptr ? dep->registry : "default";
    bool own = defines_registry(m, name);
    if (host != nullptr) {
        if (!own && strcmp(name, "default") == 0) {
            return sc_pkg_index_normalize_url(host, allow_file_urls, out_base, base_cap, out_source, src_cap, err, err_cap);
        }
        own = true; /* The names that an app gives to registries mean nothing to a published package. */
    }
    return sc_pkg_manifest_resolve_registry(own ? m : app, name, allow_file_urls,
                                            out_base, base_cap, out_source, src_cap, err, err_cap);
}

bool sc_pkg_manifest_one_registry(const ScPkgManifest *m, char *err, size_t err_cap) {
    static const char WHY[] = "a published package cannot target another registry, because its dependencies "
                              "come from the registry that holds it";
    for (size_t i = 0; i < m->dep_count; ++i) {
        if (m->deps[i].registry == nullptr) continue;
        if (err != nullptr && err_cap > 0) {
            snprintf(err, err_cap, "dependency '%s' of package '%s' names registry '%s': %s",
                     m->deps[i].name, m->name, m->deps[i].registry, WHY);
        }
        return false;
    }
    if (!defines_registry(m, "default")) return true;
    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "package '%s' sets [registries].default: %s", m->name, WHY);
    return false;
}

void sc_pkg_manifest_destroy(ScPkgManifest *m) {
    if (m == nullptr) return;
    free(m->name);
    free(m->version);
    free(m->edition);
    free(m->license);
    free(m->min_compiler);
    free(m->lib_include_dir);
    for (size_t i = 0; i < m->lib_source_count; ++i) free(m->lib_sources[i]);
    free(m->lib_sources);
    for (size_t i = 0; i < m->bin_count; ++i) {
        free(m->bins[i].name);
        free(m->bins[i].entry);
    }
    free(m->bins);
    for (size_t i = 0; i < m->registry_count; ++i) {
        free(m->registries[i].name);
        free(m->registries[i].index_url);
    }
    free(m->registries);
    for (size_t i = 0; i < m->dep_count; ++i) {
        free(m->deps[i].name);
        free(m->deps[i].path);
        free(m->deps[i].url);
        free(m->deps[i].version_req);
        free(m->deps[i].registry);
    }
    free(m->deps);
    for (size_t i = 0; i < m->filc_c_source_count; ++i) free(m->filc_c_sources[i]);
    free(m->filc_c_sources);
    for (size_t i = 0; i < m->filc_c_include_dir_count; ++i) free(m->filc_c_include_dirs[i]);
    free(m->filc_c_include_dirs);
    for (size_t i = 0; i < m->filc_c_header_count; ++i) free(m->filc_c_headers[i]);
    free(m->filc_c_headers);
    for (size_t i = 0; i < m->filc_c_cflag_count; ++i) free(m->filc_c_cflags[i]);
    free(m->filc_c_cflags);
    for (size_t i = 0; i < m->filc_c_exported_symbol_count; ++i) free(m->filc_c_exported_symbols[i]);
    free(m->filc_c_exported_symbols);
    for (size_t i = 0; i < m->filc_c_sys_lib_count; ++i) free(m->filc_c_sys_libs[i]);
    free(m->filc_c_sys_libs);
    *m = (ScPkgManifest){};
}

bool sc_pkg_manifest_load(const char *pkg_root,
                          const ScPkgManifestOpts *opts,
                          ScPkgManifest *out,
                          char *err, size_t err_cap) {
    *out = (ScPkgManifest){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    bool allow_file_urls = opts != nullptr && opts->allow_file_urls;

    char manifest_path[PATH_MAX];
    int mn = snprintf(manifest_path, sizeof(manifest_path), "%s/safec23.toml", pkg_root);
    if (mn < 0 || (size_t)mn >= sizeof(manifest_path)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "manifest path too long");
        return false;
    }

    ScTomlValue *root = nullptr;
    if (!sc_toml_parse_file(manifest_path, &root, err, err_cap)) return false;

    static const char *const TOP_KEYS[] = {
        "schema", "package", "lib", "bin", "build", "registries", "dependencies", "filc_c"
    };
    if (!reject_unknown_keys(&root->table, "manifest root", TOP_KEYS, sizeof(TOP_KEYS) / sizeof(TOP_KEYS[0]), err, err_cap)) {
        goto fail;
    }

    const ScTomlValue *schema = sc_toml_table_get(&root->table, "schema");
    if (schema == nullptr || schema->kind != SC_TOML_INT || schema->integer != 1) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "manifest requires top-level 'schema = 1'");
        goto fail;
    }
    out->schema = 1;

    /* [package] */
    const ScTomlValue *pkg_v = sc_toml_table_get(&root->table, "package");
    if (pkg_v == nullptr || pkg_v->kind != SC_TOML_TABLE) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "missing required [package] table");
        goto fail;
    }
    static const char *const PKG_KEYS[] = { "name", "version", "edition", "license", "safety", "min_compiler" };
    if (!reject_unknown_keys(&pkg_v->table, "[package]", PKG_KEYS, sizeof(PKG_KEYS) / sizeof(PKG_KEYS[0]), err, err_cap)) {
        goto fail;
    }
    const char *s_name = nullptr, *s_ver = nullptr, *s_ed = nullptr, *s_lic = nullptr, *s_safety = nullptr;
    if (!get_req_str(&pkg_v->table, "[package]", "name", &s_name, err, err_cap) ||
        !get_req_str(&pkg_v->table, "[package]", "version", &s_ver, err, err_cap) ||
        !get_req_str(&pkg_v->table, "[package]", "edition", &s_ed, err, err_cap) ||
        !get_req_str(&pkg_v->table, "[package]", "license", &s_lic, err, err_cap) ||
        !get_req_str(&pkg_v->table, "[package]", "safety", &s_safety, err, err_cap)) {
        goto fail;
    }
    if (!sc_pkg_valid_name(s_name)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid package name '%s'", s_name);
        goto fail;
    }
    if (!sc_pkg_valid_semver(s_ver)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid SemVer version '%s'", s_ver);
        goto fail;
    }
    if (strcmp(s_safety, "pure") == 0) out->safety = SC_PKG_SAFETY_PURE;
    else if (strcmp(s_safety, "filc-c") == 0) out->safety = SC_PKG_SAFETY_FILC_C;
    else {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "package.safety must be \"pure\" or \"filc-c\" (got '%s')", s_safety);
        goto fail;
    }
    out->name = pkg_strdup(s_name);
    out->version = pkg_strdup(s_ver);
    out->edition = pkg_strdup(s_ed);
    out->license = pkg_strdup(s_lic);

    const ScTomlValue *minc = sc_toml_table_get(&pkg_v->table, "min_compiler");
    if (minc != nullptr) {
        if (minc->kind != SC_TOML_STRING || !sc_pkg_valid_semver(minc->str)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "package.min_compiler must be a valid SemVer string");
            goto fail;
        }
        out->min_compiler = pkg_strdup(minc->str);
    }

    /* [lib] */
    const ScTomlValue *lib_v = sc_toml_table_get(&root->table, "lib");
    if (lib_v != nullptr) {
        if (lib_v->kind != SC_TOML_TABLE) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[lib] must be a table");
            goto fail;
        }
        static const char *const LIB_KEYS[] = { "include_dir", "sources" };
        if (!reject_unknown_keys(&lib_v->table, "[lib]", LIB_KEYS, sizeof(LIB_KEYS) / sizeof(LIB_KEYS[0]), err, err_cap)) {
            goto fail;
        }
        out->has_lib = true;
        const ScTomlValue *inc_v = sc_toml_table_get(&lib_v->table, "include_dir");
        if (inc_v != nullptr) {
            if (inc_v->kind != SC_TOML_STRING || inc_v->str[0] == '\0') {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "lib.include_dir must be a non-empty string");
                goto fail;
            }
            if (!sc_pkg_confine_path(pkg_root, inc_v->str, false, nullptr, 0, err, err_cap)) goto fail;
            out->lib_include_dir = pkg_strdup(inc_v->str);
        } else {
            out->lib_include_dir = pkg_strdup("include");
        }
        if (!parse_rel_path_array(&lib_v->table, "[lib]", "sources", true, pkg_root, true,
                                  &out->lib_sources, &out->lib_source_count, err, err_cap)) {
            goto fail;
        }
    }

    /* [[bin]] */
    const ScTomlValue *bin_v = sc_toml_table_get(&root->table, "bin");
    if (bin_v != nullptr) {
        if (bin_v->kind != SC_TOML_ARRAY || !bin_v->is_aot) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[[bin]] must be an array of tables");
            goto fail;
        }
        out->bins = calloc(bin_v->array.count > 0 ? bin_v->array.count : 1, sizeof(*out->bins));
        if (out->bins == nullptr) abort();
        static const char *const BIN_KEYS[] = { "name", "entry" };
        for (size_t i = 0; i < bin_v->array.count; ++i) {
            const ScTomlValue *bt = bin_v->array.items[i];
            if (bt->kind != SC_TOML_TABLE) goto fail;
            if (!reject_unknown_keys(&bt->table, "[[bin]]", BIN_KEYS, sizeof(BIN_KEYS) / sizeof(BIN_KEYS[0]), err, err_cap)) {
                goto fail;
            }
            const char *bname = nullptr, *bentry = nullptr;
            if (!get_req_str(&bt->table, "[[bin]]", "name", &bname, err, err_cap) ||
                !get_req_str(&bt->table, "[[bin]]", "entry", &bentry, err, err_cap)) {
                goto fail;
            }
            if (!sc_pkg_valid_name(bname)) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid [[bin]] name '%s'", bname);
                goto fail;
            }
            for (size_t k = 0; k < out->bin_count; ++k) {
                if (strcmp(out->bins[k].name, bname) == 0) {
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "duplicate [[bin]] name '%s'", bname);
                    goto fail;
                }
            }
            if (!sc_pkg_confine_path(pkg_root, bentry, true, nullptr, 0, err, err_cap)) goto fail;
            out->bins[out->bin_count++] = (ScPkgBin){ .name = pkg_strdup(bname), .entry = pkg_strdup(bentry) };
        }
    }

    if (!out->has_lib && out->bin_count == 0) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "manifest must declare [lib] or at least one [[bin]] target");
        goto fail;
    }

    /* [build] */
    const ScTomlValue *bld_v = sc_toml_table_get(&root->table, "build");
    if (bld_v != nullptr) {
        if (bld_v->kind != SC_TOML_TABLE) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[build] must be a table");
            goto fail;
        }
        static const char *const BLD_KEYS[] = { "default_backend", "trap_overflow", "werror" };
        if (!reject_unknown_keys(&bld_v->table, "[build]", BLD_KEYS, sizeof(BLD_KEYS) / sizeof(BLD_KEYS[0]), err, err_cap)) {
            goto fail;
        }
        out->has_build = true;
        const ScTomlValue *db = sc_toml_table_get(&bld_v->table, "default_backend");
        if (db != nullptr) {
            if (db->kind != SC_TOML_STRING) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "build.default_backend must be a string");
                goto fail;
            }
            if (strcmp(db->str, "filcc") == 0) out->default_backend = SC_BACKEND_FILCC;
            else if (strcmp(db->str, "native") == 0) out->default_backend = SC_BACKEND_NATIVE;
            else {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "build.default_backend must be \"filcc\" or \"native\"");
                goto fail;
            }
            out->has_default_backend = true;
        }
        const ScTomlValue *to = sc_toml_table_get(&bld_v->table, "trap_overflow");
        if (to != nullptr) {
            if (to->kind != SC_TOML_BOOL) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "build.trap_overflow must be a boolean");
                goto fail;
            }
            out->has_trap_overflow = true;
            out->trap_overflow = to->boolean;
        }
        const ScTomlValue *we = sc_toml_table_get(&bld_v->table, "werror");
        if (we != nullptr) {
            if (we->kind != SC_TOML_BOOL) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "build.werror must be a boolean");
                goto fail;
            }
            out->has_werror = true;
            out->werror = we->boolean;
        }
    }

    /* [registries] */
    const ScTomlValue *regs_v = sc_toml_table_get(&root->table, "registries");
    if (regs_v != nullptr) {
        if (regs_v->kind != SC_TOML_TABLE) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[registries] must be a table");
            goto fail;
        }
        if (regs_v->table.count > 0) {
            out->registries = calloc(regs_v->table.count, sizeof(*out->registries));
            if (out->registries == nullptr) abort();
        }
        static const char *const REG_KEYS[] = { "index" };
        for (size_t i = 0; i < regs_v->table.count; ++i) {
            const char *rname = regs_v->table.entries[i].key;
            const ScTomlValue *rv = regs_v->table.entries[i].val;
            if (!sc_pkg_valid_name(rname)) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid registry name '%s'", rname);
                goto fail;
            }
            const char *rurl = nullptr;
            if (rv->kind == SC_TOML_STRING) {
                rurl = rv->str;
            } else if (rv->kind == SC_TOML_TABLE) {
                if (!reject_unknown_keys(&rv->table, "[registries]", REG_KEYS, 1, err, err_cap)) goto fail;
                if (!get_req_str(&rv->table, "[registries]", "index", &rurl, err, err_cap)) goto fail;
            } else {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry '%s' must be a URL string or { index = \"...\" } table", rname);
                goto fail;
            }
            if (!sc_pkg_index_normalize_url(rurl, allow_file_urls, nullptr, 0, nullptr, 0, err, err_cap)) {
                goto fail;
            }
            out->registries[out->registry_count++] = (ScPkgRegistry){
                .name = pkg_strdup(rname),
                .index_url = pkg_strdup(rurl),
            };
        }
    }

    /* [dependencies] */
    const ScTomlValue *deps_v = sc_toml_table_get(&root->table, "dependencies");
    if (deps_v != nullptr) {
        if (deps_v->kind != SC_TOML_TABLE) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[dependencies] must be a table");
            goto fail;
        }
        if (deps_v->table.count > 0) {
            out->deps = calloc(deps_v->table.count, sizeof(*out->deps));
            if (out->deps == nullptr) abort();
        }
        static const char *const DEP_KEYS[] = { "path", "url", "sha256", "version", "registry" };
        for (size_t i = 0; i < deps_v->table.count; ++i) {
            const char *dname = deps_v->table.entries[i].key;
            const ScTomlValue *dv = deps_v->table.entries[i].val;
            if (!sc_pkg_valid_name(dname)) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid dependency name '%s'", dname);
                goto fail;
            }
            if (dv->kind == SC_TOML_STRING) {
                ScSemverReq rq = {};
                if (!sc_semver_req_parse(dv->str, &rq, err, err_cap)) goto fail;
                sc_semver_req_destroy(&rq);
                out->deps[out->dep_count++] = (ScPkgDep){
                    .name = pkg_strdup(dname),
                    .kind = SC_PKG_DEP_REGISTRY,
                    .version_req = pkg_strdup(dv->str),
                };
                continue;
            }
            if (dv->kind != SC_TOML_TABLE) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "dependency '%s' must be a SemVer string or inline table", dname);
                goto fail;
            }
            if (!reject_unknown_keys(&dv->table, "[dependencies]", DEP_KEYS, sizeof(DEP_KEYS) / sizeof(DEP_KEYS[0]), err, err_cap)) {
                goto fail;
            }
            const ScTomlValue *dp = sc_toml_table_get(&dv->table, "path");
            const ScTomlValue *du = sc_toml_table_get(&dv->table, "url");
            const ScTomlValue *ds = sc_toml_table_get(&dv->table, "sha256");
            const ScTomlValue *dver = sc_toml_table_get(&dv->table, "version");
            const ScTomlValue *dreg = sc_toml_table_get(&dv->table, "registry");
            int modes = (dp != nullptr ? 1 : 0) + ((du != nullptr || ds != nullptr) ? 1 : 0) +
                        ((dver != nullptr || dreg != nullptr) ? 1 : 0);
            if (modes != 1) {
                if (err != nullptr && err_cap > 0) {
                    snprintf(err, err_cap, "dependency '%s' must specify exactly one of 'path', ('url' + 'sha256'), or 'version'", dname);
                }
                goto fail;
            }
            if (dp != nullptr) {
                if (dp->kind != SC_TOML_STRING || dp->str[0] == '\0' || dp->str[0] == '/' ||
                    strchr(dp->str, '\\') != nullptr) {
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "dependency '%s' path must be a non-empty relative path", dname);
                    goto fail;
                }
                out->deps[out->dep_count++] = (ScPkgDep){
                    .name = pkg_strdup(dname),
                    .kind = SC_PKG_DEP_PATH,
                    .path = pkg_strdup(dp->str),
                };
            } else if (du != nullptr || ds != nullptr) {
                if (du == nullptr || du->kind != SC_TOML_STRING || ds == nullptr || ds->kind != SC_TOML_STRING) {
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "URL dependency '%s' requires both 'url' and 'sha256'", dname);
                    goto fail;
                }
                if (!valid_dep_url(du->str, allow_file_urls, err, err_cap)) goto fail;
                if (!sc_pkg_valid_sha256_hex(ds->str)) {
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "dependency '%s' sha256 must be 64 lowercase hex characters", dname);
                    goto fail;
                }
                ScPkgDep dep = {
                    .name = pkg_strdup(dname),
                    .kind = SC_PKG_DEP_URL,
                    .url = pkg_strdup(du->str),
                };
                memcpy(dep.sha256, ds->str, 65);
                out->deps[out->dep_count++] = dep;
            } else {
                if (dver == nullptr || dver->kind != SC_TOML_STRING) {
                    if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry dependency '%s' requires a 'version' SemVer string", dname);
                    goto fail;
                }
                ScSemverReq rq = {};
                if (!sc_semver_req_parse(dver->str, &rq, err, err_cap)) goto fail;
                sc_semver_req_destroy(&rq);
                char *reg_copy = nullptr;
                if (dreg != nullptr) {
                    if (dreg->kind != SC_TOML_STRING || !sc_pkg_valid_name(dreg->str)) {
                        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "dependency '%s' registry must be a valid registry name", dname);
                        goto fail;
                    }
                    reg_copy = pkg_strdup(dreg->str);
                }
                out->deps[out->dep_count++] = (ScPkgDep){
                    .name = pkg_strdup(dname),
                    .kind = SC_PKG_DEP_REGISTRY,
                    .version_req = pkg_strdup(dver->str),
                    .registry = reg_copy,
                };
            }
        }
    }

    /* [filc_c] */
    const ScTomlValue *fc_v = sc_toml_table_get(&root->table, "filc_c");
    if (fc_v != nullptr) {
        if (out->safety == SC_PKG_SAFETY_PURE) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[filc_c] is forbidden when package.safety = \"pure\"");
            goto fail;
        }
        if (fc_v->kind != SC_TOML_TABLE) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[filc_c] must be a table");
            goto fail;
        }
        static const char *const FC_KEYS[] = {
            "c_sources", "sources", "c_include_dirs", "include_dirs",
            "headers", "cflags", "exported_symbols", "filc_sys_libs"
        };
        if (!reject_unknown_keys(&fc_v->table, "[filc_c]", FC_KEYS, sizeof(FC_KEYS) / sizeof(FC_KEYS[0]), err, err_cap)) {
            goto fail;
        }
        if (sc_toml_table_get(&fc_v->table, "c_sources") != nullptr &&
            sc_toml_table_get(&fc_v->table, "sources") != nullptr) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[filc_c] cannot specify both 'c_sources' and 'sources'");
            goto fail;
        }
        if (sc_toml_table_get(&fc_v->table, "c_include_dirs") != nullptr &&
            sc_toml_table_get(&fc_v->table, "include_dirs") != nullptr) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[filc_c] cannot specify both 'c_include_dirs' and 'include_dirs'");
            goto fail;
        }
        const char *src_key = sc_toml_table_get(&fc_v->table, "c_sources") != nullptr ? "c_sources" : "sources";
        const char *inc_key = sc_toml_table_get(&fc_v->table, "c_include_dirs") != nullptr ? "c_include_dirs" : "include_dirs";
        out->has_filc_c = true;
        if (!parse_rel_path_array(&fc_v->table, "[filc_c]", src_key, false, pkg_root, true,
                                  &out->filc_c_sources, &out->filc_c_source_count, err, err_cap) ||
            !parse_rel_path_array(&fc_v->table, "[filc_c]", inc_key, false, pkg_root, false,
                                  &out->filc_c_include_dirs, &out->filc_c_include_dir_count, err, err_cap) ||
            !parse_rel_path_array(&fc_v->table, "[filc_c]", "headers", false, pkg_root, true,
                                  &out->filc_c_headers, &out->filc_c_header_count, err, err_cap)) {
            goto fail;
        }
        const ScTomlValue *cf_v = sc_toml_table_get(&fc_v->table, "cflags");
        if (cf_v != nullptr) {
            if (cf_v->kind != SC_TOML_ARRAY) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[filc_c].cflags must be an array of strings");
                goto fail;
            }
            if (cf_v->array.count > 0) {
                out->filc_c_cflags = calloc(cf_v->array.count, sizeof(*out->filc_c_cflags));
                if (out->filc_c_cflags == nullptr) abort();
                for (size_t i = 0; i < cf_v->array.count; ++i) {
                    const ScTomlValue *el = cf_v->array.items[i];
                    if (el->kind != SC_TOML_STRING || !valid_cflag(el->str, err, err_cap)) goto fail;
                    out->filc_c_cflags[out->filc_c_cflag_count++] = pkg_strdup(el->str);
                }
            }
        }
        const ScTomlValue *es_v = sc_toml_table_get(&fc_v->table, "exported_symbols");
        if (es_v != nullptr) {
            if (es_v->kind != SC_TOML_ARRAY) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[filc_c].exported_symbols must be an array of strings");
                goto fail;
            }
            if (es_v->array.count > 0) {
                out->filc_c_exported_symbols = calloc(es_v->array.count, sizeof(*out->filc_c_exported_symbols));
                if (out->filc_c_exported_symbols == nullptr) abort();
                for (size_t i = 0; i < es_v->array.count; ++i) {
                    const ScTomlValue *el = es_v->array.items[i];
                    if (el->kind != SC_TOML_STRING || !valid_c_symbol(el->str)) {
                        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid C symbol in [filc_c].exported_symbols[%zu]", i);
                        goto fail;
                    }
                    out->filc_c_exported_symbols[out->filc_c_exported_symbol_count++] = pkg_strdup(el->str);
                }
            }
        }
        const ScTomlValue *sl_v = sc_toml_table_get(&fc_v->table, "filc_sys_libs");
        if (sl_v != nullptr) {
            if (sl_v->kind != SC_TOML_ARRAY) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[filc_c].filc_sys_libs must be an array of strings");
                goto fail;
            }
            if (sl_v->array.count > SC_MAX_FILC_SYS_LIBS) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "[filc_c].filc_sys_libs exceeds limit (%zu)", SC_MAX_FILC_SYS_LIBS);
                goto fail;
            }
            if (sl_v->array.count > 0) {
                out->filc_c_sys_libs = calloc(sl_v->array.count, sizeof(*out->filc_c_sys_libs));
                if (out->filc_c_sys_libs == nullptr) abort();
                for (size_t i = 0; i < sl_v->array.count; ++i) {
                    const ScTomlValue *el = sl_v->array.items[i];
                    if (el->kind != SC_TOML_STRING || !sc_cbackend_valid_sys_lib(el->str)) {
                        if (err != nullptr && err_cap > 0) {
                            snprintf(err, err_cap,
                                     "disallowed [filc_c].filc_sys_libs entry '%s' (allowlisted: m, z, pthread)",
                                     (el->kind == SC_TOML_STRING && el->str != nullptr) ? el->str : "");
                        }
                        goto fail;
                    }
                    out->filc_c_sys_libs[out->filc_c_sys_lib_count++] = pkg_strdup(el->str);
                }
            }
        }
    }

    sc_toml_free(root);
    return true;

fail:
    sc_toml_free(root);
    sc_pkg_manifest_destroy(out);
    return false;
}

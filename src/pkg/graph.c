#define _XOPEN_SOURCE 700

#include "pkg/graph.h"
#include "pkg/cache.h"
#include "pkg/fetch.h"
#include "pkg/lockfile.h"
#include "pkg/resolve.h"
#include "pkg/semver.h"
#include "driver/version.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char *gr_strdup(const char *s) {
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    if (p == nullptr) abort();
    memcpy(p, s, n + 1);
    return p;
}

void sc_pkg_graph_destroy(ScPkgGraph *g) {
    if (g == nullptr) return;
    for (size_t i = 0; i < g->count; ++i) {
        sc_pkg_manifest_destroy(&g->nodes[i].manifest);
        free(g->nodes[i].root_dir);
        free(g->nodes[i].source);
        free(g->nodes[i].dep_indices);
    }
    free(g->nodes);
    free(g->topo_order);
    *g = (ScPkgGraph){};
}

typedef struct Resolver {
    ScPkgGraph *g;
    const ScPkgResolveOpts *opts;
    ScPkgResolution registry_res;
    char cache_root[PATH_MAX];
    bool has_cache_root;
    size_t stack[SC_PKG_MAX_PACKAGES];
    size_t stack_len;
    bool visited[SC_PKG_MAX_PACKAGES];
    bool in_stack[SC_PKG_MAX_PACKAGES];
    const char *registries[SC_PKG_MAX_PACKAGES]; /* Origin.registry of each node. */
    char *err;
    size_t err_cap;
} Resolver;

/* Where a package was found. One at a `path` inside an archive shares that of the archive. */
typedef struct Origin {
    const char *archive_root; /* Unpacked archive that holds it, or nullptr for a package of the user's. */
    const char *registry;     /* Source of the registry that listed the archive, or nullptr. */
} Origin;

static size_t find_node(const ScPkgGraph *g, const char *name) {
    for (size_t i = 0; i < g->count; ++i) {
        if (strcmp(g->nodes[i].manifest.name, name) == 0) return i;
    }
    return SIZE_MAX;
}

static bool ensure_cache_root_loaded(Resolver *r) {
    if (r->has_cache_root) return true;
    if (r->opts != nullptr && r->opts->cache_root != nullptr && r->opts->cache_root[0] != '\0') {
        int n = snprintf(r->cache_root, sizeof(r->cache_root), "%s", r->opts->cache_root);
        if (n <= 0 || (size_t)n >= sizeof(r->cache_root)) return false;
        r->has_cache_root = true;
        return true;
    }
    if (!sc_pkg_cache_root(r->cache_root, sizeof(r->cache_root), r->err, r->err_cap)) return false;
    r->has_cache_root = true;
    return true;
}

static const ScPkgGraph *g_dep_sort_graph = nullptr;
static int cmp_dep_idx(const void *a, const void *b) {
    size_t ia = *(const size_t *)a;
    size_t ib = *(const size_t *)b;
    return strcmp(g_dep_sort_graph->nodes[ia].manifest.name,
                  g_dep_sort_graph->nodes[ib].manifest.name);
}

/* Finds the package that the solver chose for a registry dependency of m, and checks that
 * it is from the right registry and of a version that fits. The solver saw neither the
 * packages from a `url` nor the manifests of registry packages, only their index entries. */
static const ScPkgResolvedPkg *find_registry_dep(const Resolver *r, const ScPkgManifest *m, const ScPkgDep *dep,
                                                 const char *registry) {
    char *err = r->err;
    size_t cap = err != nullptr ? r->err_cap : 0;
    char base[PATH_MAX], source[PATH_MAX + 16], why[512] = {};
    if (!sc_pkg_manifest_dep_registry(m, &r->g->nodes[0].manifest, registry, dep,
                                      r->opts != nullptr && r->opts->allow_file_urls,
                                      base, sizeof(base), source, sizeof(source), why, sizeof(why))) {
        if (cap > 0) snprintf(err, cap, "package '%s' requires '%s' '%s': %s", m->name, dep->name, dep->version_req, why);
        return nullptr;
    }
    const ScPkgResolvedPkg *found = sc_pkg_resolution_find(&r->registry_res, dep->name);
    if (found == nullptr) {
        if (cap > 0) {
            snprintf(err, cap, "package '%s' requires '%s' '%s' from registry '%s', but %s", m->name, dep->name,
                     dep->version_req, source,
                     registry != nullptr ? "its registry entry does not list that dependency"
                                         : "no version was selected, because the dependencies of a 'url' package are not "
                                           "solved; add it to the app's [dependencies]");
        }
        return nullptr;
    }
    if (strcmp(found->source, source) != 0) {
        if (cap > 0) {
            snprintf(err, cap, "package '%s' requires '%s' '%s' from registry '%s', but '%s' %s was selected from registry '%s'",
                     m->name, dep->name, dep->version_req, source, dep->name, found->version, found->source);
        }
        return nullptr;
    }
    ScSemverReq req = {};
    ScSemver version = {};
    bool fits = sc_semver_req_parse(dep->version_req, &req, nullptr, 0) &&
                sc_semver_parse(found->version, &version, nullptr, 0) && sc_semver_req_matches(&req, &version);
    sc_semver_req_destroy(&req);
    sc_semver_destroy(&version);
    if (!fits) {
        if (cap > 0) {
            snprintf(err, cap, "package '%s' requires '%s' '%s' from registry '%s', but version %s was selected",
                     m->name, dep->name, dep->version_req, source, found->version);
        }
        return nullptr;
    }
    return found;
}

/* Checks a finished node again for a dependent that found the same archive in another way,
 * since its dependencies may then have to come from another registry. */
static bool recheck_registry_deps(const Resolver *r, size_t idx, const char *registry) {
    const ScPkgManifest *m = &r->g->nodes[idx].manifest;
    for (size_t i = 0; i < m->dep_count; ++i) {
        const ScPkgDep *dep = &m->deps[i];
        if (dep->kind == SC_PKG_DEP_REGISTRY && find_registry_dep(r, m, dep, registry) == nullptr) return false;
        if (dep->kind == SC_PKG_DEP_PATH && !recheck_registry_deps(r, find_node(r->g, dep->name), registry)) return false;
    }
    return true;
}

/* Whether `path`, followed from the package at pkg_root, never leaves the archive around it.
 * The text alone decides on "..", so nothing outside is looked at. Symbolic links count too. */
static bool stays_in_archive(const char *archive_root, const char *pkg_root, const char *path) {
    size_t root_len = strlen(archive_root);
    size_t depth = 0;
    for (const char *p = pkg_root + root_len; *p != '\0'; ++p) depth += *p == '/';
    if (path[0] == '/') return false;
    for (const char *p = path; *p != '\0'; p += strspn(p, "/")) {
        size_t len = strcspn(p, "/");
        if (len == 2 && memcmp(p, "..", 2) == 0) {
            if (depth == 0) return false;
            --depth;
        } else if (len != 1 || p[0] != '.') {
            ++depth;
        }
        p += len;
    }
    char joined[PATH_MAX], target[PATH_MAX];
    int n = snprintf(joined, sizeof(joined), "%s/%s", pkg_root, path);
    if (n <= 0 || (size_t)n >= sizeof(joined)) return false;
    if (realpath(joined, target) == nullptr) return true; /* resolve_node reports a missing directory. */
    return strncmp(target, archive_root, root_len) == 0 && (target[root_len] == '\0' || target[root_len] == '/');
}

static bool resolve_node(Resolver *r,
                         const char *pkg_dir,
                         const char *expected_name,
                         const char *expected_version,
                         const char *expected_tree_sha,
                         const char *source_label,
                         const char archive_sha256[65],
                         Origin origin,
                         size_t *out_idx) {
    char canon_dir[PATH_MAX];
    if (realpath(pkg_dir, canon_dir) == nullptr) {
        if (r->err != nullptr && r->err_cap > 0) snprintf(r->err, r->err_cap, "cannot resolve package directory '%s'", pkg_dir);
        return false;
    }

    ScPkgManifestOpts mopts = { .allow_file_urls = r->opts != nullptr && r->opts->allow_file_urls };
    ScPkgManifest manifest = {};
    if (!sc_pkg_manifest_load(canon_dir, &mopts, &manifest, r->err, r->err_cap)) return false;

    if (expected_name != nullptr && strcmp(manifest.name, expected_name) != 0) {
        if (r->err != nullptr && r->err_cap > 0) {
            snprintf(r->err, r->err_cap, "dependency declared as '%s' has manifest package.name '%s'",
                     expected_name, manifest.name);
        }
        sc_pkg_manifest_destroy(&manifest);
        return false;
    }
    if (expected_version != nullptr && strcmp(manifest.version, expected_version) != 0) {
        if (r->err != nullptr && r->err_cap > 0) {
            snprintf(r->err, r->err_cap, "registry package '%s' resolved version %s but archive manifest declares %s",
                     manifest.name, expected_version, manifest.version);
        }
        sc_pkg_manifest_destroy(&manifest);
        return false;
    }
    if (manifest.min_compiler != nullptr) {
        ScSemver req_c = {}, cur_c = {};
        if (sc_semver_parse(manifest.min_compiler, &req_c, nullptr, 0) &&
            sc_semver_parse(SC_VERSION, &cur_c, nullptr, 0)) {
            int cmp = sc_semver_cmp(&cur_c, &req_c);
            sc_semver_destroy(&req_c);
            sc_semver_destroy(&cur_c);
            if (cmp < 0) {
                if (r->err != nullptr && r->err_cap > 0) {
                    snprintf(r->err, r->err_cap, "package '%s' %s requires min_compiler %s, but current safec23 is %s",
                             manifest.name, manifest.version, manifest.min_compiler, SC_VERSION);
                }
                sc_pkg_manifest_destroy(&manifest);
                return false;
            }
        } else {
            sc_semver_destroy(&req_c);
            sc_semver_destroy(&cur_c);
        }
    }

    /* Check if package name already exists in graph (diamond or cycle or conflict). */
    size_t existing = find_node(r->g, manifest.name);
    if (existing != SIZE_MAX) {
        if (r->in_stack[existing]) {
            if (r->err != nullptr && r->err_cap > 0) {
                size_t pos = 0;
                int n = snprintf(r->err, r->err_cap, "dependency cycle detected: ");
                if (n > 0) pos = (size_t)n;
                bool started = false;
                for (size_t s = 0; s < r->stack_len; ++s) {
                    if (r->stack[s] == existing) started = true;
                    if (started && pos < r->err_cap) {
                        n = snprintf(r->err + pos, r->err_cap - pos, "%s -> ",
                                     r->g->nodes[r->stack[s]].manifest.name);
                        if (n > 0) pos += (size_t)n;
                    }
                }
                if (pos < r->err_cap) snprintf(r->err + pos, r->err_cap - pos, "%s", manifest.name);
            }
            sc_pkg_manifest_destroy(&manifest);
            return false;
        }
        const ScPkgNode *prev = &r->g->nodes[existing];
        if (strcmp(prev->manifest.version, manifest.version) != 0 ||
            prev->manifest.safety != manifest.safety ||
            strcmp(prev->root_dir, canon_dir) != 0 ||
            strcmp(prev->archive_sha256, archive_sha256) != 0) {
            if (r->err != nullptr && r->err_cap > 0) {
                snprintf(r->err, r->err_cap,
                         "conflicting versions/sources for package '%s': %s (%s) vs %s (%s)",
                         manifest.name, prev->manifest.version, prev->source,
                         manifest.version, source_label);
            }
            sc_pkg_manifest_destroy(&manifest);
            return false;
        }
        sc_pkg_manifest_destroy(&manifest);
        const char *before = r->registries[existing];
        bool same_registry = before == origin.registry ||
                             (before != nullptr && origin.registry != nullptr && strcmp(before, origin.registry) == 0);
        if (!same_registry && !recheck_registry_deps(r, existing, origin.registry)) return false;
        *out_idx = existing;
        return true;
    }

    if (r->g->count >= SC_PKG_MAX_PACKAGES) {
        if (r->err != nullptr && r->err_cap > 0) {
            snprintf(r->err, r->err_cap, "package graph exceeds limit (%zu packages)", SC_PKG_MAX_PACKAGES);
        }
        sc_pkg_manifest_destroy(&manifest);
        return false;
    }

    char tree_hash[65] = {};
    if (!sc_pkg_compute_tree_sha256(canon_dir, &manifest, tree_hash, r->err, r->err_cap)) {
        sc_pkg_manifest_destroy(&manifest);
        return false;
    }
    if (expected_tree_sha != nullptr && expected_tree_sha[0] != '\0' &&
        strcmp(tree_hash, expected_tree_sha) != 0) {
        if (r->err != nullptr && r->err_cap > 0) {
            snprintf(r->err, r->err_cap, "tree_sha256 mismatch for '%s' %s: index %s vs extracted %s",
                     manifest.name, manifest.version, expected_tree_sha, tree_hash);
        }
        sc_pkg_manifest_destroy(&manifest);
        return false;
    }

    if (r->g->count >= r->g->cap) {
        size_t nc = r->g->cap == 0 ? 16 : r->g->cap * 2;
        ScPkgNode *nn = realloc(r->g->nodes, nc * sizeof(*nn));
        if (nn == nullptr) abort();
        r->g->nodes = nn;
        r->g->cap = nc;
    }
    size_t idx = r->g->count++;
    ScPkgNode *node = &r->g->nodes[idx];
    *node = (ScPkgNode){
        .manifest = manifest,
        .root_dir = gr_strdup(canon_dir),
        .source = gr_strdup(source_label),
    };
    if (archive_sha256[0] != '\0') memcpy(node->archive_sha256, archive_sha256, 65);
    memcpy(node->tree_sha256, tree_hash, 65);
    r->registries[idx] = origin.registry;
    if (archive_sha256[0] != '\0') origin.archive_root = node->root_dir; /* The top of an archive of its own. */

    if (node->manifest.safety == SC_PKG_SAFETY_FILC_C) {
        r->g->effective_safety = SC_PKG_SAFETY_FILC_C;
    }
    if (node->manifest.has_filc_c && node->manifest.filc_c_source_count > 0) {
        r->g->has_filc_c_bridge = true;
    }

    r->in_stack[idx] = true;
    r->stack[r->stack_len++] = idx;

    size_t dep_count = r->g->nodes[idx].manifest.dep_count;
    size_t *dep_indices = dep_count > 0 ? calloc(dep_count, sizeof(*dep_indices)) : nullptr;
    if (dep_count > 0 && dep_indices == nullptr) abort();

    /* Sort dependency iteration order by name for deterministic resolution. */
    size_t *dep_order = dep_count > 0 ? malloc(dep_count * sizeof(*dep_order)) : nullptr;
    if (dep_count > 0 && dep_order == nullptr) abort();
    for (size_t d = 0; d < dep_count; ++d) dep_order[d] = d;
    for (size_t a = 0; a < dep_count; ++a) {
        for (size_t b = a + 1; b < dep_count; ++b) {
            if (strcmp(r->g->nodes[idx].manifest.deps[dep_order[a]].name,
                       r->g->nodes[idx].manifest.deps[dep_order[b]].name) > 0) {
                size_t tmp = dep_order[a];
                dep_order[a] = dep_order[b];
                dep_order[b] = tmp;
            }
        }
    }

    for (size_t di = 0; di < dep_count; ++di) {
        /* Re-fetch pointer after recursive realloc of r->g->nodes. */
        const ScPkgDep *dep = &r->g->nodes[idx].manifest.deps[dep_order[di]];
        char dep_dir[PATH_MAX];
        char dep_source[PATH_MAX + 32];
        char dep_archive_sha[65] = {};
        const char *dep_expected_ver = nullptr;
        const char *dep_expected_tree = nullptr;
        Origin dep_origin = {};
        if (dep->kind == SC_PKG_DEP_PATH) {
            if (origin.archive_root != nullptr &&
                !stays_in_archive(origin.archive_root, r->g->nodes[idx].root_dir, dep->path)) {
                if (r->err != nullptr && r->err_cap > 0) {
                    snprintf(r->err, r->err_cap, "path '%s' of dependency '%s' leads outside the downloaded archive that holds package '%s'",
                             dep->path, dep->name, r->g->nodes[idx].manifest.name);
                }
                free(dep_indices);
                free(dep_order);
                return false;
            }
            dep_origin = origin;
            int dn = snprintf(dep_dir, sizeof(dep_dir), "%s/%s", r->g->nodes[idx].root_dir, dep->path);
            int sn = snprintf(dep_source, sizeof(dep_source), "path:%s", dep->path);
            if (dn <= 0 || (size_t)dn >= sizeof(dep_dir) || sn <= 0 || (size_t)sn >= sizeof(dep_source)) {
                free(dep_indices);
                free(dep_order);
                return false;
            }
        } else if (dep->kind == SC_PKG_DEP_URL) {
            if (!ensure_cache_root_loaded(r)) {
                free(dep_indices);
                free(dep_order);
                return false;
            }
            bool allow_fetch = r->opts != nullptr && r->opts->allow_fetch;
            bool allow_file = r->opts != nullptr && r->opts->allow_file_urls;
            if (!sc_pkg_ensure_cached(r->cache_root, dep->url, dep->sha256,
                                      allow_file, allow_fetch,
                                      dep_dir, sizeof(dep_dir), r->err, r->err_cap)) {
                free(dep_indices);
                free(dep_order);
                return false;
            }
            int sn = snprintf(dep_source, sizeof(dep_source), "url:%s", dep->url);
            if (sn <= 0 || (size_t)sn >= sizeof(dep_source)) {
                free(dep_indices);
                free(dep_order);
                return false;
            }
            memcpy(dep_archive_sha, dep->sha256, 65);
        } else {
            const ScPkgResolvedPkg *rp = find_registry_dep(r, &r->g->nodes[idx].manifest, dep, origin.registry);
            if (rp == nullptr) {
                free(dep_indices);
                free(dep_order);
                return false;
            }
            if (!ensure_cache_root_loaded(r)) {
                free(dep_indices);
                free(dep_order);
                return false;
            }
            bool allow_fetch = r->opts != nullptr && r->opts->allow_fetch;
            bool allow_file = r->opts != nullptr && r->opts->allow_file_urls;
            if (!sc_pkg_ensure_cached(r->cache_root, rp->dl_url, rp->cksum,
                                      allow_file, allow_fetch,
                                      dep_dir, sizeof(dep_dir), r->err, r->err_cap)) {
                free(dep_indices);
                free(dep_order);
                return false;
            }
            int sn = snprintf(dep_source, sizeof(dep_source), "%s", rp->source);
            if (sn <= 0 || (size_t)sn >= sizeof(dep_source)) {
                free(dep_indices);
                free(dep_order);
                return false;
            }
            memcpy(dep_archive_sha, rp->cksum, 65);
            dep_expected_ver = rp->version;
            dep_expected_tree = rp->tree_cksum;
            dep_origin.registry = rp->source;
        }

        size_t child_idx = SIZE_MAX;
        if (!resolve_node(r, dep_dir, dep->name, dep_expected_ver, dep_expected_tree,
                          dep_source, dep_archive_sha, dep_origin, &child_idx)) {
            free(dep_indices);
            free(dep_order);
            return false;
        }
        dep_indices[di] = child_idx;
    }
    free(dep_order);

    if (dep_count > 1) {
        g_dep_sort_graph = r->g;
        qsort(dep_indices, dep_count, sizeof(*dep_indices), cmp_dep_idx);
        g_dep_sort_graph = nullptr;
    }
    r->g->nodes[idx].dep_indices = dep_indices;
    r->g->nodes[idx].dep_count = dep_count;

    r->stack_len--;
    r->in_stack[idx] = false;
    r->visited[idx] = true;
    r->g->topo_order[r->g->topo_count++] = idx;
    *out_idx = idx;
    return true;
}

static bool find_filc_c_path(const ScPkgGraph *g, size_t cur,
                             size_t *chain, size_t *chain_len, bool *seen) {
    chain[(*chain_len)++] = cur;
    if (g->nodes[cur].manifest.safety == SC_PKG_SAFETY_FILC_C) return true;
    seen[cur] = true;
    for (size_t d = 0; d < g->nodes[cur].dep_count; ++d) {
        size_t next = g->nodes[cur].dep_indices[d];
        if (!seen[next] && find_filc_c_path(g, next, chain, chain_len, seen)) return true;
    }
    (*chain_len)--;
    return false;
}

static bool enforce_safety_tiers(const ScPkgGraph *g, char *err, size_t err_cap) {
    for (size_t i = 0; i < g->count; ++i) {
        if (g->nodes[i].manifest.safety != SC_PKG_SAFETY_PURE) continue;
        size_t chain[SC_PKG_MAX_PACKAGES];
        size_t chain_len = 0;
        bool seen[SC_PKG_MAX_PACKAGES] = {};
        if (find_filc_c_path(g, i, chain, &chain_len, seen)) {
            if (err != nullptr && err_cap > 0) {
                size_t pos = 0;
                int n = snprintf(err, err_cap, "safety-tier violation: pure package cannot depend on filc-c package: ");
                if (n > 0) pos = (size_t)n;
                for (size_t k = 0; k < chain_len && pos < err_cap; ++k) {
                    const ScPkgNode *node = &g->nodes[chain[k]];
                    n = snprintf(err + pos, err_cap - pos, "%s%s (%s)",
                                 k > 0 ? " -> " : "",
                                 node->manifest.name,
                                 sc_pkg_safety_str(node->manifest.safety));
                    if (n > 0) pos += (size_t)n;
                }
            }
            return false;
        }
    }
    return true;
}

static bool enforce_unique_filc_exports(const ScPkgGraph *g, char *err, size_t err_cap) {
    for (size_t i = 0; i < g->count; ++i) {
        const ScPkgNode *a = &g->nodes[i];
        if (!a->manifest.has_filc_c || a->manifest.filc_c_exported_symbol_count == 0) continue;
        for (size_t j = i + 1; j < g->count; ++j) {
            const ScPkgNode *b = &g->nodes[j];
            if (!b->manifest.has_filc_c || b->manifest.filc_c_exported_symbol_count == 0) continue;
            for (size_t sa = 0; sa < a->manifest.filc_c_exported_symbol_count; ++sa) {
                for (size_t sb = 0; sb < b->manifest.filc_c_exported_symbol_count; ++sb) {
                    if (strcmp(a->manifest.filc_c_exported_symbols[sa],
                               b->manifest.filc_c_exported_symbols[sb]) == 0) {
                        if (err != nullptr && err_cap > 0) {
                            snprintf(err, err_cap,
                                     "duplicate [filc_c].exported_symbols entry '%s' declared by packages '%s' and '%s'",
                                     a->manifest.filc_c_exported_symbols[sa],
                                     a->manifest.name,
                                     b->manifest.name);
                        }
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

bool sc_pkg_graph_resolve(const char *root_dir,
                          const ScPkgResolveOpts *opts,
                          ScPkgGraph *out,
                          char *err,
                          size_t err_cap) {
    *out = (ScPkgGraph){ .effective_safety = SC_PKG_SAFETY_PURE };
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    out->topo_order = calloc(SC_PKG_MAX_PACKAGES, sizeof(*out->topo_order));
    if (out->topo_order == nullptr) abort();

    Resolver r = {
        .g = out,
        .opts = opts,
        .err = err,
        .err_cap = err_cap,
    };

    /* Pre-solve any registry dependencies purely from sparse-index metadata
     * BEFORE downloading any tarball. */
    char canon_root[PATH_MAX];
    if (realpath(root_dir, canon_root) != nullptr) {
        ScPkgManifestOpts mopts = { .allow_file_urls = opts != nullptr && opts->allow_file_urls };
        ScPkgManifest root_m = {};
        if (sc_pkg_manifest_load(canon_root, &mopts, &root_m, err, err_cap)) {
            if (ensure_cache_root_loaded(&r)) {
                ScPkgLockfile existing_lf = {};
                bool have_lf = false;
                if (opts != nullptr && opts->honor_lockfile) {
                    char lf_path[PATH_MAX];
                    int ln = snprintf(lf_path, sizeof(lf_path), "%s/safec23.lock", canon_root);
                    struct stat st;
                    if (ln > 0 && (size_t)ln < sizeof(lf_path) && lstat(lf_path, &st) == 0 && S_ISREG(st.st_mode)) {
                        char lf_err[256] = {};
                        if (sc_pkg_lockfile_read(lf_path, &existing_lf, lf_err, sizeof(lf_err))) {
                            have_lf = true;
                        }
                    }
                }
                ScPkgSolverOpts sopts = {
                    .cache_root = r.cache_root,
                    .allow_file_urls = opts != nullptr && opts->allow_file_urls,
                    .refresh_index = opts != nullptr && opts->refresh_index,
                    .honor_lockfile = opts != nullptr && opts->honor_lockfile,
                    .lockfile = have_lf ? &existing_lf : nullptr,
                };
                bool solved = sc_pkg_resolve_registry(canon_root, &root_m, &sopts, &r.registry_res, err, err_cap);
                if (have_lf) sc_pkg_lockfile_destroy(&existing_lf);
                sc_pkg_manifest_destroy(&root_m);
                if (!solved) {
                    sc_pkg_resolution_destroy(&r.registry_res);
                    sc_pkg_graph_destroy(out);
                    return false;
                }
            } else {
                sc_pkg_manifest_destroy(&root_m);
                sc_pkg_graph_destroy(out);
                return false;
            }
        } else {
            /* Let resolve_node report manifest error cleanly (err already set). */
            sc_pkg_graph_destroy(out);
            return false;
        }
    }

    char empty_sha[65] = {};
    size_t root_idx = SIZE_MAX;
    bool ok = resolve_node(&r, root_dir, nullptr, nullptr, nullptr, "root", empty_sha, (Origin){}, &root_idx);
    sc_pkg_resolution_destroy(&r.registry_res);
    if (!ok) {
        sc_pkg_graph_destroy(out);
        return false;
    }
    out->root_index = root_idx;

    if (!enforce_safety_tiers(out, err, err_cap) ||
        !enforce_unique_filc_exports(out, err, err_cap)) {
        sc_pkg_graph_destroy(out);
        return false;
    }
    return true;
}

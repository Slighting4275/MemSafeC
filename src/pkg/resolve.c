/*
 * The C API of resolve.h over the Safe C23 solver in resolve.sc. The solver
 * searches. This file answers what it asks: it loads packages from the index and
 * applies SemVer (semver.h). It also collects the requirements of the packages on
 * disk, owns the memory and words the errors.
 */

#define _XOPEN_SOURCE 700

#include "pkg/resolve.h"
#include "resolve_sc.h" /* Generated from resolve.sc by the bootstrap. */
#include "pkg/index.h"
#include "pkg/semver.h"
#include "driver/version.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Same values as the limits in resolve.sc; selfhost_wf_test checks both sides. */
static constexpr size_t SC_SOLVER_MAX_BACKTRACKS = 4096;
static constexpr size_t SC_SOLVER_MAX_PKGS = 256;
static_assert(sizeof(((struct RsSearch){}).chosen) / sizeof(struct RsChoice) == SC_SOLVER_MAX_PKGS);
static_assert(sizeof(((struct RsBlocked){}).kept) / sizeof(size_t) == RS_TIER_AND_COMPILER + 1);

static void *allocate(size_t count, size_t size) {
    void *p = calloc(count > 0 ? count : 1, size);
    if (p == nullptr) abort();
    return p;
}

/* Makes room for `more` items after the first `count`. */
static void *reserve(void *items, size_t count, size_t more, size_t *cap, size_t size) {
    if (more <= *cap - count) return items;
    size_t want = *cap > 16 ? *cap * 2 : 32;
    if (want < count + more) want = count + more;
    void *grown = realloc(items, want * size);
    if (grown == nullptr) abort();
    *cap = want;
    return grown;
}

static char *rs_strdup(const char *s) {
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    if (p == nullptr) abort();
    memcpy(p, s, n + 1);
    return p;
}

void sc_pkg_resolution_destroy(ScPkgResolution *res) {
    if (res == nullptr) return;
    for (size_t i = 0; i < res->count; ++i) {
        free(res->items[i].name);
        free(res->items[i].version);
        free(res->items[i].base_url);
        free(res->items[i].source);
        free(res->items[i].dl_url);
    }
    free(res->items);
    *res = (ScPkgResolution){};
}

const ScPkgResolvedPkg *sc_pkg_resolution_find(const ScPkgResolution *res, const char *name) {
    if (res == nullptr || name == nullptr) return nullptr;
    for (size_t i = 0; i < res->count; ++i) {
        if (strcmp(res->items[i].name, name) == 0) return &res->items[i];
    }
    return nullptr;
}

/* ==== Rejection diagnostics (shared by the solver and `pkg add`) ==== */

/* The order of two versions, or 0 if one is malformed. */
static int version_order(const char *a, const char *b) {
    ScSemver va = {}, vb = {};
    int order = sc_semver_parse(a, &va, nullptr, 0) && sc_semver_parse(b, &vb, nullptr, 0) ? sc_semver_cmp(&va, &vb) : 0;
    sc_semver_destroy(&va);
    sc_semver_destroy(&vb);
    return order;
}

bool sc_pkg_reject_note(ScPkgRejects *r, const ScPkgIndexEntry *ent, bool require_pure, bool allow_yanked) {
    bool too_new = ent->min_compiler != nullptr && version_order(SC_VERSION, ent->min_compiler) < 0;
    enum RsBlock block = sc_resolve_core_block(ent->yanked, ent->safety_tier == SC_PKG_SAFETY_FILC_C, too_new,
                                               require_pure, allow_yanked);
    if (block == RS_USABLE) return false;
    const ScPkgIndexEntry **kept = block == RS_YANKED     ? &r->yanked
                                   : block == RS_TIER     ? &r->tier
                                   : block == RS_COMPILER ? &r->compiler
                                                          : &r->tier_and_compiler;
    if (*kept == nullptr ||
        sc_resolve_core_tells_more(block, version_order(ent->vers, (*kept)->vers),
                                   block == RS_COMPILER ? version_order(ent->min_compiler, (*kept)->min_compiler) : 0)) {
        *kept = ent;
    }
    return true;
}

bool sc_pkg_reject_format(const ScPkgRejects *r, const char *name,
                          const char *pure_by, bool pure_by_is_local,
                          char *buf, size_t cap) {
    const char *by = pure_by != nullptr ? pure_by : "root";
    const char *hint = pure_by_is_local ? " (set safety = \"filc-c\" in safec23.toml to opt in)" : "";
    if (r->tier != nullptr) {
        snprintf(buf, cap,
                 "package '%s' (e.g. v%s) has safety = \"filc-c\", which is forbidden by 'pure' package '%s'%s",
                 name, r->tier->vers, by, hint);
    } else if (r->compiler != nullptr) {
        snprintf(buf, cap,
                 "package '%s' (e.g. v%s) requires min_compiler %s, but current safec23 is %s",
                 name, r->compiler->vers, r->compiler->min_compiler, SC_VERSION);
    } else if (r->tier_and_compiler != nullptr) {
        snprintf(buf, cap,
                 "package '%s' (e.g. v%s) requires min_compiler %s, but current safec23 is %s; "
                 "it also has safety = \"filc-c\", which is forbidden by 'pure' package '%s'%s",
                 name, r->tier_and_compiler->vers, r->tier_and_compiler->min_compiler, SC_VERSION, by, hint);
    } else if (r->yanked != nullptr) {
        snprintf(buf, cap, "matching versions of package '%s' exist (e.g. v%s), but all of them are yanked",
                 name, r->yanked->vers);
    } else {
        return false;
    }
    return true;
}

/* ==== What the solver works on ==== */

typedef struct Registry {
    char *base_url;
    char *source;
    ScPkgIndexConfig config;
} Registry;

typedef struct Package {
    ScPkgIndexPkg index; /* Its entries in descending order of precedence. */
    ScSemver *versions;  /* Parallel to them. */
} Package;

/* The strings of a requirement that only messages and SemVer need. */
typedef struct Origin {
    const char *requester;
    const char *text;
    const char *pure_by;   /* Nearest 'pure' package forcing the tier; nullptr when unrestricted. */
    bool pure_by_is_local; /* pure_by is the root or a path dependency (its manifest is editable). */
} Origin;

typedef struct Solver {
    const ScPkgSolverOpts *opts;
    ScSemver compiler;

    Registry *registries;
    size_t registry_count, registry_cap;

    /* The solver's tables. packages is parallel to core_packages, origins to requirements. */
    Package *packages;
    size_t package_count, package_cap;
    struct RsPackage *core_packages;
    size_t core_package_cap;
    struct RsEntry *entries;
    size_t entry_count, entry_cap;
    struct RsRequirement *requirements;
    Origin *origins;
    size_t requirement_count, requirement_cap, origin_cap;
    bool *matches;
    size_t match_count, match_cap;
    size_t *active;
    size_t active_cap;

    char **strings; /* Copied from manifests, which do not outlive the collection. */
    size_t string_count, string_cap;
} Solver;

static void solver_destroy(Solver *s) {
    sc_semver_destroy(&s->compiler);
    for (size_t i = 0; i < s->registry_count; ++i) {
        free(s->registries[i].base_url);
        free(s->registries[i].source);
        sc_pkg_index_config_destroy(&s->registries[i].config);
    }
    free(s->registries);
    for (size_t i = 0; i < s->package_count; ++i) {
        Package *p = &s->packages[i];
        for (size_t e = 0; e < p->index.count; ++e) sc_semver_destroy(&p->versions[e]);
        free(p->versions);
        sc_pkg_index_pkg_destroy(&p->index);
    }
    free(s->packages);
    free(s->core_packages);
    free(s->entries);
    free(s->requirements);
    free(s->origins);
    free(s->matches);
    free(s->active);
    for (size_t i = 0; i < s->string_count; ++i) free(s->strings[i]);
    free(s->strings);
}

static sc_slice_c_uint8_t bytes(const char *s) {
    return (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)s, .len = strlen(s) };
}

static const char *keep_string(Solver *s, const char *text) {
    s->strings = reserve(s->strings, s->string_count, 1, &s->string_cap, sizeof(*s->strings));
    return s->strings[s->string_count++] = rs_strdup(text);
}

static bool get_registry(Solver *s, const char *base_url, const char *source,
                         size_t *out_idx, char *err, size_t err_cap) {
    for (size_t i = 0; i < s->registry_count; ++i) {
        if (strcmp(s->registries[i].base_url, base_url) == 0) {
            *out_idx = i;
            return true;
        }
    }
    ScPkgIndexConfig config = {};
    if (!sc_pkg_index_load_config(s->opts->cache_root, base_url,
                                  s->opts->allow_file_urls, s->opts->refresh_index,
                                  &config, err, err_cap)) {
        return false;
    }
    s->registries = reserve(s->registries, s->registry_count, 1, &s->registry_cap, sizeof(*s->registries));
    *out_idx = s->registry_count;
    s->registries[s->registry_count++] = (Registry){
        .base_url = rs_strdup(base_url),
        .source = rs_strdup(source),
        .config = config,
    };
    return true;
}

/* All strings must outlive the solver's use of them. */
static void add_requirement(Solver *s, const char *name, size_t registry, bool ignored, Origin origin) {
    s->requirements = reserve(s->requirements, s->requirement_count, 1, &s->requirement_cap, sizeof(*s->requirements));
    s->origins = reserve(s->origins, s->requirement_count, 1, &s->origin_cap, sizeof(*s->origins));
    s->requirements[s->requirement_count] = (struct RsRequirement){
        .name = bytes(name), .registry = registry, .ignored = ignored, .needs_pure = origin.pure_by != nullptr,
    };
    s->origins[s->requirement_count++] = origin;
}

static const ScPkgLockEntry *find_lock_pin(const Solver *s, const char *name, const char *source) {
    if (!s->opts->honor_lockfile || s->opts->lockfile == nullptr) return nullptr;
    const ScPkgLockfile *lf = s->opts->lockfile;
    for (size_t i = 0; i < lf->package_count; ++i) {
        if (strcmp(lf->packages[i].name, name) == 0 &&
            strcmp(lf->packages[i].source, source) == 0) {
            return &lf->packages[i];
        }
    }
    return nullptr;
}

/* ==== Answers for the solver ==== */

typedef struct MinCompiler {
    ScSemver version;
    size_t entry;
} MinCompiler;

static int compare_min_compilers(const void *a, const void *b) {
    return sc_semver_cmp(&((const MinCompiler *)a)->version, &((const MinCompiler *)b)->version);
}

/* Ranks the entries that need a newer compiler by which they need, from 1. */
static void rank_compilers(const Solver *s, const ScPkgIndexPkg *pkg, struct RsEntry *entries) {
    MinCompiler *newer = allocate(pkg->count, sizeof(*newer));
    size_t count = 0;
    for (size_t e = 0; e < pkg->count; ++e) {
        MinCompiler m = { .entry = e };
        if (pkg->entries[e].min_compiler == nullptr ||
            !sc_semver_parse(pkg->entries[e].min_compiler, &m.version, nullptr, 0)) continue;
        if (sc_semver_cmp(&s->compiler, &m.version) < 0) newer[count++] = m;
        else sc_semver_destroy(&m.version);
    }
    qsort(newer, count, sizeof(*newer), compare_min_compilers);
    size_t rank = 1;
    for (size_t i = 0; i < count; ++i) {
        if (i > 0 && compare_min_compilers(&newer[i - 1], &newer[i]) != 0) ++rank;
        entries[newer[i].entry].compiler_rank = rank;
    }
    for (size_t i = 0; i < count; ++i) sc_semver_destroy(&newer[i].version);
    free(newer);
}

/* Appends a package with its entries, highest version first, and their requirements. */
static bool load_package(Solver *s, const char *name, size_t registry, char *err, size_t err_cap) {
    Package p = {};
    if (!sc_pkg_index_load_pkg(s->opts->cache_root, s->registries[registry].base_url, name,
                               s->opts->allow_file_urls, s->opts->refresh_index,
                               &p.index, err, err_cap)) {
        return false;
    }
    size_t count = p.index.count;
    p.versions = allocate(count, sizeof(*p.versions));
    for (size_t i = 0; i < count; ++i) {
        if (!sc_semver_parse(p.index.entries[i].vers, &p.versions[i], err, err_cap)) {
            for (size_t k = 0; k < i; ++k) sc_semver_destroy(&p.versions[k]);
            free(p.versions);
            sc_pkg_index_pkg_destroy(&p.index);
            return false;
        }
    }
    for (size_t i = 0; i < count; ++i) {
        for (size_t j = i + 1; j < count; ++j) {
            if (sc_semver_cmp(&p.versions[i], &p.versions[j]) < 0) {
                ScSemver tv = p.versions[i]; p.versions[i] = p.versions[j]; p.versions[j] = tv;
                ScPkgIndexEntry te = p.index.entries[i]; p.index.entries[i] = p.index.entries[j]; p.index.entries[j] = te;
            }
        }
    }

    s->entries = reserve(s->entries, s->entry_count, count, &s->entry_cap, sizeof(*s->entries));
    struct RsEntry *entries = s->entries + s->entry_count;
    for (size_t e = 0; e < count; ++e) {
        const ScPkgIndexEntry *ent = &p.index.entries[e];
        bool filc_c = ent->safety_tier == SC_PKG_SAFETY_FILC_C;
        entries[e] = (struct RsEntry){
            .version = bytes(ent->vers), .yanked = ent->yanked, .filc_c = filc_c,
            .first_requirement = s->requirement_count, .requirement_count = ent->dep_count,
        };
        for (size_t d = 0; d < ent->dep_count; ++d) {
            const ScPkgIndexDep *dep = &ent->deps[d];
            /* A filc-c entry is only ever chosen when nothing requires pure, so it adds no restriction. */
            add_requirement(s, dep->name, registry, dep->kind != nullptr && strcmp(dep->kind, "normal") != 0,
                            (Origin){ .requester = ent->name, .text = dep->req, .pure_by = filc_c ? nullptr : ent->name });
        }
    }
    rank_compilers(s, &p.index, entries);

    const ScPkgLockEntry *pin = find_lock_pin(s, name, s->registries[registry].source);
    s->core_packages = reserve(s->core_packages, s->package_count, 1, &s->core_package_cap, sizeof(*s->core_packages));
    s->packages = reserve(s->packages, s->package_count, 1, &s->package_cap, sizeof(*s->packages));
    s->core_packages[s->package_count] = (struct RsPackage){
        .name = bytes(name), .is_pinned = pin != nullptr, .registry = registry,
        .first_entry = s->entry_count, .entry_count = count,
    };
    if (pin != nullptr) s->core_packages[s->package_count].pin = bytes(pin->version);
    s->packages[s->package_count++] = p;
    s->entry_count += count;
    return true;
}

/* Finds which versions of the package satisfy the requirement. */
static bool match_versions(Solver *s, size_t requirement, size_t package, char *err, size_t err_cap) {
    ScSemverReq req = {};
    if (!sc_semver_req_parse(s->origins[requirement].text, &req, err, err_cap)) return false;
    const Package *p = &s->packages[package];
    s->matches = reserve(s->matches, s->match_count, p->index.count, &s->match_cap, sizeof(*s->matches));
    s->requirements[requirement].first_match = s->match_count;
    s->requirements[requirement].has_matches = true;
    for (size_t e = 0; e < p->index.count; ++e) {
        s->matches[s->match_count++] = sc_semver_req_matches(&req, &p->versions[e]);
    }
    sc_semver_req_destroy(&req);
    return true;
}

static void report_registries(const Solver *s, const struct RsSearch *search, char *err, size_t err_cap) {
    if (err == nullptr || err_cap == 0) return;
    snprintf(err, err_cap, "package '%s' requested from conflicting registries ('%s' vs '%s')",
             (const char *)s->requirements[search->requirement].name.ptr,
             s->registries[search->registries[0]].source, s->registries[search->registries[1]].source);
}

static void report_blame(const Solver *s, const struct RsBlame *b, char *err, size_t err_cap) {
    if (err == nullptr || err_cap == 0) return;
    char text[512] = "unable to satisfy registry dependency constraints";
    if (b->reason != RS_NO_REASON) {
        const char *name = (const char *)s->core_packages[b->package].name.ptr;
        const Origin *first = &s->origins[b->first];
        if (b->reason == RS_CONFLICT) {
            const Origin *second = &s->origins[b->second];
            snprintf(text, sizeof(text),
                     "unsatisfiable version conflict for package '%s': '%s' requires '%s' and '%s' requires '%s'",
                     name, first->requester, first->text, second->requester, second->text);
        } else if (b->reason == RS_NO_VERSION) {
            snprintf(text, sizeof(text), "no version of package '%s' satisfies requirement '%s' requested by '%s'",
                     name, first->text, first->requester);
        } else {
            const ScPkgIndexEntry *kept[RS_TIER_AND_COMPILER + 1] = {};
            for (size_t i = 0; i <= RS_TIER_AND_COMPILER; ++i) {
                size_t entry = b->blocked.kept[i];
                if (entry > 0) kept[i] = &s->packages[b->package].index.entries[entry - 1];
            }
            const ScPkgRejects rejects = { .tier = kept[RS_TIER], .compiler = kept[RS_COMPILER],
                                           .tier_and_compiler = kept[RS_TIER_AND_COMPILER], .yanked = kept[RS_YANKED] };
            const Origin *pure = b->pure > 0 ? &s->origins[b->pure - 1] : nullptr;
            (void)sc_pkg_reject_format(&rejects, name, pure != nullptr ? pure->pure_by : nullptr,
                                       pure != nullptr && pure->pure_by_is_local, text, sizeof(text));
        }
    }
    snprintf(err, err_cap, "%s", text);
}

/* Runs the search to its end. An error of the index or of SemVer ends it too. */
static bool solve(Solver *s, struct RsSearch *search, char *err, size_t err_cap) {
    for (;;) {
        const struct RsTables tables = {
            .packages = { .ptr = s->core_packages, .len = s->package_count },
            .entries = { .ptr = s->entries, .len = s->entry_count },
            .requirements = { .ptr = s->requirements, .len = s->requirement_count },
            .matches = { .ptr = s->matches, .len = s->match_count },
            .active = { .ptr = s->active, .len = s->active_cap },
        };
        switch (sc_resolve_core_run(search, &tables)) {
            case RS_LOAD: {
                const struct RsRequirement r = s->requirements[search->requirement];
                if (!load_package(s, (const char *)r.name.ptr, r.registry, err, err_cap)) return false;
                break;
            }
            case RS_MATCH:
                if (!match_versions(s, search->requirement, search->package, err, err_cap)) return false;
                break;
            case RS_GROW:
                s->active = reserve(s->active, search->active_count, search->room - search->active_count,
                                    &s->active_cap, sizeof(*s->active));
                break;
            case RS_SOLVED: return true;
            case RS_UNSATISFIABLE: return false; /* search->blame says why. */
            case RS_REGISTRY_CONFLICT:
                report_registries(s, search, err, err_cap);
                return false;
            case RS_TOO_MANY_PACKAGES:
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry package count exceeds limit (%zu)", SC_SOLVER_MAX_PKGS);
                return false;
            case RS_TOO_MANY_BACKTRACKS:
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "dependency solver exceeded backtrack limit (%zu)", SC_SOLVER_MAX_BACKTRACKS);
                return false;
        }
    }
}

/* ==== The packages on disk ==== */

/* Recursively collects registry constraints from root and any local path deps. */
static bool collect_requirements(Solver *s, const char *pkg_dir, const ScPkgManifest *m,
                                 const ScPkgManifest *root_manifest,
                                 const char *ancestor_pure_by,
                                 char visited[SC_SOLVER_MAX_PKGS][PATH_MAX],
                                 size_t *visited_count,
                                 char *err, size_t err_cap) {
    char self_canon[PATH_MAX];
    if (realpath(pkg_dir, self_canon) != nullptr) {
        for (size_t i = 0; i < *visited_count; ++i) {
            if (strcmp(visited[i], self_canon) == 0) return true; /* Cycle handled by graph.c */
        }
        if (*visited_count < SC_SOLVER_MAX_PKGS) {
            snprintf(visited[(*visited_count)++], PATH_MAX, "%s", self_canon);
        }
    }
    const char *pure_by = m->safety == SC_PKG_SAFETY_PURE ? m->name : ancestor_pure_by;
    for (size_t i = 0; i < m->dep_count; ++i) {
        const ScPkgDep *dep = &m->deps[i];
        if (dep->kind == SC_PKG_DEP_REGISTRY) {
            char base_url[PATH_MAX], source[PATH_MAX + 16];
            /* Prefer local manifest's explicit [registries], falling back to root manifest's [registries], env, then built-in default. */
            const char *rname = (dep->registry != nullptr && dep->registry[0] != '\0') ? dep->registry : "default";
            bool m_has_reg = false;
            for (size_t ri = 0; ri < m->registry_count; ++ri) {
                if (strcmp(m->registries[ri].name, rname) == 0) {
                    m_has_reg = true;
                    break;
                }
            }
            const ScPkgManifest *reg_src = (m_has_reg || m == root_manifest) ? m : root_manifest;
            bool ok = sc_pkg_manifest_resolve_registry(reg_src, dep->registry, s->opts->allow_file_urls,
                                                       base_url, sizeof(base_url), source, sizeof(source),
                                                       err, err_cap);
            if (!ok) return false;

            size_t reg_idx = 0;
            if (!get_registry(s, base_url, source, &reg_idx, err, err_cap)) return false;
            ScSemverReq req = {};
            if (!sc_semver_req_parse(dep->version_req, &req, err, err_cap)) return false;
            sc_semver_req_destroy(&req);
            const char *requester = keep_string(s, m->name);
            add_requirement(s, keep_string(s, dep->name), reg_idx, false,
                            (Origin){ .requester = requester, .text = keep_string(s, dep->version_req),
                                      .pure_by = pure_by != nullptr ? keep_string(s, pure_by) : nullptr,
                                      .pure_by_is_local = true });
        } else if (dep->kind == SC_PKG_DEP_PATH) {
            char dep_dir[PATH_MAX], canon[PATH_MAX];
            int n = snprintf(dep_dir, sizeof(dep_dir), "%s/%s", pkg_dir, dep->path);
            if (n <= 0 || (size_t)n >= sizeof(dep_dir)) return false;
            if (realpath(dep_dir, canon) == nullptr) continue; /* graph.c will report missing path */
            bool seen = false;
            for (size_t v = 0; v < *visited_count; ++v) {
                if (strcmp(visited[v], canon) == 0) { seen = true; break; }
            }
            if (seen) continue;
            ScPkgManifestOpts mopts = { .allow_file_urls = s->opts->allow_file_urls };
            ScPkgManifest sub = {};
            if (!sc_pkg_manifest_load(canon, &mopts, &sub, err, err_cap)) return false;
            bool ok = collect_requirements(s, canon, &sub, root_manifest, pure_by, visited, visited_count, err, err_cap);
            sc_pkg_manifest_destroy(&sub);
            if (!ok) return false;
        }
    }
    return true;
}

bool sc_pkg_resolve_registry(const char *root_dir,
                             const ScPkgManifest *root_manifest,
                             const ScPkgSolverOpts *opts,
                             ScPkgResolution *out,
                             char *err, size_t err_cap) {
    *out = (ScPkgResolution){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';

    Solver s = { .opts = opts };
    struct RsSearch search = {};
    bool ok = sc_semver_parse(SC_VERSION, &s.compiler, err, err_cap);
    if (ok) {
        char (*visited)[PATH_MAX] = allocate(SC_SOLVER_MAX_PKGS, sizeof(*visited));
        size_t visited_count = 0;
        ok = collect_requirements(&s, root_dir, root_manifest, root_manifest,
                                  nullptr,
                                  visited, &visited_count, err, err_cap);
        free(visited);
    }
    if (!ok || s.requirement_count == 0) {
        solver_destroy(&s);
        return ok; /* No registry dependencies; nothing to solve. */
    }

    if (!solve(&s, &search, err, err_cap)) {
        if (err != nullptr && err_cap > 0 && err[0] == '\0') report_blame(&s, &search.blame, err, err_cap);
        solver_destroy(&s);
        return false;
    }

    out->items = allocate(search.depth, sizeof(*out->items));
    for (size_t i = 0; i < search.depth; ++i) {
        const struct RsChoice *choice = &search.chosen[i];
        const Registry *reg = &s.registries[s.core_packages[choice->package].registry];
        const ScPkgIndexEntry *ent = &s.packages[choice->package].index.entries[choice->entry];
        char dl_url[PATH_MAX + 256];
        if (!sc_pkg_index_dl_url(&reg->config, ent->name, ent->vers, opts->allow_file_urls,
                                 dl_url, sizeof(dl_url), err, err_cap)) {
            sc_pkg_resolution_destroy(out);
            solver_destroy(&s);
            return false;
        }
        ScPkgResolvedPkg item = {
            .name = rs_strdup(ent->name),
            .version = rs_strdup(ent->vers),
            .base_url = rs_strdup(reg->base_url),
            .source = rs_strdup(reg->source),
            .dl_url = rs_strdup(dl_url),
            .safety_tier = ent->safety_tier,
            .yanked = ent->yanked,
        };
        memcpy(item.cksum, ent->cksum, 65);
        if (ent->tree_cksum[0] != '\0') memcpy(item.tree_cksum, ent->tree_cksum, 65);
        out->items[out->count++] = item;
    }
    solver_destroy(&s);
    return true;
}

#define _XOPEN_SOURCE 700

#include "pkg/resolve.h"
#include "pkg/index.h"
#include "pkg/semver.h"
#include "driver/version.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static constexpr size_t SC_SOLVER_MAX_BACKTRACKS = 4096;
static constexpr size_t SC_SOLVER_MAX_PKGS = 256;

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

static bool vers_less(const char *a, const char *b) {
    ScSemver va = {}, vb = {};
    bool less = sc_semver_parse(a, &va, nullptr, 0) && sc_semver_parse(b, &vb, nullptr, 0) &&
                sc_semver_cmp(&va, &vb) < 0;
    sc_semver_destroy(&va);
    sc_semver_destroy(&vb);
    return less;
}

static void keep_highest(const ScPkgIndexEntry **slot, const ScPkgIndexEntry *ent) {
    if (*slot == nullptr || vers_less((*slot)->vers, ent->vers)) *slot = ent;
}

bool sc_pkg_reject_note(ScPkgRejects *r, const ScPkgIndexEntry *ent, bool require_pure, bool allow_yanked) {
    if (ent->yanked && !allow_yanked) {
        keep_highest(&r->yanked, ent);
        return true;
    }
    bool tier = require_pure && ent->safety_tier == SC_PKG_SAFETY_FILC_C;
    bool compiler = ent->min_compiler != nullptr && vers_less(SC_VERSION, ent->min_compiler);
    if (tier && compiler) {
        keep_highest(&r->tier_and_compiler, ent);
    } else if (tier) {
        keep_highest(&r->tier, ent);
    } else if (compiler) {
        /* Name the smallest compiler upgrade that unblocks a version. */
        if (r->compiler == nullptr || vers_less(ent->min_compiler, r->compiler->min_compiler)) {
            r->compiler = ent;
        } else if (!vers_less(r->compiler->min_compiler, ent->min_compiler)) {
            keep_highest(&r->compiler, ent);
        }
    }
    return tier || compiler;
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

/* ==== Solver internal state ==== */

typedef struct CachedRegistry {
    char *base_url;
    char *source;
    ScPkgIndexConfig config;
} CachedRegistry;

typedef struct CachedPkgMeta {
    char *name;
    size_t reg_idx;
    ScPkgIndexPkg pkg;
    ScSemver *parsed_vers; /* Parallel array to pkg.entries, sorted descending */
} CachedPkgMeta;

typedef struct Constraint {
    char *target;
    char *requester;
    char *req_str;
    ScSemverReq req;
    size_t reg_idx;
    char *pure_by;       /* Nearest 'pure' package forcing the tier; nullptr when unrestricted. */
    bool pure_by_is_local; /* pure_by is the root or a path dependency (its manifest is editable). */
} Constraint;

typedef struct Assignment {
    size_t meta_idx;
    size_t entry_idx;
} Assignment;

typedef struct Solver {
    const ScPkgSolverOpts *opts;
    ScSemver compiler_ver;

    CachedRegistry *regs;
    size_t reg_count;

    CachedPkgMeta *metas;
    size_t meta_count;

    Constraint *constraints;
    size_t constraint_count;
    size_t constraint_cap;

    Assignment *assigned;
    size_t assigned_count;

    size_t backtracks;
    char best_err[512];
} Solver;

static void solver_destroy(Solver *s) {
    sc_semver_destroy(&s->compiler_ver);
    for (size_t i = 0; i < s->reg_count; ++i) {
        free(s->regs[i].base_url);
        free(s->regs[i].source);
        sc_pkg_index_config_destroy(&s->regs[i].config);
    }
    free(s->regs);
    for (size_t i = 0; i < s->meta_count; ++i) {
        free(s->metas[i].name);
        for (size_t j = 0; j < s->metas[i].pkg.count; ++j) {
            sc_semver_destroy(&s->metas[i].parsed_vers[j]);
        }
        free(s->metas[i].parsed_vers);
        sc_pkg_index_pkg_destroy(&s->metas[i].pkg);
    }
    free(s->metas);
    for (size_t i = 0; i < s->constraint_count; ++i) {
        free(s->constraints[i].target);
        free(s->constraints[i].requester);
        free(s->constraints[i].req_str);
        free(s->constraints[i].pure_by);
        sc_semver_req_destroy(&s->constraints[i].req);
    }
    free(s->constraints);
    free(s->assigned);
}

static bool solver_get_registry(Solver *s, const char *base_url, const char *source,
                                size_t *out_idx, char *err, size_t err_cap) {
    for (size_t i = 0; i < s->reg_count; ++i) {
        if (strcmp(s->regs[i].base_url, base_url) == 0) {
            *out_idx = i;
            return true;
        }
    }
    ScPkgIndexConfig cfg = {};
    if (!sc_pkg_index_load_config(s->opts->cache_root, base_url,
                                  s->opts->allow_file_urls, s->opts->refresh_index,
                                  &cfg, err, err_cap)) {
        return false;
    }
    CachedRegistry *nr = realloc(s->regs, (s->reg_count + 1) * sizeof(*nr));
    if (nr == nullptr) abort();
    s->regs = nr;
    size_t idx = s->reg_count++;
    s->regs[idx] = (CachedRegistry){
        .base_url = rs_strdup(base_url),
        .source = rs_strdup(source),
        .config = cfg,
    };
    *out_idx = idx;
    return true;
}

static bool solver_get_pkg_meta(Solver *s, const char *name, size_t reg_idx,
                                size_t *out_idx, char *err, size_t err_cap) {
    for (size_t i = 0; i < s->meta_count; ++i) {
        if (strcmp(s->metas[i].name, name) == 0) {
            if (s->metas[i].reg_idx != reg_idx) {
                if (err != nullptr && err_cap > 0) {
                    snprintf(err, err_cap, "package '%s' requested from conflicting registries ('%s' vs '%s')",
                             name, s->regs[s->metas[i].reg_idx].source, s->regs[reg_idx].source);
                }
                return false;
            }
            *out_idx = i;
            return true;
        }
    }
    if (s->meta_count >= SC_SOLVER_MAX_PKGS) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "registry package count exceeds limit (%zu)", SC_SOLVER_MAX_PKGS);
        return false;
    }

    ScPkgIndexPkg pkg = {};
    if (!sc_pkg_index_load_pkg(s->opts->cache_root, s->regs[reg_idx].base_url, name,
                               s->opts->allow_file_urls, s->opts->refresh_index,
                               &pkg, err, err_cap)) {
        return false;
    }

    /* Parse all versions and sort entries descending by SemVer precedence. */
    ScSemver *pvers = calloc(pkg.count, sizeof(*pvers));
    if (pvers == nullptr) abort();
    for (size_t i = 0; i < pkg.count; ++i) {
        if (!sc_semver_parse(pkg.entries[i].vers, &pvers[i], err, err_cap)) {
            for (size_t k = 0; k < i; ++k) sc_semver_destroy(&pvers[k]);
            free(pvers);
            sc_pkg_index_pkg_destroy(&pkg);
            return false;
        }
    }
    for (size_t i = 0; i < pkg.count; ++i) {
        for (size_t j = i + 1; j < pkg.count; ++j) {
            if (sc_semver_cmp(&pvers[i], &pvers[j]) < 0) {
                ScSemver tv = pvers[i]; pvers[i] = pvers[j]; pvers[j] = tv;
                ScPkgIndexEntry te = pkg.entries[i]; pkg.entries[i] = pkg.entries[j]; pkg.entries[j] = te;
            }
        }
    }

    CachedPkgMeta *nm = realloc(s->metas, (s->meta_count + 1) * sizeof(*nm));
    if (nm == nullptr) abort();
    s->metas = nm;
    size_t idx = s->meta_count++;
    s->metas[idx] = (CachedPkgMeta){
        .name = rs_strdup(name),
        .reg_idx = reg_idx,
        .pkg = pkg,
        .parsed_vers = pvers,
    };
    *out_idx = idx;
    return true;
}

static bool solver_push_constraint(Solver *s, const char *target, const char *requester,
                                   const char *req_str, size_t reg_idx,
                                   const char *pure_by, bool pure_by_is_local,
                                   char *err, size_t err_cap) {
    ScSemverReq req = {};
    if (!sc_semver_req_parse(req_str, &req, err, err_cap)) return false;
    if (s->constraint_count >= s->constraint_cap) {
        size_t nc = s->constraint_cap == 0 ? 32 : s->constraint_cap * 2;
        Constraint *grown = realloc(s->constraints, nc * sizeof(*grown));
        if (grown == nullptr) abort();
        s->constraints = grown;
        s->constraint_cap = nc;
    }
    s->constraints[s->constraint_count++] = (Constraint){
        .target = rs_strdup(target),
        .requester = rs_strdup(requester),
        .req_str = rs_strdup(req_str),
        .req = req,
        .reg_idx = reg_idx,
        .pure_by = pure_by != nullptr ? rs_strdup(pure_by) : nullptr,
        .pure_by_is_local = pure_by_is_local,
    };
    return true;
}

static void solver_pop_constraints(Solver *s, size_t mark) {
    while (s->constraint_count > mark) {
        s->constraint_count--;
        free(s->constraints[s->constraint_count].target);
        free(s->constraints[s->constraint_count].requester);
        free(s->constraints[s->constraint_count].req_str);
        free(s->constraints[s->constraint_count].pure_by);
        sc_semver_req_destroy(&s->constraints[s->constraint_count].req);
    }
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

static bool entry_passes_filters(const Solver *s, const CachedPkgMeta *meta, size_t ei,
                                 const ScPkgLockEntry *pin, bool require_pure,
                                 const char **out_reason) {
    const ScPkgIndexEntry *ent = &meta->pkg.entries[ei];

    /* 1. Yanked filter (allowed only when pinned in safec23.lock under honor_lockfile). */
    if (ent->yanked) {
        bool is_pinned = (pin != nullptr && strcmp(pin->version, ent->vers) == 0);
        if (!is_pinned) {
            if (out_reason != nullptr) *out_reason = "yanked";
            return false;
        }
    }

    /* 2. min_compiler check. */
    if (ent->min_compiler != nullptr) {
        ScSemver req_c = {};
        if (sc_semver_parse(ent->min_compiler, &req_c, nullptr, 0)) {
            int cmp = sc_semver_cmp(&s->compiler_ver, &req_c);
            sc_semver_destroy(&req_c);
            if (cmp < 0) {
                if (out_reason != nullptr) *out_reason = "min_compiler";
                return false;
            }
        }
    }

    /* 3. Safety-tier filter BEFORE downloading any tarball. */
    if (require_pure && ent->safety_tier == SC_PKG_SAFETY_FILC_C) {
        if (out_reason != nullptr) *out_reason = "safety_tier";
        return false;
    }

    /* 4. Must satisfy every active constraint targeting this package. */
    for (size_t c = 0; c < s->constraint_count; ++c) {
        if (strcmp(s->constraints[c].target, meta->name) != 0) continue;
        if (!sc_semver_req_matches(&s->constraints[c].req, &meta->parsed_vers[ei])) {
            if (out_reason != nullptr) *out_reason = "semver";
            return false;
        }
    }
    return true;
}

static bool assigned_find(const Solver *s, const char *name, size_t *out_aidx) {
    for (size_t i = 0; i < s->assigned_count; ++i) {
        if (strcmp(s->metas[s->assigned[i].meta_idx].name, name) == 0) {
            if (out_aidx != nullptr) *out_aidx = i;
            return true;
        }
    }
    return false;
}

/* First active constraint that restricts `name` to pure packages, or nullptr. */
static const Constraint *pure_constraint(const Solver *s, const char *name) {
    for (size_t c = 0; c < s->constraint_count; ++c) {
        if (s->constraints[c].pure_by != nullptr && strcmp(s->constraints[c].target, name) == 0) {
            return &s->constraints[c];
        }
    }
    return nullptr;
}

static void record_failure_diag(Solver *s, const CachedPkgMeta *meta,
                                const ScPkgLockEntry *pin) {
    if (s->best_err[0] != '\0') return;

    /* Check if two active constraints have incompatible SemVer ranges. */
    size_t c_indices[64];
    size_t c_cnt = 0;
    for (size_t c = 0; c < s->constraint_count && c_cnt < 64; ++c) {
        if (strcmp(s->constraints[c].target, meta->name) == 0) c_indices[c_cnt++] = c;
    }
    if (c_cnt >= 2) {
        for (size_t a = 0; a < c_cnt; ++a) {
            for (size_t b = a + 1; b < c_cnt; ++b) {
                const Constraint *ca = &s->constraints[c_indices[a]];
                const Constraint *cb = &s->constraints[c_indices[b]];
                bool both_match = false;
                for (size_t e = 0; e < meta->pkg.count; ++e) {
                    if (sc_semver_req_matches(&ca->req, &meta->parsed_vers[e]) &&
                        sc_semver_req_matches(&cb->req, &meta->parsed_vers[e])) {
                        both_match = true;
                        break;
                    }
                }
                if (!both_match) {
                    snprintf(s->best_err, sizeof(s->best_err),
                             "unsatisfiable version conflict for package '%s': '%s' requires '%s' and '%s' requires '%s'",
                             meta->name, ca->requester, ca->req_str, cb->requester, cb->req_str);
                    return;
                }
            }
        }
    }

    /* Otherwise name what blocked the versions that do match every SemVer range.
     * A lockfile pin is the only candidate and may legitimately be yanked. */
    const Constraint *pure = pure_constraint(s, meta->name);
    ScPkgRejects rejects = {};
    for (size_t e = 0; e < meta->pkg.count; ++e) {
        const ScPkgIndexEntry *ent = &meta->pkg.entries[e];
        if (pin != nullptr && strcmp(pin->version, ent->vers) != 0) continue;
        bool semver_ok = true;
        for (size_t k = 0; k < c_cnt; ++k) {
            if (!sc_semver_req_matches(&s->constraints[c_indices[k]].req, &meta->parsed_vers[e])) {
                semver_ok = false;
                break;
            }
        }
        if (!semver_ok) continue;
        /* Another version is still usable here: backtracking will try it, so nothing is blocked yet. */
        if (!sc_pkg_reject_note(&rejects, ent, pure != nullptr, pin != nullptr)) return;
    }

    if (sc_pkg_reject_format(&rejects, meta->name,
                             pure != nullptr ? pure->pure_by : nullptr,
                             pure != nullptr && pure->pure_by_is_local,
                             s->best_err, sizeof(s->best_err))) {
        return;
    }
    if (c_cnt > 0) {
        const Constraint *c0 = &s->constraints[c_indices[0]];
        snprintf(s->best_err, sizeof(s->best_err),
                 "no version of package '%s' satisfies requirement '%s' requested by '%s'",
                 meta->name, c0->req_str, c0->requester);
    } else {
        snprintf(s->best_err, sizeof(s->best_err), "cannot resolve package '%s'", meta->name);
    }
}

static bool solve_backtrack(Solver *s, char *err, size_t err_cap) {
    /* Verify all currently assigned packages still satisfy every newly added constraint! */
    for (size_t i = 0; i < s->assigned_count; ++i) {
        const CachedPkgMeta *meta = &s->metas[s->assigned[i].meta_idx];
        size_t ei = s->assigned[i].entry_idx;
        bool req_pure = pure_constraint(s, meta->name) != nullptr;
        const ScPkgLockEntry *pin = find_lock_pin(s, meta->name, s->regs[meta->reg_idx].source);
        if (!entry_passes_filters(s, meta, ei, pin, req_pure, nullptr)) {
            record_failure_diag(s, meta, pin);
            return false;
        }
    }

    /* Pick the lexicographically smallest unassigned target from active constraints. */
    const char *next_name = nullptr;
    size_t next_reg = 0;
    for (size_t c = 0; c < s->constraint_count; ++c) {
        const char *t = s->constraints[c].target;
        if (assigned_find(s, t, nullptr)) continue;
        if (next_name == nullptr || strcmp(t, next_name) < 0) {
            next_name = t;
            next_reg = s->constraints[c].reg_idx;
        }
    }
    if (next_name == nullptr) return true; /* All constraints satisfied! */

    /* Ensure all constraints on next_name agree on registry. */
    for (size_t c = 0; c < s->constraint_count; ++c) {
        if (strcmp(s->constraints[c].target, next_name) == 0 &&
            s->constraints[c].reg_idx != next_reg) {
            if (err != nullptr && err_cap > 0) {
                snprintf(err, err_cap, "package '%s' requested from conflicting registries ('%s' vs '%s')",
                         next_name, s->regs[next_reg].source, s->regs[s->constraints[c].reg_idx].source);
            }
            return false;
        }
    }

    size_t meta_idx = SIZE_MAX;
    if (!solver_get_pkg_meta(s, next_name, next_reg, &meta_idx, err, err_cap)) return false;

    const CachedPkgMeta *meta = &s->metas[meta_idx];
    bool req_pure = pure_constraint(s, next_name) != nullptr;
    const ScPkgLockEntry *pin = find_lock_pin(s, next_name, s->regs[next_reg].source);

    /* Build candidate order: locked pin first (and exclusive when honor_lockfile & pin exists),
     * then remaining candidates in descending SemVer order. */
    size_t cand_count = meta->pkg.count;
    size_t *order = malloc((cand_count > 0 ? cand_count : 1) * sizeof(*order));
    if (order == nullptr) abort();
    size_t n_order = 0;
    if (pin != nullptr) {
        for (size_t e = 0; e < cand_count; ++e) {
            if (strcmp(meta->pkg.entries[e].vers, pin->version) == 0) {
                order[n_order++] = e;
                break;
            }
        }
    }
    if (!s->opts->honor_lockfile || pin == nullptr) {
        for (size_t e = 0; e < cand_count; ++e) {
            if (pin != nullptr && strcmp(meta->pkg.entries[e].vers, pin->version) == 0) continue;
            order[n_order++] = e;
        }
    }

    bool tried_any = false;
    for (size_t oi = 0; oi < n_order; ++oi) {
        size_t ei = order[oi];
        if (!entry_passes_filters(s, &s->metas[meta_idx], ei, pin, req_pure, nullptr)) continue;
        tried_any = true;

        if (s->backtracks >= SC_SOLVER_MAX_BACKTRACKS) {
            free(order);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "dependency solver exceeded backtrack limit (%zu)", SC_SOLVER_MAX_BACKTRACKS);
            return false;
        }

        /* Assign meta_idx -> ei and push its normal dependencies as constraints. */
        Assignment *na = realloc(s->assigned, (s->assigned_count + 1) * sizeof(*na));
        if (na == nullptr) abort();
        s->assigned = na;
        s->assigned[s->assigned_count++] = (Assignment){ .meta_idx = meta_idx, .entry_idx = ei };

        size_t c_mark = s->constraint_count;
        const ScPkgIndexEntry *ent = &s->metas[meta_idx].pkg.entries[ei];
        /* A filc-c entry is only ever assigned when nothing requires pure, so it adds no restriction. */
        const char *child_pure_by = ent->safety_tier == SC_PKG_SAFETY_PURE ? ent->name : nullptr;
        bool push_ok = true;
        for (size_t d = 0; d < ent->dep_count; ++d) {
            if (ent->deps[d].kind != nullptr && strcmp(ent->deps[d].kind, "normal") != 0) continue;
            if (!solver_push_constraint(s, ent->deps[d].name, ent->name, ent->deps[d].req,
                                        s->metas[meta_idx].reg_idx, child_pure_by, false, err, err_cap)) {
                push_ok = false;
                break;
            }
        }

        if (push_ok && solve_backtrack(s, err, err_cap)) {
            free(order);
            return true;
        }

        /* Backtrack */
        s->backtracks++;
        solver_pop_constraints(s, c_mark);
        s->assigned_count--;
        if (err != nullptr && err[0] != '\0') {
            free(order);
            return false;
        }
    }

    free(order);
    if (!tried_any) {
        record_failure_diag(s, &s->metas[meta_idx], pin);
    }
    return false;
}

/* Recursively collects registry constraints from root and any local path deps. */
static bool collect_local_constraints(Solver *s, const char *pkg_dir, const ScPkgManifest *m,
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
            if (!solver_get_registry(s, base_url, source, &reg_idx, err, err_cap)) return false;
            if (!solver_push_constraint(s, dep->name, m->name, dep->version_req, reg_idx, pure_by, true, err, err_cap)) {
                return false;
            }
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
            bool ok = collect_local_constraints(s, canon, &sub, root_manifest, pure_by, visited, visited_count, err, err_cap);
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
    if (!sc_semver_parse(SC_VERSION, &s.compiler_ver, err, err_cap)) {
        solver_destroy(&s);
        return false;
    }

    char (*visited)[PATH_MAX] = calloc(SC_SOLVER_MAX_PKGS, sizeof(*visited));
    if (visited == nullptr) abort();
    size_t visited_count = 0;
    bool col_ok = collect_local_constraints(&s, root_dir, root_manifest, root_manifest,
                                            nullptr,
                                            visited, &visited_count, err, err_cap);
    free(visited);
    if (!col_ok) {
        solver_destroy(&s);
        return false;
    }

    if (s.constraint_count == 0) {
        solver_destroy(&s);
        return true; /* No registry dependencies; nothing to solve. */
    }

    if (!solve_backtrack(&s, err, err_cap)) {
        if (err != nullptr && err_cap > 0 && err[0] == '\0') {
            if (s.best_err[0] != '\0') snprintf(err, err_cap, "%s", s.best_err);
            else snprintf(err, err_cap, "unable to satisfy registry dependency constraints");
        }
        solver_destroy(&s);
        return false;
    }

    if (s.assigned_count > 0) {
        out->items = calloc(s.assigned_count, sizeof(*out->items));
        if (out->items == nullptr) abort();
        for (size_t i = 0; i < s.assigned_count; ++i) {
            const CachedPkgMeta *meta = &s.metas[s.assigned[i].meta_idx];
            const CachedRegistry *reg = &s.regs[meta->reg_idx];
            const ScPkgIndexEntry *ent = &meta->pkg.entries[s.assigned[i].entry_idx];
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
    }

    solver_destroy(&s);
    return true;
}

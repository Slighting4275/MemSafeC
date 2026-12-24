#ifndef SC_PKG_RESOLVE_H
#define SC_PKG_RESOLVE_H

/*
 * Deterministic backtracking SemVer 2.0.0 solver over static sparse registries.
 *
 * Pre-download filtering invariants:
 * - Filters out yanked: true (unless pinned in safec23.lock under honor_lockfile).
 * - Filters out min_compiler > SC_VERSION before downloading any tarball.
 * - Filters out safety_tier == "filc-c" when any dependent is "pure" BEFORE
 *   downloading any tarball.
 * - Prefers highest mutually compatible non-yanked version.
 * - Reports exact conflicting requesters on unsatisfiable SemVer ranges.
 */

#include "pkg/lockfile.h"
#include "pkg/manifest.h"

#include <stddef.h>

typedef struct ScPkgResolvedPkg {
    char *name;
    char *version;
    char *base_url;      /* Normalized index base URL (https://... or file://...) */
    char *source;        /* Canonical lockfile source: "sparse+<base_url>" */
    char *dl_url;        /* Expanded archive download URL */
    char cksum[65];      /* archive_sha256 */
    char tree_cksum[65]; /* Optional tree_sha256 from index */
    ScPkgSafety safety_tier;
    bool yanked;
} ScPkgResolvedPkg;

typedef struct ScPkgResolution {
    ScPkgResolvedPkg *items;
    size_t count;
} ScPkgResolution;

typedef struct ScPkgSolverOpts {
    const char *cache_root;
    bool allow_file_urls;
    bool refresh_index;   /* True for fetch/update/add; false for offline verify/check/build */
    bool honor_lockfile;  /* True under --locked or offline lockfile-backed runs */
    const ScPkgLockfile *lockfile; /* Optional existing safec23.lock */
} ScPkgSolverOpts;

/* Solves all registry dependencies reachable from root_dir (including those
 * declared by local path dependencies) purely from sparse-index metadata. */
[[nodiscard]] bool sc_pkg_resolve_registry(const char *root_dir,
                                           const ScPkgManifest *root_manifest,
                                           const ScPkgSolverOpts *opts,
                                           ScPkgResolution *out,
                                           char *err, size_t err_cap);

const ScPkgResolvedPkg *sc_pkg_resolution_find(const ScPkgResolution *res, const char *name);
void sc_pkg_resolution_destroy(ScPkgResolution *res);

#endif /* SC_PKG_RESOLVE_H */

#ifndef SC_PKG_GRAPH_H
#define SC_PKG_GRAPH_H

/*
 * Transitive package dependency graph resolver.
 * - Resolves path and content-addressed URL dependencies.
 * - Detects dependency cycles and conflicting package versions/sources.
 * - Computes canonical tree_sha256 for every package.
 * - Enforces transitive safety-tier invariants (pure -> ... -> filc-c fails
 *   with the exact dependency chain).
 * - Produces a deterministic topological build order (deps before dependents).
 */

#include "pkg/manifest.h"

#include <stddef.h>
#include <stdint.h>

static constexpr size_t SC_PKG_MAX_PACKAGES = 256;

typedef struct ScPkgNode {
    ScPkgManifest manifest;
    char *root_dir;          /* Canonical absolute path on disk */
    char *source;            /* "root", "path:<rel>", or "url:<url>" */
    char archive_sha256[65]; /* Empty string for root/path deps; 64 hex for URL deps */
    char tree_sha256[65];    /* Canonical 64-hex SHA-256 of package files */
    size_t *dep_indices;     /* Indices into ScPkgGraph.nodes, sorted by dep name */
    size_t dep_count;
} ScPkgNode;

typedef struct ScPkgGraph {
    ScPkgNode *nodes;
    size_t count;
    size_t cap;
    size_t root_index;       /* Always 0 when count > 0 */
    size_t *topo_order;      /* Indices in dependency-first topological order */
    size_t topo_count;
    ScPkgSafety effective_safety;
    bool has_filc_c_bridge;  /* True if any node declares [filc_c] C sources */
} ScPkgGraph;

typedef struct ScPkgResolveOpts {
    bool allow_fetch;      /* True for `pkg fetch`/`update`/`add`; false (offline) for verify/check/build */
    bool allow_file_urls;  /* Explicit test mode flag for file:// URLs */
    bool refresh_index;    /* True to refresh sparse index metadata (ETag/304) */
    bool honor_lockfile;   /* True to pin registry versions from existing safec23.lock (incl. yanked) */
    const char *cache_root; /* Optional override; nullptr resolves via sc_pkg_cache_root */
} ScPkgResolveOpts;

[[nodiscard]] bool sc_pkg_graph_resolve(const char *root_dir,
                                        const ScPkgResolveOpts *opts,
                                        ScPkgGraph *out,
                                        char *err,
                                        size_t err_cap);

void sc_pkg_graph_destroy(ScPkgGraph *g);

#endif /* SC_PKG_GRAPH_H */

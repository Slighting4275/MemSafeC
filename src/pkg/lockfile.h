#ifndef SC_PKG_LOCKFILE_H
#define SC_PKG_LOCKFILE_H

/*
 * Canonical tree_sha256 computation and deterministic safec23.lock
 * reader / writer / verifier.
 */

#include "pkg/graph.h"

#include <stddef.h>
#include <stdint.h>

typedef struct ScPkgLockEntry {
    char *name;
    char *version;
    char *source;
    ScPkgSafety safety;
    char archive_sha256[65];
    char tree_sha256[65];
    char **dependencies;
    size_t dep_count;
} ScPkgLockEntry;

typedef struct ScPkgLockfile {
    int64_t schema;
    char *root;
    ScPkgSafety effective_safety;
    ScPkgLockEntry *packages;
    size_t package_count;
} ScPkgLockfile;

/* Collects canonical sorted relative paths of all package files (safec23.toml,
 * headers, declared sources, src/, and [filc_c] files). Caller frees each string
 * and the array via sc_pkg_free_file_list. */
[[nodiscard]] bool sc_pkg_collect_tree_files(const char *pkg_root,
                                             const ScPkgManifest *m,
                                             char ***out_paths,
                                             size_t *out_count,
                                             char *err,
                                             size_t err_cap);
void sc_pkg_free_file_list(char **paths, size_t count);

/* Computes canonical tree_sha256 over sorted (relpath, bytes) of manifest,
 * headers, and declared source files under pkg_root. */
[[nodiscard]] bool sc_pkg_compute_tree_sha256(const char *pkg_root,
                                              const ScPkgManifest *m,
                                              char out_hex[65],
                                              char *err,
                                              size_t err_cap);

[[nodiscard]] bool sc_pkg_lockfile_read(const char *path,
                                        ScPkgLockfile *out,
                                        char *err,
                                        size_t err_cap);

void sc_pkg_lockfile_destroy(ScPkgLockfile *lf);

/* Atomically writes deterministic safec23.lock (sorted packages and deps). */
[[nodiscard]] bool sc_pkg_lockfile_write(const char *path,
                                         const ScPkgGraph *g,
                                         char *err,
                                         size_t err_cap);

/* Verifies that a resolved graph matches safec23.lock exactly (root,
 * effective_safety, versions, sources, archive_sha256, tree_sha256, deps). */
[[nodiscard]] bool sc_pkg_lockfile_verify(const ScPkgGraph *g,
                                          const ScPkgLockfile *lf,
                                          char *err,
                                          size_t err_cap);

#endif /* SC_PKG_LOCKFILE_H */

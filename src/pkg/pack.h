#ifndef SC_PKG_PACK_H
#define SC_PKG_PACK_H

/*
 * Deterministic reproducible package archiving (`safec23 pkg pack`).
 * Emits:
 *   <out_dir>/<name>-<version>.tar.gz        (canonical ustar, uid=0/gid=0/mtime=0, gzip -n -9)
 *   <out_dir>/<name>-<version>.tar.gz.sha256 (SHA-256 digest line)
 *   <out_dir>/<name>-<version>.index.json    (ready-to-append sparse-index NDJSON line)
 * Self-verifies the emitted tarball through sc_pkg_validate_tar_gz().
 */

#include <limits.h>
#include <stddef.h>

typedef struct ScPkgPackResult {
    char tgz_path[PATH_MAX];
    char sha256_path[PATH_MAX];
    char index_json_path[PATH_MAX];
    char archive_sha256[65];
    char tree_sha256[65];
    char *index_json_line; /* Heap-allocated single-line JSON (caller frees) */
} ScPkgPackResult;

[[nodiscard]] bool sc_pkg_pack(const char *pkg_dir,
                               const char *out_dir,
                               bool allow_file_urls,
                               ScPkgPackResult *out,
                               char *err, size_t err_cap);

void sc_pkg_pack_result_destroy(ScPkgPackResult *res);

#endif /* SC_PKG_PACK_H */

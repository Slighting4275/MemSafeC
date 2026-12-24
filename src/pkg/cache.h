#ifndef SC_PKG_CACHE_H
#define SC_PKG_CACHE_H

/*
 * Content-addressed package cache layout, SHA-256 helpers, atomic directory
 * helpers, and read-only tree sealing.
 *
 * Layout under <cache_root>:
 *   downloads/sha256/<2>/<64>.tar.gz
 *   src/sha256/<2>/<64>/
 *   tmp/
 */

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

static constexpr size_t SC_PKG_MAX_ARCHIVE_BYTES = 256ULL * 1024ULL * 1024ULL;

/* Resolves cache root: $SAFEC23_CACHE_DIR -> $XDG_CACHE_HOME/safec23 -> $HOME/.cache/safec23. */
[[nodiscard]] bool sc_pkg_cache_root(char *out, size_t cap, char *err, size_t err_cap);

/* Creates directory and missing parents (mkdir -p). */
[[nodiscard]] bool sc_pkg_mkdir_p(const char *path, mode_t mode, char *err, size_t err_cap);

/* Recursively removes a directory or file (restoring directory write bits as needed). */
void sc_pkg_rm_rf(const char *path);

/* Computes lowercase 64-hex SHA-256 of bytes or a file (bounded by SC_PKG_MAX_ARCHIVE_BYTES). */
void sc_pkg_sha256_hex(const uint8_t *data, size_t len, char out_hex[65]);
[[nodiscard]] bool sc_pkg_sha256_file(const char *path, char out_hex[65], char *err, size_t err_cap);

/* Formats content-addressed cache paths. */
[[nodiscard]] bool sc_pkg_cache_download_path(const char *cache_root, const char sha256[65],
                                              char *out, size_t cap);
[[nodiscard]] bool sc_pkg_cache_src_path(const char *cache_root, const char sha256[65],
                                         char *out, size_t cap);
[[nodiscard]] bool sc_pkg_cache_tmp_dir(const char *cache_root, char *out, size_t cap);

/* Walks an extracted tree via lstat: rejects any symlinks, FIFOs, devices, or
 * setuid/setgid/sticky files, and marks regular files (0444) and directories (0555)
 * read-only post-order. */
[[nodiscard]] bool sc_pkg_seal_tree_readonly(const char *root, char *err, size_t err_cap);

#endif /* SC_PKG_CACHE_H */

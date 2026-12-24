#ifndef SC_PKG_FETCH_H
#define SC_PKG_FETCH_H

/*
 * Safe archive fetching, strict POSIX ustar/PAX tar validation and in-process
 * extraction, and atomic content-addressed cache sealing.
 *
 * Security invariants:
 * - Zero shell execution (fork + execvp only, for curl / gzip -dc).
 * - Archive SHA-256 verified byte-for-byte BEFORE inspection or extraction.
 * - Single streaming tar parser/extractor eliminates scan-vs-extract
 *   differentials: parses PAX 'x' records strictly by byte length (never
 *   newline-splitting), rejects Global PAX 'g', GNU 'L'/'K', PAX size and
 *   linkpath overrides, GNU sparse attributes, duplicate files, absolute paths,
 *   .. traversal, symlinks, hardlinks, FIFOs/device nodes, setuid/setgid/sticky
 *   bits, and oversized archives/entry counts.
 * - Extracted files (0444) and directories (0555) sealed read-only before
 *   atomic publication into src/sha256/.
 */

#include <stddef.h>

/* Pre-extraction validator over a gzip-compressed tar archive. */
[[nodiscard]] bool sc_pkg_validate_tar_gz(const char *archive_path, char *err, size_t err_cap);

/* Validates and extracts a gzipped tar archive into staging_dir using the
 * single streaming tar validator/extractor, writing the resolved package root
 * directory (containing safec23.toml) to out_pkg_root. */
[[nodiscard]] bool sc_pkg_extract_tar_gz_validated(const char *archive_path,
                                                   const char *staging_dir,
                                                   char *out_pkg_root,
                                                   size_t out_cap,
                                                   char *err,
                                                   size_t err_cap);

/* Ensures the archive pinned by (url, expected_sha256) is verified in
 * <cache_root>/downloads/sha256/<2>/<64>.tar.gz and extracted into
 * <cache_root>/src/sha256/<2>/<64>/.
 * When allow_fetch is false, operates strictly offline (failing if absent). */
[[nodiscard]] bool sc_pkg_ensure_cached(const char *cache_root,
                                        const char *url,
                                        const char expected_sha256[65],
                                        bool allow_file_urls,
                                        bool allow_fetch,
                                        char *out_src_dir,
                                        size_t out_cap,
                                        char *err,
                                        size_t err_cap);

#endif /* SC_PKG_FETCH_H */

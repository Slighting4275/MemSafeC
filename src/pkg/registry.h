#ifndef SC_PKG_REGISTRY_H
#define SC_PKG_REGISTRY_H

/*
 * Static sparse registry publishing, verification, yank management, and
 * self-contained HTML/JSON web catalog generator (Phase 3).
 *
 * Zero database, zero external web frameworks, zero shell execution, 100% Fil-C.
 */

#include <stddef.h>

typedef bool (*ScPkgCheckDirFn)(const char *pkg_dir,
                                bool allow_file_urls,
                                void *ctx,
                                char *err, size_t err_cap);

typedef struct ScPkgRegistryVerifyStats {
    size_t package_count;
    size_t version_count;
    size_t tarball_count;
} ScPkgRegistryVerifyStats;

typedef struct ScPkgRegistrySiteStats {
    size_t package_count;
    size_t version_count;
    size_t pure_packages;
    size_t filc_c_packages;
} ScPkgRegistrySiteStats;

/* Scaffolds a static sparse-index directory with config.json (index_version: 1, api: null). */
[[nodiscard]] bool sc_pkg_registry_init(const char *index_dir,
                                        const char *dl_template,
                                        bool allow_file_urls,
                                        char *err, size_t err_cap);

/* Validates tar.gz (via fetch.c), safec23.toml, tree_sha256, runs check_fn
 * (safec23 pkg check), rejects duplicate (name, version), and atomically
 * appends the canonical NDJSON entry to the package's RFC 2789 bucket file. */
[[nodiscard]] bool sc_pkg_registry_add(const char *index_dir,
                                       const char *tar_gz_path,
                                       bool allow_file_urls,
                                       ScPkgCheckDirFn check_fn,
                                       void *check_ctx,
                                       char *out_name, size_t name_cap,
                                       char *out_ver, size_t ver_cap,
                                       char *out_bucket_path, size_t bucket_cap,
                                       char *err, size_t err_cap);

/* Atomically toggles yanked:true/false for an existing (pkg_name, version)
 * entry without mutating checksums or other versions. */
[[nodiscard]] bool sc_pkg_registry_yank(const char *index_dir,
                                        const char *pkg_name,
                                        const char *version,
                                        bool undo,
                                        bool allow_file_urls,
                                        char *err, size_t err_cap);

/* Offline CI gate: walks every bucket file in index_dir, validates bucket
 * placement, strict JSON/SemVer/name matching, non-duplicate versions,
 * safety_tier, and (when tarballs_dir != nullptr) verifies every archive_sha256,
 * tar safety rules, manifest identity, and tree_cksum. */
[[nodiscard]] bool sc_pkg_registry_verify(const char *index_dir,
                                          const char *tarballs_dir,
                                          bool allow_file_urls,
                                          ScPkgRegistryVerifyStats *out_stats,
                                          char *err, size_t err_cap);

/* Generates a self-contained static HTML + JSON browsable web catalog from
 * index_dir into site_dir (index.html, style.css, search-index.json,
 * registry-summary.json, and pkg/<name>/index.html). */
[[nodiscard]] bool sc_pkg_registry_site(const char *index_dir,
                                        const char *site_dir,
                                        bool allow_file_urls,
                                        ScPkgRegistrySiteStats *out_stats,
                                        char *err, size_t err_cap);

/* HTML-escapes &, <, >, ", ' into dst (returns false if dst_cap is insufficient). */
[[nodiscard]] bool sc_pkg_html_escape(const char *src, char *dst, size_t dst_cap);

#endif /* SC_PKG_REGISTRY_H */

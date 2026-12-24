#ifndef SC_PKG_INDEX_H
#define SC_PKG_INDEX_H

/*
 * Static Cargo-style sparse registry client (`sparse+https://`, plus explicit
 * test-only `sparse+file://`).
 *
 * Layout (RFC 2789-style static files, zero server-side logic):
 *   <index>/config.json           { "dl": "...{crate}/{version}...", "api": null, "index_version": 1 }
 *   <index>/1/<n>                 (len 1)
 *   <index>/2/<n>                 (len 2)
 *   <index>/3/<n[0]>/<n>          (len 3)
 *   <index>/<n[0..2]>/<n[2..4]>/<n> (len >= 4)
 *
 * Local cache layout under <cache_root>/index/<url-sha256-16>/:
 *   config.json
 *   entries/<bucket-path>
 *   etags/<pkg>.etag
 */

#include "pkg/manifest.h"

#include <stddef.h>
#include <stdint.h>

/* Built-in default sparse registry URL (Bulkheads). */
#define SC_PKG_DEFAULT_REGISTRY_URL "https://slighting4275.github.io/bulkheads"

typedef struct ScPkgIndexDep {
    char *name;
    char *req;
    char *kind; /* "normal", etc. */
} ScPkgIndexDep;

typedef struct ScPkgIndexEntry {
    char *name;
    char *vers;
    ScPkgIndexDep *deps;
    size_t dep_count;
    char cksum[65];      /* archive_sha256 (64 lowercase hex) */
    char tree_cksum[65]; /* Optional tree_sha256 (empty or 64 lowercase hex) */
    ScPkgSafety safety_tier;
    char *min_compiler;  /* Optional SemVer string, nullptr if omitted/null */
    bool yanked;
} ScPkgIndexEntry;

typedef struct ScPkgIndexPkg {
    ScPkgIndexEntry *entries;
    size_t count;
} ScPkgIndexPkg;

typedef struct ScPkgIndexConfig {
    char *dl;
    int64_t index_version;
} ScPkgIndexConfig;

/* Normalizes an index URL ("sparse+https://..." or "https://...", or test-only
 * file://) into canonical base URL (no "sparse+" prefix, no trailing '/') and
 * canonical lockfile source ("sparse+<base>"). */
[[nodiscard]] bool sc_pkg_index_normalize_url(const char *raw_url,
                                              bool allow_file_urls,
                                              char *out_base, size_t base_cap,
                                              char *out_source, size_t src_cap,
                                              char *err, size_t err_cap);

/* Maps lowercase package name to RFC 2789 sparse index relative bucket path. */
[[nodiscard]] bool sc_pkg_index_bucket_path(const char *pkg_name,
                                            char *out_rel, size_t cap,
                                            char *err, size_t err_cap);

/* Fetches (when refresh=true, using ETag If-None-Match/304) or reads cached
 * config.json for the given normalized base index URL. */
[[nodiscard]] bool sc_pkg_index_load_config(const char *cache_root,
                                            const char *base_url,
                                            bool allow_file_urls,
                                            bool refresh,
                                            ScPkgIndexConfig *out,
                                            char *err, size_t err_cap);

/* Parses a local config.json file strictly (validating dl template and
 * index_version == 1) without going through the client cache. */
[[nodiscard]] bool sc_pkg_index_parse_config_file(const char *config_path,
                                                  bool allow_file_urls,
                                                  ScPkgIndexConfig *out,
                                                  char *err, size_t err_cap);
void sc_pkg_index_config_destroy(ScPkgIndexConfig *cfg);

/* Expands config.dl template replacing {crate} and {version}, validating scheme. */
[[nodiscard]] bool sc_pkg_index_dl_url(const ScPkgIndexConfig *cfg,
                                       const char *pkg_name,
                                       const char *version,
                                       bool allow_file_urls,
                                       char *out_url, size_t cap,
                                       char *err, size_t err_cap);

/* Fetches (when refresh=true, using ETag If-None-Match/304) or reads cached
 * NDJSON package entries from the sparse index. */
[[nodiscard]] bool sc_pkg_index_load_pkg(const char *cache_root,
                                         const char *base_url,
                                         const char *pkg_name,
                                         bool allow_file_urls,
                                         bool refresh,
                                         ScPkgIndexPkg *out,
                                         char *err, size_t err_cap);

/* Parses a local NDJSON bucket file for pkg_name directly. When
 * reject_duplicates is true, duplicate version lines fail closed. */
[[nodiscard]] bool sc_pkg_index_parse_pkg_file(const char *bucket_file_path,
                                               const char *pkg_name,
                                               bool reject_duplicates,
                                               ScPkgIndexPkg *out,
                                               char *err, size_t err_cap);
void sc_pkg_index_pkg_destroy(ScPkgIndexPkg *pkg);

#endif /* SC_PKG_INDEX_H */

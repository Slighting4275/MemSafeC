#ifndef SC_PKG_MANIFEST_H
#define SC_PKG_MANIFEST_H

/*
 * Strict declarative manifest (`safec23.toml`) parser & validator.
 * Rejects unknown tables/keys, path escapes (.., absolute, symlinks outside
 * root), [filc_c] in pure packages, and non-HTTPS URLs (except explicit test
 * file:// mode).
 */

#include "driver/options.h"

#include <stddef.h>
#include <stdint.h>

typedef enum ScPkgSafety : uint8_t {
    SC_PKG_SAFETY_PURE = 0,
    SC_PKG_SAFETY_FILC_C,
} ScPkgSafety;

typedef enum ScPkgDepKind : uint8_t {
    SC_PKG_DEP_PATH = 0,
    SC_PKG_DEP_URL,
    SC_PKG_DEP_REGISTRY,
} ScPkgDepKind;

typedef struct ScPkgRegistry {
    char *name;
    char *index_url; /* Raw validated URL from [registries] */
} ScPkgRegistry;

typedef struct ScPkgBin {
    char *name;
    char *entry;
} ScPkgBin;

typedef struct ScPkgDep {
    char *name;
    ScPkgDepKind kind;
    char *path;        /* For SC_PKG_DEP_PATH */
    char *url;         /* For SC_PKG_DEP_URL */
    char sha256[65];   /* For SC_PKG_DEP_URL (64 lowercase hex + NUL) */
    char *version_req; /* For SC_PKG_DEP_REGISTRY */
    char *registry;    /* For SC_PKG_DEP_REGISTRY (nullptr -> "default") */
} ScPkgDep;

typedef struct ScPkgManifest {
    int64_t schema;
    char *name;
    char *version;
    char *edition;
    char *license;
    char *min_compiler; /* Optional, nullptr if omitted */
    ScPkgSafety safety;

    bool has_lib;
    char *lib_include_dir; /* Default "include" when has_lib */
    char **lib_sources;
    size_t lib_source_count;

    ScPkgBin *bins;
    size_t bin_count;

    bool has_build;
    bool has_default_backend;
    ScBackend default_backend;
    bool has_trap_overflow;
    bool trap_overflow;
    bool has_werror;
    bool werror;

    ScPkgRegistry *registries;
    size_t registry_count;

    ScPkgDep *deps;
    size_t dep_count;

    bool has_filc_c;
    char **filc_c_sources;
    size_t filc_c_source_count;
    char **filc_c_include_dirs;
    size_t filc_c_include_dir_count;
    char **filc_c_headers;
    size_t filc_c_header_count;
    char **filc_c_cflags;
    size_t filc_c_cflag_count;
    char **filc_c_exported_symbols;
    size_t filc_c_exported_symbol_count;
    char **filc_c_sys_libs;
    size_t filc_c_sys_lib_count;
} ScPkgManifest;

typedef struct ScPkgManifestOpts {
    bool allow_file_urls; /* Explicit internal test flag only; production is HTTPS-only. */
} ScPkgManifestOpts;

/* Validates package identifier syntax: [a-z][a-z0-9_-]*, 1..64 chars. */
bool sc_pkg_valid_name(const char *s);

/* Validates strict SemVer 2.0: MAJOR.MINOR.PATCH[-prerelease][+build]. */
bool sc_pkg_valid_semver(const char *s);

/* Validates 64 lowercase hex characters. */
bool sc_pkg_valid_sha256_hex(const char *s);

/* Validates a manifest-internal relative path (no empty, no leading /, no .., no \). */
bool sc_pkg_valid_rel_path(const char *rel);

/* Verifies that <pkg_root>/<rel> stays strictly inside canonicalized pkg_root
 * (rejecting symlinks resolving outside pkg_root). Writes canonical path if
 * out_canon != nullptr. If require_exists is true, fails when target is missing. */
[[nodiscard]] bool sc_pkg_confine_path(const char *pkg_root, const char *rel,
                                       bool require_exists,
                                       char *out_canon, size_t out_cap,
                                       char *err, size_t err_cap);

/* Parses and validates <pkg_root>/safec23.toml. */
[[nodiscard]] bool sc_pkg_manifest_load(const char *pkg_root,
                                        const ScPkgManifestOpts *opts,
                                        ScPkgManifest *out,
                                        char *err, size_t err_cap);

void sc_pkg_manifest_destroy(ScPkgManifest *m);

const char *sc_pkg_safety_str(ScPkgSafety s);

/* Resolves a registry name (nullptr -> "default") using strict precedence:
 * 1. Explicit [registries].<name> in safec23.toml
 * 2. SAFEC23_REGISTRY_URL env override (for "default")
 * 3. Built-in SC_PKG_DEFAULT_REGISTRY_URL fallback (for "default")
 * Returns normalized base URL and canonical "sparse+<base>" source string. */
[[nodiscard]] bool sc_pkg_manifest_resolve_registry(const ScPkgManifest *m,
                                                    const char *reg_name,
                                                    bool allow_file_urls,
                                                    char *out_base, size_t base_cap,
                                                    char *out_source, size_t src_cap,
                                                    char *err, size_t err_cap);

/* The registry that `dep`, declared by m, comes from. m's own [registries] come first.
 * Otherwise a package on disk or in a 'url' archive uses the app's, as above. A package
 * from the registry `host` (its source string, else nullptr) uses that one by default
 * and cannot use the names in the app's manifest. An undefined name is an error. */
[[nodiscard]] bool sc_pkg_manifest_dep_registry(const ScPkgManifest *m, const ScPkgManifest *app, const char *host,
                                                const ScPkgDep *dep, bool allow_file_urls,
                                                char *out_base, size_t base_cap,
                                                char *out_source, size_t src_cap,
                                                char *err, size_t err_cap);

/* Whether m can be published: no dependency names a `registry`, and [registries] has no
 * default. The index has no field for either, so they would be lost. */
[[nodiscard]] bool sc_pkg_manifest_one_registry(const ScPkgManifest *m, char *err, size_t err_cap);

#endif /* SC_PKG_MANIFEST_H */

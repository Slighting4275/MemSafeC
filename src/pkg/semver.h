#ifndef SC_PKG_SEMVER_H
#define SC_PKG_SEMVER_H

/*
 * Strict SemVer 2.0.0 parsing, precedence comparison, and Cargo-compatible
 * version requirement matching (^, ~, =, >=, <=, >, <, comma-separated AND).
 */

#include <stddef.h>
#include <stdint.h>

static constexpr size_t SC_SEMVER_MAX_PRERELEASE = 32;
static constexpr size_t SC_SEMVER_MAX_CLAUSES = 32;

typedef struct ScSemver {
    uint64_t major;
    uint64_t minor;
    uint64_t patch;
    char **prerelease;
    size_t prerelease_count;
    char *build; /* Optional build metadata (validated, ignored in precedence) */
} ScSemver;

typedef enum ScSemverOp : uint8_t {
    SC_SV_CARET = 0, /* ^ (or bare version) */
    SC_SV_TILDE,     /* ~ */
    SC_SV_EQ,        /* = */
    SC_SV_GT,        /* > */
    SC_SV_GE,        /* >= */
    SC_SV_LT,        /* < */
    SC_SV_LE,        /* <= */
    SC_SV_WILDCARD,  /* * */
} ScSemverOp;

typedef struct ScSemverClause {
    ScSemverOp op;
    ScSemver ver;
    uint8_t parts; /* 0 for wildcard, 1=MAJOR, 2=MAJOR.MINOR, 3=MAJOR.MINOR.PATCH */
} ScSemverClause;

typedef struct ScSemverReq {
    ScSemverClause *clauses;
    size_t count;
} ScSemverReq;

/* Parses a strict SemVer 2.0.0 string: MAJOR.MINOR.PATCH[-prerelease][+build]. */
[[nodiscard]] bool sc_semver_parse(const char *s, ScSemver *out, char *err, size_t err_cap);
void sc_semver_destroy(ScSemver *v);

/* SemVer 2.0.0 §11 precedence comparison (< 0, 0, > 0). Build metadata ignored. */
int sc_semver_cmp(const ScSemver *a, const ScSemver *b);

/* Parses comma-separated AND version constraints (^, ~, =, >=, <=, >, <, *). */
[[nodiscard]] bool sc_semver_req_parse(const char *s, ScSemverReq *out, char *err, size_t err_cap);
void sc_semver_req_destroy(ScSemverReq *req);

/* Evaluates whether candidate version v satisfies all clauses in req. */
bool sc_semver_req_matches(const ScSemverReq *req, const ScSemver *v);

#endif /* SC_PKG_SEMVER_H */

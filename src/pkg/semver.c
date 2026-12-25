/*
 * The C API of semver.h over the Safe C23 implementation in semver.sc. This
 * file only turns strings into slices, owns the memory and words the errors.
 */

#include "pkg/semver.h"
#include "semver_sc.h" /* Generated from semver.sc by the bootstrap. */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static_assert(sizeof(((struct SvParsed){}).prerelease) / sizeof(struct SvSpan) == SC_SEMVER_MAX_PRERELEASE);
static_assert((int)SV_CARET == SC_SV_CARET && (int)SV_TILDE == SC_SV_TILDE && (int)SV_EQ == SC_SV_EQ &&
              (int)SV_GT == SC_SV_GT && (int)SV_GE == SC_SV_GE && (int)SV_LT == SC_SV_LT &&
              (int)SV_LE == SC_SV_LE && (int)SV_WILDCARD == SC_SV_WILDCARD);

static void *allocate(size_t count, size_t size) {
    void *p = calloc(count, size);
    if (p == nullptr) abort();
    return p;
}

static sc_slice_c_uint8_t bytes(const char *s) {
    return (sc_slice_c_uint8_t){ .ptr = (const uint8_t *)s, .len = s != nullptr ? strlen(s) : 0 };
}

static char *copy_span(const char *s, struct SvSpan span) {
    char *p = allocate(span.len + 1, 1);
    memcpy(p, s + span.at, span.len);
    return p;
}

static ScSemver own(const char *s, const struct SvParsed *v) {
    ScSemver out = { .major = v->major, .minor = v->minor, .patch = v->patch };
    if (v->prerelease_count > 0) {
        out.prerelease = allocate(v->prerelease_count, sizeof(*out.prerelease));
        out.prerelease_count = v->prerelease_count;
        for (size_t i = 0; i < v->prerelease_count; ++i) out.prerelease[i] = copy_span(s, v->prerelease[i]);
    }
    if (v->build.len > 0) out.build = copy_span(s, v->build);
    return out;
}

/* Borrows v, taking its identifier slices from *pool. */
static struct SvVersion borrow(const ScSemver *v, struct SvIdent **pool) {
    struct SvIdent *idents = *pool;
    for (size_t i = 0; i < v->prerelease_count; ++i) idents[i].text = bytes(v->prerelease[i]);
    *pool += v->prerelease_count;
    return (struct SvVersion){ .major = v->major, .minor = v->minor, .patch = v->patch,
                               .prerelease = { .ptr = idents, .len = v->prerelease_count } };
}

static struct SvIdent *ident_pool(size_t count) {
    return count > 0 ? allocate(count, sizeof(struct SvIdent)) : nullptr;
}

/* at is the offending part of s. */
static void report(char *err, size_t cap, enum SvStatus status, const char *s, struct SvSpan at) {
    static const char *const formats[] = {
        [SV_EMPTY_VERSION] = "empty SemVer string",
        [SV_EMPTY_REQUIREMENT] = "empty SemVer requirement",
        [SV_BAD_VERSION] = "invalid SemVer 2.0.0 version '%.*s'",
        [SV_TOO_MANY_IDENTS] = "too many SemVer prerelease identifiers",
        [SV_BAD_PRERELEASE] = "invalid SemVer prerelease identifier",
        [SV_BAD_BUILD] = "invalid SemVer build metadata",
        [SV_EMPTY_CLAUSE] = "empty SemVer constraint clause",
        [SV_BAD_OPERATOR] = "invalid SemVer operator in '%.*s'",
        [SV_BAD_MAJOR] = "invalid SemVer major version in '%.*s'",
        [SV_BAD_MINOR] = "invalid SemVer minor version in '%.*s'",
        [SV_BAD_PATCH] = "invalid SemVer patch version in '%.*s'",
        [SV_TRAILING_TEXT] = "unexpected trailing text in SemVer constraint '%.*s'",
        [SV_TOO_MANY_CLAUSES] = "too many clauses in SemVer requirement '%.*s'",
    };
    if (err == nullptr || cap == 0) return;
    int length = at.len < INT_MAX ? (int)at.len : INT_MAX;
    snprintf(err, cap, formats[status], length, s != nullptr ? s + at.at : "");
}

void sc_semver_destroy(ScSemver *v) {
    if (v == nullptr) return;
    for (size_t i = 0; i < v->prerelease_count; ++i) free(v->prerelease[i]);
    free(v->prerelease);
    free(v->build);
    *v = (ScSemver){};
}

bool sc_semver_parse(const char *s, ScSemver *out, char *err, size_t err_cap) {
    *out = (ScSemver){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    sc_slice_c_uint8_t text = bytes(s);
    struct SvParsed parsed = {};
    enum SvStatus status = sc_semver_core_parse(text, &parsed);
    if (status != SV_OK) {
        report(err, err_cap, status, s, (struct SvSpan){ .len = text.len });
        return false;
    }
    *out = own(s, &parsed);
    return true;
}

int sc_semver_cmp(const ScSemver *a, const ScSemver *b) {
    struct SvIdent *pool = ident_pool(a->prerelease_count + b->prerelease_count), *next = pool;
    struct SvVersion left = borrow(a, &next);
    struct SvVersion right = borrow(b, &next);
    int order = sc_semver_core_compare(&left, &right);
    free(pool);
    return order;
}

void sc_semver_req_destroy(ScSemverReq *req) {
    if (req == nullptr) return;
    for (size_t i = 0; i < req->count; ++i) sc_semver_destroy(&req->clauses[i].ver);
    free(req->clauses);
    *req = (ScSemverReq){};
}

bool sc_semver_req_parse(const char *s, ScSemverReq *out, char *err, size_t err_cap) {
    *out = (ScSemverReq){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    struct SvParsedClause *parsed = allocate(SC_SEMVER_MAX_CLAUSES, sizeof(*parsed));
    size_t count = 0;
    struct SvSpan failed = {};
    enum SvStatus status = sc_semver_core_parse_requirement(
        bytes(s), (sc_slice_struct_SvParsedClause){ .ptr = parsed, .len = SC_SEMVER_MAX_CLAUSES }, &count, &failed);
    if (status == SV_OK) {
        *out = (ScSemverReq){ .clauses = allocate(count, sizeof(*out->clauses)), .count = count };
        for (size_t i = 0; i < count; ++i) {
            out->clauses[i] = (ScSemverClause){ .op = (ScSemverOp)parsed[i].op, .ver = own(s, &parsed[i].version),
                                                .parts = parsed[i].parts };
        }
    } else {
        report(err, err_cap, status, s, failed);
    }
    free(parsed);
    return status == SV_OK;
}

bool sc_semver_req_matches(const ScSemverReq *req, const ScSemver *v) {
    if (req == nullptr || req->count == 0 || v == nullptr) return false;
    size_t idents = v->prerelease_count;
    for (size_t i = 0; i < req->count; ++i) idents += req->clauses[i].ver.prerelease_count;
    struct SvIdent *pool = ident_pool(idents), *next = pool;
    struct SvClause *clauses = allocate(req->count, sizeof(*clauses));
    for (size_t i = 0; i < req->count; ++i) {
        const ScSemverClause *c = &req->clauses[i];
        clauses[i] = (struct SvClause){ .op = (enum SvOp)c->op, .parts = c->parts, .version = borrow(&c->ver, &next) };
    }
    struct SvVersion version = borrow(v, &next);
    bool matches = sc_semver_core_matches((sc_slice_c_struct_SvClause){ .ptr = clauses, .len = req->count }, &version);
    free(clauses);
    free(pool);
    return matches;
}

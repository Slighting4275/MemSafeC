#define _XOPEN_SOURCE 700

#include "pkg/semver.h"

#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *sv_strndup(const char *s, size_t n) {
    char *p = malloc(n + 1);
    if (p == nullptr) abort();
    if (n > 0) memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

void sc_semver_destroy(ScSemver *v) {
    if (v == nullptr) return;
    for (size_t i = 0; i < v->prerelease_count; ++i) free(v->prerelease[i]);
    free(v->prerelease);
    free(v->build);
    *v = (ScSemver){};
}

static bool parse_u64_strict(const char **pp, uint64_t *out) {
    const char *p = *pp;
    if (*p < '0' || *p > '9') return false;
    if (*p == '0' && p[1] >= '0' && p[1] <= '9') return false; /* no leading zeros */
    uint64_t val = 0;
    while (*p >= '0' && *p <= '9') {
        uint64_t tmp = 0;
        if (ckd_mul(&tmp, val, 10ULL) || ckd_add(&val, tmp, (uint64_t)(*p - '0'))) return false;
        p++;
    }
    *pp = p;
    *out = val;
    return true;
}

static bool is_ident_char(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
           (c >= 'a' && c <= 'z') || c == '-';
}

static bool parse_prerelease_and_build(const char **pp, ScSemver *out, char *err, size_t err_cap) {
    const char *p = *pp;
    if (*p == '-') {
        p++;
        char *parts[SC_SEMVER_MAX_PRERELEASE];
        size_t count = 0;
        for (;;) {
            if (count >= SC_SEMVER_MAX_PRERELEASE) {
                for (size_t i = 0; i < count; ++i) free(parts[i]);
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "too many SemVer prerelease identifiers");
                return false;
            }
            const char *seg = p;
            bool all_digits = true;
            while (is_ident_char(*p)) {
                if (*p < '0' || *p > '9') all_digits = false;
                p++;
            }
            size_t len = (size_t)(p - seg);
            if (len == 0 || (all_digits && len > 1 && seg[0] == '0')) {
                for (size_t i = 0; i < count; ++i) free(parts[i]);
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid SemVer prerelease identifier");
                return false;
            }
            parts[count++] = sv_strndup(seg, len);
            if (*p == '.') { p++; continue; }
            break;
        }
        out->prerelease = malloc(count * sizeof(*out->prerelease));
        if (out->prerelease == nullptr) abort();
        memcpy(out->prerelease, parts, count * sizeof(*out->prerelease));
        out->prerelease_count = count;
    }
    if (*p == '+') {
        p++;
        const char *bstart = p;
        for (;;) {
            const char *seg = p;
            while (is_ident_char(*p)) p++;
            if (p == seg) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid SemVer build metadata");
                return false;
            }
            if (*p == '.') { p++; continue; }
            break;
        }
        out->build = sv_strndup(bstart, (size_t)(p - bstart));
    }
    *pp = p;
    return true;
}

bool sc_semver_parse(const char *s, ScSemver *out, char *err, size_t err_cap) {
    *out = (ScSemver){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (s == nullptr || s[0] == '\0') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "empty SemVer string");
        return false;
    }
    const char *p = s;
    if (!parse_u64_strict(&p, &out->major) || *p != '.') goto bad;
    p++;
    if (!parse_u64_strict(&p, &out->minor) || *p != '.') goto bad;
    p++;
    if (!parse_u64_strict(&p, &out->patch)) goto bad;
    if (!parse_prerelease_and_build(&p, out, err, err_cap)) {
        sc_semver_destroy(out);
        return false;
    }
    if (*p != '\0') goto bad;
    return true;

bad:
    sc_semver_destroy(out);
    if (err != nullptr && err_cap > 0 && err[0] == '\0') {
        snprintf(err, err_cap, "invalid SemVer 2.0.0 version '%s'", s);
    }
    return false;
}

static bool ident_is_numeric(const char *s) {
    if (s[0] == '\0') return false;
    for (const char *p = s; *p != '\0'; ++p) {
        if (*p < '0' || *p > '9') return false;
    }
    return true;
}

static int cmp_numeric_ident(const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b);
    if (la != lb) return la < lb ? -1 : 1;
    int c = strcmp(a, b);
    return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

int sc_semver_cmp(const ScSemver *a, const ScSemver *b) {
    if (a->major != b->major) return a->major < b->major ? -1 : 1;
    if (a->minor != b->minor) return a->minor < b->minor ? -1 : 1;
    if (a->patch != b->patch) return a->patch < b->patch ? -1 : 1;

    bool a_pre = a->prerelease_count > 0;
    bool b_pre = b->prerelease_count > 0;
    if (!a_pre && !b_pre) return 0;
    if (!a_pre && b_pre) return 1;  /* normal > prerelease */
    if (a_pre && !b_pre) return -1; /* prerelease < normal */

    size_t n = a->prerelease_count < b->prerelease_count ? a->prerelease_count : b->prerelease_count;
    for (size_t i = 0; i < n; ++i) {
        const char *ia = a->prerelease[i];
        const char *ib = b->prerelease[i];
        bool na = ident_is_numeric(ia);
        bool nb = ident_is_numeric(ib);
        int c = 0;
        if (na && nb) c = cmp_numeric_ident(ia, ib);
        else if (na != nb) c = na ? -1 : 1; /* numeric < alphanumeric */
        else {
            int sc = strcmp(ia, ib);
            c = sc < 0 ? -1 : (sc > 0 ? 1 : 0);
        }
        if (c != 0) return c;
    }
    if (a->prerelease_count != b->prerelease_count) {
        return a->prerelease_count < b->prerelease_count ? -1 : 1;
    }
    return 0;
}

void sc_semver_req_destroy(ScSemverReq *req) {
    if (req == nullptr) return;
    for (size_t i = 0; i < req->count; ++i) sc_semver_destroy(&req->clauses[i].ver);
    free(req->clauses);
    *req = (ScSemverReq){};
}

static void skip_ws(const char **pp) {
    while (**pp == ' ' || **pp == '\t') (*pp)++;
}

static bool parse_clause(const char *start, const char *end, ScSemverClause *out,
                         char *err, size_t err_cap) {
    *out = (ScSemverClause){};
    while (start < end && (*start == ' ' || *start == '\t')) start++;
    while (end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
    if (start >= end) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "empty SemVer constraint clause");
        return false;
    }
    char *buf = sv_strndup(start, (size_t)(end - start));
    const char *p = buf;

    if (strcmp(p, "*") == 0) {
        out->op = SC_SV_WILDCARD;
        out->parts = 0;
        free(buf);
        return true;
    }

    if (p[0] == '>' && p[1] == '=') { out->op = SC_SV_GE; p += 2; }
    else if (p[0] == '<' && p[1] == '=') { out->op = SC_SV_LE; p += 2; }
    else if (p[0] == '>') { out->op = SC_SV_GT; p += 1; }
    else if (p[0] == '<') { out->op = SC_SV_LT; p += 1; }
    else if (p[0] == '=') { out->op = SC_SV_EQ; p += 1; }
    else if (p[0] == '^') { out->op = SC_SV_CARET; p += 1; }
    else if (p[0] == '~') { out->op = SC_SV_TILDE; p += 1; }
    else if (p[0] >= '0' && p[0] <= '9') { out->op = SC_SV_CARET; }
    else {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid SemVer operator in '%s'", buf);
        free(buf);
        return false;
    }

    skip_ws(&p);
    if (!parse_u64_strict(&p, &out->ver.major)) {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid SemVer major version in '%s'", buf);
        free(buf);
        return false;
    }
    out->parts = 1;
    if (*p == '.') {
        p++;
        if (!parse_u64_strict(&p, &out->ver.minor)) {
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid SemVer minor version in '%s'", buf);
            free(buf);
            return false;
        }
        out->parts = 2;
        if (*p == '.') {
            p++;
            if (!parse_u64_strict(&p, &out->ver.patch)) {
                if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "invalid SemVer patch version in '%s'", buf);
                free(buf);
                return false;
            }
            out->parts = 3;
            if (!parse_prerelease_and_build(&p, &out->ver, err, err_cap)) {
                sc_semver_destroy(&out->ver);
                free(buf);
                return false;
            }
        }
    }
    if (*p != '\0') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "unexpected trailing text in SemVer constraint '%s'", buf);
        sc_semver_destroy(&out->ver);
        free(buf);
        return false;
    }
    free(buf);
    return true;
}

bool sc_semver_req_parse(const char *s, ScSemverReq *out, char *err, size_t err_cap) {
    *out = (ScSemverReq){};
    if (err != nullptr && err_cap > 0) err[0] = '\0';
    if (s == nullptr || s[0] == '\0') {
        if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "empty SemVer requirement");
        return false;
    }

    ScSemverClause clauses[SC_SEMVER_MAX_CLAUSES];
    size_t count = 0;
    const char *p = s;
    for (;;) {
        if (count >= SC_SEMVER_MAX_CLAUSES) {
            for (size_t i = 0; i < count; ++i) sc_semver_destroy(&clauses[i].ver);
            if (err != nullptr && err_cap > 0) snprintf(err, err_cap, "too many clauses in SemVer requirement '%s'", s);
            return false;
        }
        const char *comma = strchr(p, ',');
        const char *end = comma != nullptr ? comma : p + strlen(p);
        if (!parse_clause(p, end, &clauses[count], err, err_cap)) {
            for (size_t i = 0; i < count; ++i) sc_semver_destroy(&clauses[i].ver);
            return false;
        }
        count++;
        if (comma == nullptr) break;
        p = comma + 1;
    }

    out->clauses = malloc(count * sizeof(*out->clauses));
    if (out->clauses == nullptr) abort();
    memcpy(out->clauses, clauses, count * sizeof(*out->clauses));
    out->count = count;
    return true;
}

static bool match_clause(const ScSemverClause *c, const ScSemver *v) {
    const ScSemver *r = &c->ver;
    switch (c->op) {
    case SC_SV_WILDCARD:
        return true;
    case SC_SV_EQ:
        if (c->parts == 3) return sc_semver_cmp(v, r) == 0;
        if (c->parts == 2) return v->major == r->major && v->minor == r->minor;
        return v->major == r->major;
    case SC_SV_GE:
        return sc_semver_cmp(v, r) >= 0;
    case SC_SV_GT:
        if (c->parts == 3) return sc_semver_cmp(v, r) > 0;
        if (c->parts == 2) return v->major > r->major || (v->major == r->major && v->minor > r->minor);
        return v->major > r->major;
    case SC_SV_LT:
        return sc_semver_cmp(v, r) < 0;
    case SC_SV_LE:
        if (c->parts == 3) return sc_semver_cmp(v, r) <= 0;
        if (c->parts == 2) return v->major < r->major || (v->major == r->major && v->minor <= r->minor);
        return v->major <= r->major;
    case SC_SV_TILDE: {
        if (sc_semver_cmp(v, r) < 0) return false;
        if (c->parts == 1) return v->major == r->major;
        return v->major == r->major && v->minor == r->minor;
    }
    case SC_SV_CARET: {
        if (sc_semver_cmp(v, r) < 0) return false;
        if (r->major > 0) return v->major == r->major;
        if (c->parts == 1) return v->major == 0;
        if (r->minor > 0) return v->major == 0 && v->minor == r->minor;
        if (c->parts == 2) return v->major == 0 && v->minor == 0;
        return v->major == 0 && v->minor == 0 && v->patch == r->patch;
    }
    }
    return false;
}

bool sc_semver_req_matches(const ScSemverReq *req, const ScSemver *v) {
    if (req == nullptr || req->count == 0 || v == nullptr) return false;
    /* Pre-release versions only match if an explicit clause names a prerelease
     * on the exact same (major, minor, patch) tuple (Cargo/SemVer rule). */
    if (v->prerelease_count > 0) {
        bool pre_opt_in = false;
        for (size_t i = 0; i < req->count; ++i) {
            const ScSemver *cv = &req->clauses[i].ver;
            if (cv->prerelease_count > 0 &&
                cv->major == v->major && cv->minor == v->minor && cv->patch == v->patch) {
                pre_opt_in = true;
                break;
            }
        }
        if (!pre_opt_in) return false;
    }
    for (size_t i = 0; i < req->count; ++i) {
        if (!match_clause(&req->clauses[i], v)) return false;
    }
    return true;
}

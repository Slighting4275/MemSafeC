/*
 * SemVer 2.0.0 parsing, precedence and Cargo-compatible requirement matching
 * in Safe C23. The bootstrap emits this unit with `emit-c --lib`; semver.c
 * adapts it to the C API in semver.h.
 *
 * Nothing here allocates or needs a terminator. Parsing reports where each
 * piece lies in the text, comparison borrows identifiers as slices.
 */

#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>

static constexpr size_t SV_MAX_PRERELEASE = 32;

enum SvStatus : uint8_t {
    SV_OK = 0,
    SV_EMPTY_VERSION,
    SV_BAD_VERSION,
    SV_TOO_MANY_IDENTS,
    SV_BAD_PRERELEASE,
    SV_BAD_BUILD,
    SV_EMPTY_REQUIREMENT,
    SV_EMPTY_CLAUSE,
    SV_BAD_OPERATOR,
    SV_BAD_MAJOR,
    SV_BAD_MINOR,
    SV_BAD_PATCH,
    SV_TRAILING_TEXT,
    SV_TOO_MANY_CLAUSES,
};

/* Same values as ScSemverOp; semver.c checks that. */
enum SvOp : uint8_t {
    SV_CARET = 0,
    SV_TILDE,
    SV_EQ,
    SV_GT,
    SV_GE,
    SV_LT,
    SV_LE,
    SV_WILDCARD,
};

struct SvSpan {
    size_t at;
    size_t len;
};

/* A parsed version. Spans index the parsed text; an empty build span means none. */
struct SvParsed {
    uint64_t major;
    uint64_t minor;
    uint64_t patch;
    struct SvSpan prerelease[SV_MAX_PRERELEASE];
    size_t prerelease_count;
    struct SvSpan build;
};

struct SvParsedClause {
    enum SvOp op;
    uint8_t parts; /* 0 for a wildcard, else how many of MAJOR.MINOR.PATCH were given. */
    struct SvParsed version;
};

struct SvIdent {
    const uint8_t[_Slice] text;
};

/* What precedence depends on. */
struct SvVersion {
    uint64_t major;
    uint64_t minor;
    uint64_t patch;
    const struct SvIdent[_Slice] prerelease;
};

struct SvClause {
    enum SvOp op;
    uint8_t parts;
    struct SvVersion version;
};

static bool is_digit(uint8_t c) {
    return c >= '0' && c <= '9';
}

static bool is_ident_char(uint8_t c) {
    return is_digit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-';
}

static bool is_blank(uint8_t c) {
    return c == ' ' || c == '\t';
}

/* Whether the byte at `at` exists and is c. */
static bool next_is(const uint8_t[_Slice] text, size_t at, uint8_t c) {
    return at < text.len && text[at] == c;
}

/* A decimal number without leading zeros that fits uint64_t. */
static bool parse_number(const uint8_t[_Slice] text, size_t *at, uint64_t *out) {
    size_t p = *at;
    size_t first = p;
    uint64_t value = 0;
    while (p < text.len && is_digit(text[p])) {
        uint64_t scaled = 0;
        if (ckd_mul(&scaled, value, 10ULL) || ckd_add(&value, scaled, (uint64_t)(text[p] - '0'))) return false;
        ++p;
    }
    if (p == first || (p - first > 1 && text[first] == '0')) return false;
    *at = p;
    *out = value;
    return true;
}

/* Skips one identifier. */
static size_t ident_end(const uint8_t[_Slice] text, size_t at) {
    size_t p = at;
    while (p < text.len && is_ident_char(text[p])) ++p;
    return p;
}

static bool is_numeric(const uint8_t[_Slice] ident) {
    for (size_t i = 0; i < ident.len; ++i) {
        if (!is_digit(ident[i])) return false;
    }
    return ident.len > 0;
}

/* The optional -prerelease and +build suffixes. */
static enum SvStatus parse_suffixes(const uint8_t[_Slice] text, size_t *at, struct SvParsed *out) {
    size_t p = *at;
    if (next_is(text, p, '-')) {
        size_t count = 0;
        do {
            ++p;
            if (count >= SV_MAX_PRERELEASE) return SV_TOO_MANY_IDENTS;
            size_t end = ident_end(text, p);
            size_t len = end - p;
            if (len == 0 || (len > 1 && text[p] == '0' && is_numeric(text[p..end]))) return SV_BAD_PRERELEASE;
            out->prerelease[count] = (struct SvSpan){ .at = p, .len = len };
            ++count;
            p = end;
        } while (next_is(text, p, '.'));
        out->prerelease_count = count;
    }
    if (next_is(text, p, '+')) {
        size_t first = p + 1;
        do {
            ++p;
            size_t end = ident_end(text, p);
            if (end == p) return SV_BAD_BUILD;
            p = end;
        } while (next_is(text, p, '.'));
        out->build = (struct SvSpan){ .at = first, .len = p - first };
    }
    *at = p;
    return SV_OK;
}

/* MAJOR.MINOR.PATCH[-prerelease][+build]. *out is meaningful only for SV_OK. */
enum SvStatus sc_semver_core_parse(const uint8_t[_Slice] text, struct SvParsed *out) {
    struct SvParsed v = {};
    if (text.len == 0) return SV_EMPTY_VERSION;
    size_t at = 0;
    if (!parse_number(text, &at, &v.major) || !next_is(text, at, '.')) return SV_BAD_VERSION;
    ++at;
    if (!parse_number(text, &at, &v.minor) || !next_is(text, at, '.')) return SV_BAD_VERSION;
    ++at;
    if (!parse_number(text, &at, &v.patch)) return SV_BAD_VERSION;
    enum SvStatus status = parse_suffixes(text, &at, &v);
    if (status != SV_OK) return status;
    if (at != text.len) return SV_BAD_VERSION;
    *out = v;
    return SV_OK;
}

static int compare_numbers(uint64_t a, uint64_t b) {
    if (a == b) return 0;
    return a < b ? -1 : 1;
}

static int compare_bytes(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    size_t n = a.len < b.len ? a.len : b.len;
    for (size_t i = 0; i < n; ++i) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    return compare_numbers(a.len, b.len);
}

/* Numeric identifiers rank below others, and by value: without leading zeros
 * the longer one is the larger. */
static int compare_idents(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    bool a_numeric = is_numeric(a);
    bool b_numeric = is_numeric(b);
    if (a_numeric != b_numeric) return a_numeric ? -1 : 1;
    if (a_numeric && a.len != b.len) return a.len < b.len ? -1 : 1;
    return compare_bytes(a, b);
}

/* SemVer 2.0.0 section 11 precedence: negative, 0 or positive. */
int sc_semver_core_compare(const struct SvVersion *a, const struct SvVersion *b) {
    int order = compare_numbers(a->major, b->major);
    if (order == 0) order = compare_numbers(a->minor, b->minor);
    if (order == 0) order = compare_numbers(a->patch, b->patch);
    if (order != 0) return order;

    const struct SvIdent[_Slice] a_pre = a->prerelease;
    const struct SvIdent[_Slice] b_pre = b->prerelease;
    if (a_pre.len == 0 || b_pre.len == 0) return compare_numbers(b_pre.len, a_pre.len); /* A release ranks above. */
    size_t n = a_pre.len < b_pre.len ? a_pre.len : b_pre.len;
    for (size_t i = 0; i < n; ++i) {
        order = compare_idents(a_pre[i].text, b_pre[i].text);
        if (order != 0) return order;
    }
    return compare_numbers(a_pre.len, b_pre.len);
}

/* One clause without surrounding blanks. `base` is its offset in the whole
 * requirement, which the reported spans index. */
static enum SvStatus parse_clause(const uint8_t[_Slice] text, size_t base, struct SvParsedClause *out) {
    struct SvParsedClause c = {};
    if (text.len == 0) return SV_EMPTY_CLAUSE;
    size_t at = 1;
    bool or_equal = next_is(text, 1, '=');
    switch (text[0]) {
        case '*':
            if (text.len != 1) return SV_BAD_OPERATOR;
            c.op = SV_WILDCARD;
            *out = c;
            return SV_OK;
        case '>':
            c.op = or_equal ? SV_GE : SV_GT;
            if (or_equal) at = 2;
            break;
        case '<':
            c.op = or_equal ? SV_LE : SV_LT;
            if (or_equal) at = 2;
            break;
        case '=': c.op = SV_EQ; break;
        case '^': c.op = SV_CARET; break;
        case '~': c.op = SV_TILDE; break;
        default:
            if (!is_digit(text[0])) return SV_BAD_OPERATOR;
            c.op = SV_CARET;
            at = 0;
            break;
    }
    while (at < text.len && is_blank(text[at])) ++at;

    if (!parse_number(text, &at, &c.version.major)) return SV_BAD_MAJOR;
    c.parts = 1;
    if (next_is(text, at, '.')) {
        ++at;
        if (!parse_number(text, &at, &c.version.minor)) return SV_BAD_MINOR;
        c.parts = 2;
        if (next_is(text, at, '.')) {
            ++at;
            if (!parse_number(text, &at, &c.version.patch)) return SV_BAD_PATCH;
            c.parts = 3;
            enum SvStatus status = parse_suffixes(text, &at, &c.version);
            if (status != SV_OK) return status;
        }
    }
    if (at != text.len) return SV_TRAILING_TEXT;
    for (size_t i = 0; i < c.version.prerelease_count && i < SV_MAX_PRERELEASE; ++i) c.version.prerelease[i].at += base;
    c.version.build.at += base;
    *out = c;
    return SV_OK;
}

/* Comma-separated clauses, all of which must hold. On success *count clauses
 * are written; on a clause error *failed is that clause without its blanks. */
enum SvStatus sc_semver_core_parse_requirement(const uint8_t[_Slice] text, struct SvParsedClause[_Slice] clauses,
                                               size_t *count, struct SvSpan *failed) {
    *count = 0;
    *failed = (struct SvSpan){ .at = 0, .len = text.len };
    if (text.len == 0) return SV_EMPTY_REQUIREMENT;
    size_t n = 0;
    size_t at = 0;
    for (;;) {
        if (n >= clauses.len) return SV_TOO_MANY_CLAUSES;
        size_t comma = at;
        while (comma < text.len && text[comma] != ',') ++comma;
        size_t first = at;
        size_t end = comma;
        while (first < end && is_blank(text[first])) ++first;
        while (end > first && is_blank(text[end - 1])) --end;
        enum SvStatus status = parse_clause(text[first..end], first, &clauses[n]);
        if (status != SV_OK) {
            *failed = (struct SvSpan){ .at = first, .len = end - first };
            return status;
        }
        ++n;
        if (comma >= text.len) break;
        at = comma + 1;
    }
    *count = n;
    return SV_OK;
}

static bool same_release(const struct SvVersion *a, const struct SvVersion *b) {
    return a->major == b->major && a->minor == b->minor && a->patch == b->patch;
}

/* Orders v against the parts the clause gives, so 1.4.7 equals the clause 1.4.
 * A full clause compares by precedence. */
static int compare_given(const struct SvVersion *v, const struct SvClause *c) {
    if (c->parts == 3) return sc_semver_core_compare(v, &c->version);
    int order = compare_numbers(v->major, c->version.major);
    if (order == 0 && c->parts == 2) order = compare_numbers(v->minor, c->version.minor);
    return order;
}

static bool clause_matches(const struct SvClause *c, const struct SvVersion *v) {
    const struct SvVersion *r = &c->version;
    switch (c->op) {
        case SV_WILDCARD: return true;
        case SV_EQ: return compare_given(v, c) == 0;
        case SV_GT: return compare_given(v, c) > 0;
        case SV_LE: return compare_given(v, c) <= 0;
        case SV_GE: return sc_semver_core_compare(v, r) >= 0;
        case SV_LT: return sc_semver_core_compare(v, r) < 0;
        case SV_TILDE:
            if (sc_semver_core_compare(v, r) < 0 || v->major != r->major) return false;
            return c->parts == 1 || v->minor == r->minor;
        case SV_CARET:
            /* The leftmost nonzero part given must stay the same. */
            if (sc_semver_core_compare(v, r) < 0 || v->major != r->major) return false;
            if (r->major > 0 || c->parts == 1) return true;
            if (v->minor != r->minor) return false;
            return r->minor > 0 || c->parts == 2 || v->patch == r->patch;
    }
    return false;
}

/* Whether v satisfies every clause. As in Cargo, a prerelease also needs a
 * clause that names a prerelease of the same MAJOR.MINOR.PATCH. */
bool sc_semver_core_matches(const struct SvClause[_Slice] clauses, const struct SvVersion *v) {
    bool eligible = v->prerelease.len == 0;
    for (size_t i = 0; i < clauses.len; ++i) {
        const struct SvClause *c = &clauses[i];
        if (!clause_matches(c, v)) return false;
        if (c->version.prerelease.len > 0 && same_release(&c->version, v)) eligible = true;
    }
    return eligible && clauses.len > 0;
}

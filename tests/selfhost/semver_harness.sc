/*
 * Runs src/pkg/semver.sc itself on a few versions written as string literals,
 * then on the queries in a file, one per line with tab-separated fields, and
 * prints one line per answer:
 *   p VERSION      status, or "0 MAJOR MINOR PATCH" with " -AT:LEN" for each
 *                  prerelease identifier and " +AT:LEN" for build metadata
 *   c A B          negative, 0 or positive precedence as "-1", "0" or "1"
 *   m REQ VERSION  "e" and the status of a bad requirement, or "0" or "1"
 */
#include "pkg/semver.sc"

static constexpr size_t MAX_CLAUSES = 32;

struct Idents {
    struct SvIdent items[SV_MAX_PRERELEASE];
};

static void print_span(struct SvSpan span) {
    sc_print_u64(span.at);
    sc_print(":");
    sc_print_u64(span.len);
}

static void print_parsed(const uint8_t[_Slice] text) {
    struct SvParsed v = {};
    enum SvStatus status = sc_semver_core_parse(text, &v);
    sc_print_u64((uint64_t)status);
    if (status == SV_OK) {
        sc_print(" ");
        sc_print_u64(v.major);
        sc_print(" ");
        sc_print_u64(v.minor);
        sc_print(" ");
        sc_print_u64(v.patch);
        for (size_t i = 0; i < v.prerelease_count; ++i) {
            sc_print(" -");
            print_span(v.prerelease[i]);
        }
        if (v.build.len > 0) {
            sc_print(" +");
            print_span(v.build);
        }
    }
    sc_print("\n");
}

static void take_idents(const uint8_t[_Slice] text, const struct SvParsed *v, struct SvIdent[_Slice] out) {
    for (size_t i = 0; i < v->prerelease_count; ++i) {
        size_t at = v->prerelease[i].at;
        size_t end = at + v->prerelease[i].len;
        out[i].text = text[at..end];
    }
}

static void print_order(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    struct SvParsed pa = {};
    struct SvParsed pb = {};
    if (sc_semver_core_parse(a, &pa) != SV_OK || sc_semver_core_parse(b, &pb) != SV_OK) {
        sc_print("bad\n");
        return;
    }
    struct Idents ia = {};
    struct Idents ib = {};
    take_idents(a, &pa, ia.items[0..SV_MAX_PRERELEASE]);
    take_idents(b, &pb, ib.items[0..SV_MAX_PRERELEASE]);
    struct SvVersion va = { pa.major, pa.minor, pa.patch, ia.items[0..pa.prerelease_count] };
    struct SvVersion vb = { pb.major, pb.minor, pb.patch, ib.items[0..pb.prerelease_count] };
    sc_print_i64(sc_semver_core_compare(&va, &vb));
    sc_print("\n");
}

static void print_match(const uint8_t[_Slice] requirement, const uint8_t[_Slice] version) {
    struct SvParsedClause parsed[MAX_CLAUSES] = {};
    size_t count = 0;
    struct SvSpan failed = {};
    enum SvStatus status = sc_semver_core_parse_requirement(requirement, parsed[0..MAX_CLAUSES], &count, &failed);
    if (status != SV_OK) {
        sc_print("e");
        sc_print_u64((uint64_t)status);
        sc_print(" ");
        print_span(failed);
        sc_print("\n");
        return;
    }
    struct SvParsed pv = {};
    if (sc_semver_core_parse(version, &pv) != SV_OK) {
        sc_print("bad\n");
        return;
    }
    struct Idents iv = {};
    take_idents(version, &pv, iv.items[0..SV_MAX_PRERELEASE]);
    struct SvVersion v = { pv.major, pv.minor, pv.patch, iv.items[0..pv.prerelease_count] };

    struct Idents pools[MAX_CLAUSES] = {};
    for (size_t i = 0; i < count; ++i) {
        take_idents(requirement, &parsed[i].version, pools[i].items[0..SV_MAX_PRERELEASE]);
    }
    struct SvClause clauses[MAX_CLAUSES] = {};
    for (size_t i = 0; i < count; ++i) {
        const struct SvParsed *p = &parsed[i].version;
        clauses[i] = (struct SvClause){
            .op = parsed[i].op,
            .parts = parsed[i].parts,
            .version = { p->major, p->minor, p->patch, pools[i].items[0..p->prerelease_count] },
        };
    }
    sc_print_u64(sc_semver_core_matches(clauses[0..count], &v) ? 1 : 0);
    sc_print("\n");
}

static size_t field_end(const uint8_t[_Slice] text, size_t at) {
    size_t p = at;
    while (p < text.len && text[p] != '\t' && text[p] != '\n') ++p;
    return p;
}

/* Literals reach the module as its const uint8_t[_Slice] parameters directly. */
static void print_literals(void) {
    print_parsed("1.2.3-alpha.1+build.7");
    print_parsed("");
    print_parsed("1.2.3\0");
    print_order("1.0.0-alpha.1", "1.0.0-alpha.beta");
    print_match("^1.2, <1.5", "1.4.9");
}

int main(int argc, char *argv[]) {
    if (argc != 2) return 2;
    int fd = sc_open_read(argv[1]);
    if (fd < 0) return 3;
    uint8_t buffer[32768] = {};
    int64_t got = sc_read_fd(fd, &buffer[0], sizeof(buffer));
    if (sc_close_fd(fd) != 0 || got <= 0 || (size_t)got >= sizeof(buffer)) return 4;
    const uint8_t[_Slice] text = buffer[0..(size_t)got];

    print_literals();
    size_t at = 0;
    while (at + 2 < text.len) {
        uint8_t query = text[at];
        size_t first = at + 2;
        size_t first_end = field_end(text, first);
        size_t second = first_end < text.len && text[first_end] == '\t' ? first_end + 1 : first_end;
        size_t second_end = field_end(text, second);
        if (query == 'p') print_parsed(text[first..first_end]);
        else if (query == 'c') print_order(text[first..first_end], text[second..second_end]);
        else if (query == 'm') print_match(text[first..first_end], text[second..second_end]);
        else return 5;
        at = second_end + 1;
    }
    return 0;
}

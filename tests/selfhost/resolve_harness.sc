/*
 * Runs src/pkg/resolve.sc itself on the registries in a file and prints what it
 * finds in each. src/pkg/semver.sc answers for the versions. A line has fields
 * after its letter, each with a '|' before it, and a line "." ends a case:
 *   r|NAME|REQ|REGISTRY|KIND      what the root needs; KIND "pure" forbids "filc-c"
 *   p|NAME|REGISTRY[|PIN]         a package, with the version a lockfile pins
 *   v|VERSION|FLAGS[|MIN]         its next version, in descending order; FLAGS has
 *                                 'y' if yanked, 'f' if "filc-c", else '-'
 *   d|NAME|REQ[|KIND]             what that version needs; only "normal", the
 *                                 default, counts
 * The answer names the packages in the order the solver asked for them, then
 * " > " and the versions chosen, or "!" and why there are none. This compiler is
 * version 50.0.0. The array of active requirements grows only as far as asked.
 *
 * With a second argument the solver gets an array one item short, "matches" or
 * "requirements", which must trap.
 */
#include "pkg/semver.sc"
#include "pkg/resolve.sc"

static constexpr size_t MAX_FILE = 65536;
static constexpr size_t MAX_PACKAGES = 300;
static constexpr size_t MAX_ENTRIES = 600;
static constexpr size_t MAX_VERSIONS = 80;
static constexpr size_t MAX_REQUIREMENTS = 600;
static constexpr size_t MAX_MATCHES = 8192;
static constexpr size_t MAX_CLAUSES = 32;

struct Idents {
    struct SvIdent items[SV_MAX_PRERELEASE];
};

/* The slots of `const uint8_t[_Slice] a[_Slice]` are const. Those of a slice of these are not. */
struct Text {
    const uint8_t[_Slice] text;
};

/* A line and the place after it. */
struct Line {
    uint8_t kind;
    size_t next;
    const uint8_t[_Slice] fields[4];
};

/* How much of each table is in use. */
struct Counts {
    size_t packages;
    size_t entries;
    size_t requirements;
    size_t matches;
};

static void print_bytes(const uint8_t[_Slice] text) {
    if (text.len > 0) (void)sc_write_stdout(&text[0], text.len);
}

/* ==== SemVer ==== */

static bool take_version(const uint8_t[_Slice] text, struct SvParsed *v, struct SvIdent[_Slice] idents) {
    if (sc_semver_core_parse(text, v) != SV_OK) return false;
    for (size_t i = 0; i < v->prerelease_count; ++i) {
        idents[i].text = text[v->prerelease[i].at..v->prerelease[i].at + v->prerelease[i].len];
    }
    return true;
}

static int version_order(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    struct SvParsed pa = {};
    struct SvParsed pb = {};
    struct Idents ia = {};
    struct Idents ib = {};
    if (!take_version(a, &pa, ia.items[..]) || !take_version(b, &pb, ib.items[..])) return 0;
    struct SvVersion va = { pa.major, pa.minor, pa.patch, ia.items[..pa.prerelease_count] };
    struct SvVersion vb = { pb.major, pb.minor, pb.patch, ib.items[..pb.prerelease_count] };
    return sc_semver_core_compare(&va, &vb);
}

static bool satisfies(const uint8_t[_Slice] requirement, const uint8_t[_Slice] version) {
    struct SvParsedClause parsed[MAX_CLAUSES] = {};
    size_t count = 0;
    struct SvSpan failed = {};
    if (sc_semver_core_parse_requirement(requirement, parsed[..], &count, &failed) != SV_OK) return false;
    struct SvParsed pv = {};
    struct Idents iv = {};
    if (!take_version(version, &pv, iv.items[..])) return false;
    struct SvVersion v = { pv.major, pv.minor, pv.patch, iv.items[..pv.prerelease_count] };
    struct Idents pools[MAX_CLAUSES] = {};
    struct SvClause clauses[MAX_CLAUSES] = {};
    for (size_t i = 0; i < count; ++i) {
        const struct SvParsed *p = &parsed[i].version;
        for (size_t k = 0; k < p->prerelease_count; ++k) {
            pools[i].items[k].text = requirement[p->prerelease[k].at..p->prerelease[k].at + p->prerelease[k].len];
        }
    }
    for (size_t i = 0; i < count; ++i) {
        const struct SvParsed *p = &parsed[i].version;
        clauses[i] = (struct SvClause){
            .op = parsed[i].op,
            .parts = parsed[i].parts,
            .version = { p->major, p->minor, p->patch, pools[i].items[..p->prerelease_count] },
        };
    }
    return sc_semver_core_matches(clauses[..count], &v);
}

/* ==== The registries ==== */

static struct Line read_line(const uint8_t[_Slice] file, size_t at) {
    struct Line line = { .kind = file[at] };
    size_t p = at + 1;
    size_t field = 0;
    while (file[p] == '|') {
        size_t first = p + 1;
        p = first;
        while (file[p] != '|' && file[p] != '\n') ++p;
        line.fields[field] = file[first..p];
        ++field;
    }
    line.next = p + 1;
    return line;
}

static bool has(const uint8_t[_Slice] flags, uint8_t flag) {
    for (size_t i = 0; i < flags.len; ++i) {
        if (flags[i] == flag) return true;
    }
    return false;
}

static size_t registry_of(const uint8_t[_Slice] digit) {
    return (size_t)(digit[0] - '0');
}

static bool too_new(const uint8_t[_Slice] min) {
    return min.len > 0 && version_order(min, "50.0.0") > 0;
}

/* Ranks the entries that need a newer compiler: each counts those that need less. */
static void rank_compilers(const struct Text[_Slice] mins, struct RsEntry[_Slice] entries) {
    for (size_t i = 0; i < entries.len; ++i) {
        if (!too_new(mins[i].text)) continue;
        size_t rank = 1;
        for (size_t k = 0; k < entries.len; ++k) {
            if (too_new(mins[k].text) && version_order(mins[k].text, mins[i].text) < 0) ++rank;
        }
        entries[i].compiler_rank = rank;
    }
}

/* Appends the package from its lines at file[at..], and what its versions need. */
static bool load(const uint8_t[_Slice] file, size_t start, const struct RsRequirement *wanted, struct RsPackage[_Slice] packages,
                 struct RsEntry[_Slice] entries, struct RsRequirement[_Slice] requirements,
                 struct Text[_Slice] texts, struct Counts *n) {
    size_t at = start;
    while (file[at] != '.') {
        struct Line line = read_line(file, at);
        at = line.next;
        if (line.kind != 'p' || compare(line.fields[0], wanted->name) != 0) continue;
        if (registry_of(line.fields[1]) != wanted->registry) continue;
        struct RsPackage p = { .name = line.fields[0], .registry = registry_of(line.fields[1]), .first_entry = n->entries };
        p.is_pinned = line.fields[2].len > 0;
        p.pin = line.fields[2];
        struct Text mins[MAX_VERSIONS] = {};
        while (file[at] == 'v' || file[at] == 'd') {
            line = read_line(file, at);
            at = line.next;
            if (line.kind == 'v') {
                mins[p.entry_count].text = line.fields[2];
                entries[n->entries] = (struct RsEntry){
                    .version = line.fields[0],
                    .yanked = has(line.fields[1], 'y'),
                    .filc_c = has(line.fields[1], 'f'),
                    .first_requirement = n->requirements,
                };
                ++n->entries;
                ++p.entry_count;
            } else {
                struct RsEntry *e = &entries[n->entries - 1];
                requirements[n->requirements] = (struct RsRequirement){
                    .name = line.fields[0],
                    .registry = p.registry,
                    .ignored = line.fields[2].len > 0 && compare(line.fields[2], "normal") != 0,
                    .needs_pure = !e->filc_c,
                };
                texts[n->requirements].text = line.fields[1];
                ++n->requirements;
                ++e->requirement_count;
            }
        }
        rank_compilers(mins[..p.entry_count], entries[p.first_entry..n->entries]);
        packages[n->packages] = p;
        ++n->packages;
        return true;
    }
    return false;
}

/* ==== Answers ==== */

static void print_requirement(const uint8_t[_Slice] text) {
    sc_print(" '");
    print_bytes(text);
    sc_print("'");
}

static void print_blame(const struct RsBlame *b, const struct RsTables *t, const struct Text[_Slice] texts) {
    switch (b->reason) {
        case RS_NO_REASON: sc_print("!nothing"); return;
        case RS_REGISTRIES:
            sc_print("!registries ");
            print_bytes(t->requirements[b->first].name);
            sc_print(" ");
            sc_print_u64(t->requirements[b->first].registry);
            sc_print(" ");
            sc_print_u64(t->requirements[b->second].registry);
            return;
        case RS_CONFLICT: sc_print("!conflict "); break;
        case RS_BLOCKED: sc_print("!blocked "); break;
        case RS_NO_VERSION: sc_print("!none "); break;
    }
    const struct RsPackage *p = &t->packages[b->package];
    print_bytes(p->name);
    if (b->reason != RS_BLOCKED) {
        print_requirement(texts[b->first].text);
        if (b->reason == RS_CONFLICT) print_requirement(texts[b->second].text);
        return;
    }
    const uint8_t[_Slice] letters = " ytcb"; /* Yanked, tier, compiler, both. */
    for (size_t i = 0; i < letters.len; ++i) {
        if (b->blocked.kept[i] == 0) continue;
        sc_print(" ");
        print_bytes(letters[i..i + 1]);
        sc_print("=");
        print_bytes(t->entries[p->first_entry + b->blocked.kept[i] - 1].version);
    }
    if (b->pure > 0) print_requirement(texts[b->pure - 1].text);
}

/* Solves the registries at file[start..] and returns the place after them. */
static size_t solve(const uint8_t[_Slice] file, size_t start, bool short_matches, bool short_requirements) {
    struct RsPackage packages[MAX_PACKAGES] = {};
    struct RsEntry entries[MAX_ENTRIES] = {};
    struct RsRequirement requirements[MAX_REQUIREMENTS] = {};
    struct Text texts[MAX_REQUIREMENTS] = {};
    bool matches[MAX_MATCHES] = {};
    size_t active[MAX_REQUIREMENTS] = {};
    size_t room = 0;
    struct Counts n = {};
    size_t at = start;
    while (file[at] == 'r') {
        struct Line line = read_line(file, at);
        at = line.next;
        requirements[n.requirements] = (struct RsRequirement){
            .name = line.fields[0],
            .registry = registry_of(line.fields[2]),
            .needs_pure = compare(line.fields[3], "pure") == 0,
        };
        texts[n.requirements].text = line.fields[1];
        ++n.requirements;
    }

    struct RsSearch s = {};
    for (;;) {
        struct RsTables t = {
            .packages = packages[..n.packages],
            .entries = entries[..n.entries],
            .requirements = requirements[..n.requirements - (short_requirements && n.packages > 0 ? 1 : 0)],
            .matches = matches[..n.matches - (short_matches && n.matches > 0 ? 1 : 0)],
            .active = active[..room],
        };
        enum RsStatus status = sc_resolve_core_run(&s, &t);
        const struct RsRequirement wanted = t.requirements[s.requirement];
        if (status == RS_GROW) {
            if (s.room <= room) sc_print("bad room ");
            room = s.room;
            continue;
        }
        if (status == RS_LOAD) {
            print_bytes(wanted.name);
            sc_print(" ");
            if (load(file, at, &wanted, packages[..], entries[..], requirements[..], texts[..], &n)) continue;
            sc_print("> !missing");
            break;
        }
        if (status == RS_MATCH) {
            struct SvParsedClause clauses[MAX_CLAUSES] = {};
            size_t count = 0;
            struct SvSpan failed = {};
            if (sc_semver_core_parse_requirement(texts[s.requirement].text, clauses[..], &count, &failed) != SV_OK) {
                sc_print("> !malformed");
                break;
            }
            const struct RsPackage p = packages[s.package];
            requirements[s.requirement].first_match = n.matches;
            requirements[s.requirement].has_matches = true;
            for (size_t e = 0; e < p.entry_count; ++e) {
                matches[n.matches] = satisfies(texts[s.requirement].text, entries[p.first_entry + e].version);
                ++n.matches;
            }
            continue;
        }
        sc_print(">");
        if (status == RS_SOLVED) {
            for (size_t i = 0; i < s.depth; ++i) {
                const struct RsPackage *p = &packages[s.chosen[i].package];
                sc_print(" ");
                print_bytes(p->name);
                sc_print("=");
                print_bytes(entries[p->first_entry + s.chosen[i].entry].version);
            }
        } else {
            sc_print(" ");
            if (status == RS_UNSATISFIABLE) {
                print_blame(&s.blame, &t, texts[..]);
            } else {
                sc_print(status == RS_TOO_MANY_PACKAGES ? "!packages" : "!backtracks");
            }
        }
        break;
    }
    sc_print("\n");
    while (file[at] != '.') at = read_line(file, at).next;
    return at + 2;
}

int main(int argc, char *argv[]) {
    if (argc < 2) return 2;
    int fd = sc_open_read(argv[1]);
    if (fd < 0) return 3;
    uint8_t buffer[MAX_FILE] = {};
    int64_t got = sc_read_fd(fd, &buffer[0], sizeof(buffer));
    if (sc_close_fd(fd) != 0 || got <= 0 || (size_t)got >= sizeof(buffer)) return 4;
    const uint8_t[_Slice] file = buffer[..(size_t)got];
    bool short_matches = argc > 2 && sc_str_eq(argv[2], "matches");
    bool short_requirements = argc > 2 && sc_str_eq(argv[2], "requirements");
    size_t at = 0;
    while (at < file.len) at = solve(file, at, short_matches, short_requirements);
    return 0;
}

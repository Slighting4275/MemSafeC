/*
 * The dependency solver in Safe C23: a backtracking search for one version of
 * every package that the requirements reach, the rules that make a version
 * unusable, and why a search failed. The bootstrap emits this unit with
 * `emit-c --lib`; resolve.c adapts it to the C API in resolve.h.
 *
 * Nothing here allocates, reads the index or knows SemVer. The search stops where
 * it needs an answer, a package, the versions a requirement matches or a longer
 * array, and goes on when it is called again.
 */

#include <stddef.h>
#include <stdint.h>

enum RsLimit : uint32_t {
    RS_MAX_COMPARED = 64, /* Requirements on one package that an error considers. */
    RS_MAX_PACKAGES = 256,
    RS_MAX_BACKTRACKS = 4096,
};

enum RsStatus : uint8_t {
    /* Answer, then call again. */
    RS_LOAD = 0, /* Append the package that `requirement` names, with its entries and requirements. */
    RS_MATCH,    /* Give `requirement` its row of matches with the entries of `package`. */
    RS_GROW,     /* Make `active` at least `room` long, keeping what it holds. */
    /* The search is over. */
    RS_SOLVED,        /* chosen[..depth] is the solution. */
    RS_UNSATISFIABLE, /* `blame` says why, if it has a reason. */
    RS_TOO_MANY_PACKAGES,
    RS_TOO_MANY_BACKTRACKS,
};

/* Why no requirement can select a version. */
enum RsBlock : uint8_t {
    RS_USABLE = 0,
    RS_YANKED,
    RS_TIER,     /* It is "filc-c" and a "pure" package needs it. */
    RS_COMPILER, /* It needs a newer compiler. */
    RS_TIER_AND_COMPILER,
};

enum RsReason : uint8_t {
    RS_NO_REASON = 0,
    RS_REGISTRIES, /* `first` and `second` want the name from different registries. `package` means nothing. */
    RS_CONFLICT,   /* No version matches both `first` and `second`. */
    RS_BLOCKED,    /* `kept` has the versions that match but are blocked. */
    RS_NO_VERSION, /* No version matches `first` and the others. */
};

/* A version of a package. */
struct RsEntry {
    const uint8_t[_Slice] version;
    bool yanked;
    bool filc_c;
    size_t compiler_rank; /* 0 if this compiler will do, else larger for a newer min_compiler. */
    size_t first_requirement;
    size_t requirement_count;
};

/* A package of a registry. Its entries come in descending order of precedence. */
struct RsPackage {
    const uint8_t[_Slice] name;
    const uint8_t[_Slice] pin; /* The one version that may be used, if is_pinned. */
    bool is_pinned;
    size_t registry;
    size_t first_entry;
    size_t entry_count;
};

/* What a version, or a package on disk, wants of the package `name`. */
struct RsRequirement {
    const uint8_t[_Slice] name;
    size_t registry;
    bool ignored;      /* It is not a normal dependency. */
    bool needs_pure;   /* A "pure" package is behind it. */
    bool has_matches;
    size_t first_match; /* The row in `matches`, one for each entry of the package. */
};

/* The caller's arrays. At the first call `requirements` holds those of the packages
 * on disk, and nothing else does. Later calls may pass longer arrays with the same
 * start. */
struct RsTables {
    const struct RsPackage[_Slice] packages;
    const struct RsEntry[_Slice] entries;
    const struct RsRequirement[_Slice] requirements;
    const bool[_Slice] matches;
    size_t[_Slice] active; /* The requirements in force, for the search alone. */
};

/* An entry the search has settled on for now. `entry` counts from the package's first. */
struct RsChoice {
    size_t package;
    size_t entry;
    size_t active_before;
};

/* The most telling entry blocked in each way, plus 1, or 0. Indexed by enum RsBlock. */
struct RsBlocked {
    size_t kept[5];
};

/* Why the first package that failed did, or the first that two registries were asked for. */
struct RsBlame {
    enum RsReason reason;
    size_t package;
    size_t first;
    size_t second;
    size_t pure; /* The first requirement that needs a pure version, plus 1, or 0. */
    struct RsBlocked blocked;
};

enum RsPhase : uint8_t {
    RS_START = 0,
    RS_CHECK,  /* New requirements are in force. */
    RS_CHOOSE, /* Try the entries of `package` from `entry` on. */
    RS_RETREAT,
};

/* The search. Starts as {}. */
struct RsSearch {
    enum RsPhase phase;
    bool tried; /* Some entry of `package` was usable. */
    size_t package;
    size_t entry;
    size_t requirement;
    size_t room;
    size_t active_count;
    size_t matched; /* active[..matched] have their rows if their package is there. */
    size_t backtracks;
    size_t depth;
    struct RsChoice chosen[RS_MAX_PACKAGES];
    struct RsBlame blame;
};

/* The order of two strings by their bytes, as strcmp has it. */
static int compare(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    size_t n = a.len < b.len ? a.len : b.len;
    for (size_t i = 0; i < n; ++i) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    if (a.len == b.len) return 0;
    return a.len < b.len ? -1 : 1;
}

/* ==== Entries that cannot be used ==== */

enum RsBlock sc_resolve_core_block(bool yanked, bool filc_c, bool too_new, bool needs_pure, bool allow_yanked) {
    if (yanked && !allow_yanked) return RS_YANKED;
    bool tier = needs_pure && filc_c;
    if (tier) return too_new ? RS_TIER_AND_COMPILER : RS_TIER;
    return too_new ? RS_COMPILER : RS_USABLE;
}

/* Whether an entry tells more about a block than the one kept so far, given the
 * order of its version and of its min_compiler against that one's. The highest
 * version does, but where the compiler is all that is wrong, the smallest upgrade. */
bool sc_resolve_core_tells_more(enum RsBlock block, int version_order, int compiler_order) {
    if (block == RS_COMPILER && compiler_order != 0) return compiler_order < 0;
    return version_order > 0;
}

static enum RsBlock block_of(const struct RsPackage *p, const struct RsEntry *e, bool needs_pure) {
    bool pinned = p->is_pinned && compare(e->version, p->pin) == 0;
    return sc_resolve_core_block(e->yanked, e->filc_c, e->compiler_rank > 0, needs_pure, pinned);
}

/* ==== The requirements in force ==== */

static bool is_about(const struct RsTables *t, size_t requirement, const uint8_t[_Slice] name) {
    return compare(t->requirements[requirement].name, name) == 0;
}

static bool accepts(const struct RsTables *t, size_t requirement, size_t entry) {
    return t->matches[t->requirements[requirement].first_match + entry];
}

/* The first requirement that needs a pure version of the package, plus 1, or 0. */
static size_t pure_requirement(const struct RsSearch *s, const struct RsTables *t, const uint8_t[_Slice] name) {
    for (size_t i = 0; i < s->active_count; ++i) {
        size_t r = t->active[i];
        if (t->requirements[r].needs_pure && is_about(t, r, name)) return r + 1;
    }
    return 0;
}

static bool is_usable(const struct RsSearch *s, const struct RsTables *t, const struct RsPackage *p, size_t entry,
                      bool needs_pure) {
    if (block_of(p, &t->entries[p->first_entry + entry], needs_pure) != RS_USABLE) return false;
    for (size_t i = 0; i < s->active_count; ++i) {
        size_t r = t->active[i];
        if (is_about(t, r, p->name) && !accepts(t, r, entry)) return false;
    }
    return true;
}

/* The package with this name in the registry, or packages.len. Another registry may
 * have one of the same name, which is not the same package. */
static size_t find_package(const struct RsTables *t, const struct RsRequirement *wanted) {
    size_t n = 0;
    while (n < t->packages.len &&
           (t->packages[n].registry != wanted->registry || compare(t->packages[n].name, wanted->name) != 0)) ++n;
    return n;
}

static bool is_chosen(const struct RsSearch *s, const struct RsTables *t, const uint8_t[_Slice] name) {
    for (size_t i = 0; i < s->depth; ++i) {
        if (compare(t->packages[s->chosen[i].package].name, name) == 0) return true;
    }
    return false;
}

/* ==== What to report ==== */

/* Finds two requirements that no entry matches both of. */
static bool find_conflict(const struct RsTables *t, const struct RsPackage *p, const size_t[_Slice] about,
                          struct RsBlame *out) {
    for (size_t a = 0; a < about.len; ++a) {
        for (size_t b = a + 1; b < about.len; ++b) {
            size_t e = 0;
            while (e < p->entry_count && !(accepts(t, about[a], e) && accepts(t, about[b], e))) ++e;
            if (e < p->entry_count) continue;
            out->reason = RS_CONFLICT;
            out->first = about[a];
            out->second = about[b];
            return true;
        }
    }
    return false;
}

/* Records why no entry of the package will do, unless something failed before. */
static void blame(struct RsSearch *s, const struct RsTables *t, size_t package) {
    if (s->blame.reason != RS_NO_REASON) return;
    const struct RsPackage *p = &t->packages[package];
    size_t found[RS_MAX_COMPARED] = {};
    size_t count = 0;
    for (size_t i = 0; i < s->active_count && count < RS_MAX_COMPARED; ++i) {
        size_t r = t->active[i];
        if (!is_about(t, r, p->name)) continue;
        found[count] = r;
        ++count;
    }
    const size_t[_Slice] about = found[..count];
    struct RsBlame b = { .package = package, .pure = pure_requirement(s, t, p->name) };
    if (find_conflict(t, p, about, &b)) {
        s->blame = b;
        return;
    }
    b.reason = RS_NO_VERSION;
    b.first = about[0];
    for (size_t e = 0; e < p->entry_count; ++e) {
        const struct RsEntry *entry = &t->entries[p->first_entry + e];
        if (p->is_pinned && compare(entry->version, p->pin) != 0) continue;
        size_t k = 0;
        while (k < about.len && accepts(t, about[k], e)) ++k;
        if (k < about.len) continue;
        enum RsBlock block = block_of(p, entry, b.pure != 0);
        if (block == RS_USABLE) return; /* The search will still try it, so nothing is blocked yet. */
        b.reason = RS_BLOCKED;
        size_t kept = b.blocked.kept[(size_t)block];
        bool more = kept == 0;
        if (!more) {
            size_t rank = t->entries[p->first_entry + kept - 1].compiler_rank;
            int order = entry->compiler_rank == rank ? 0 : entry->compiler_rank < rank ? -1 : 1;
            more = sc_resolve_core_tells_more(block, 0, order); /* No later entry has a higher version. */
        }
        if (more) b.blocked.kept[(size_t)block] = e + 1;
    }
    s->blame = b;
}

/* ==== The search ==== */

/* Finds a requirement in force whose package is there but whose row is not. */
static bool lacks_matches(struct RsSearch *s, const struct RsTables *t) {
    while (s->matched < s->active_count) {
        size_t r = t->active[s->matched];
        if (!t->requirements[r].has_matches) {
            size_t package = find_package(t, &t->requirements[r]);
            if (package < t->packages.len) {
                s->requirement = r;
                s->package = package;
                return true;
            }
        }
        ++s->matched;
    }
    return false;
}

/* Whether the requirements want every name from one registry. Those from before the
 * last choice do. A copy from another registry never stands in, so the choice has to
 * go. This is the reason to report even if something else failed before. */
static bool registries_agree(struct RsSearch *s, const struct RsTables *t) {
    size_t before = s->depth == 0 ? 0 : s->chosen[s->depth - 1].active_before;
    for (size_t i = before; i < s->active_count; ++i) {
        size_t second = t->active[i];
        const struct RsRequirement *wanted = &t->requirements[second];
        for (size_t k = 0; k < i; ++k) {
            size_t first = t->active[k];
            if (t->requirements[first].registry == wanted->registry || !is_about(t, first, wanted->name)) continue;
            if (s->blame.reason != RS_REGISTRIES) {
                s->blame = (struct RsBlame){ .reason = RS_REGISTRIES, .first = first, .second = second };
            }
            return false;
        }
    }
    return true;
}

/* Whether the new requirements leave every choice usable. */
static bool choices_hold(struct RsSearch *s, const struct RsTables *t) {
    for (size_t i = 0; i < s->depth; ++i) {
        size_t package = s->chosen[i].package;
        const struct RsPackage *p = &t->packages[package];
        bool needs_pure = pure_requirement(s, t, p->name) != 0;
        if (!is_usable(s, t, p, s->chosen[i].entry, needs_pure)) {
            blame(s, t, package);
            return false;
        }
    }
    return true;
}

/* Picks the package without a choice whose name is the smallest, by its first
 * requirement. */
static bool pick_requirement(struct RsSearch *s, const struct RsTables *t) {
    bool found = false;
    for (size_t i = 0; i < s->active_count; ++i) {
        size_t r = t->active[i];
        const uint8_t[_Slice] name = t->requirements[r].name;
        if (is_chosen(s, t, name)) continue;
        if (!found || compare(name, t->requirements[s->requirement].name) < 0) {
            s->requirement = r;
            found = true;
        }
    }
    return found;
}

/* Finds the picked package, or asks for it. It may be left from a choice since undone. */
static enum RsStatus open_package(struct RsSearch *s, const struct RsTables *t) {
    s->package = find_package(t, &t->requirements[s->requirement]);
    if (s->package < t->packages.len) return RS_SOLVED;
    if (t->packages.len >= RS_MAX_PACKAGES) return RS_TOO_MANY_PACKAGES;
    s->matched = 0;
    return RS_LOAD;
}

/* Moves to the next entry of the package that can be used. A pin leaves only the
 * first with that version. */
static bool next_entry(struct RsSearch *s, const struct RsTables *t) {
    const struct RsPackage *p = &t->packages[s->package];
    bool needs_pure = pure_requirement(s, t, p->name) != 0;
    while (s->entry < p->entry_count) {
        if (p->is_pinned) {
            if (compare(t->entries[p->first_entry + s->entry].version, p->pin) != 0) {
                ++s->entry;
                continue;
            }
            if (!s->tried && is_usable(s, t, p, s->entry, needs_pure)) return true;
            s->entry = p->entry_count;
            return false;
        }
        if (is_usable(s, t, p, s->entry, needs_pure)) return true;
        ++s->entry;
    }
    return false;
}

/* Settles on the entry and puts its requirements in force. */
static void choose(struct RsSearch *s, const struct RsTables *t) {
    const struct RsEntry *e = &t->entries[t->packages[s->package].first_entry + s->entry];
    s->chosen[s->depth] = (struct RsChoice){ .package = s->package, .entry = s->entry, .active_before = s->active_count };
    ++s->depth;
    for (size_t i = 0; i < e->requirement_count; ++i) {
        size_t r = e->first_requirement + i;
        if (t->requirements[r].ignored) continue;
        t->active[s->active_count] = r;
        ++s->active_count;
    }
}

/* Undoes the last choice, to go on after its entry. */
static void undo(struct RsSearch *s) {
    --s->depth;
    struct RsChoice last = s->chosen[s->depth];
    ++s->backtracks;
    s->active_count = last.active_before;
    if (s->matched > s->active_count) s->matched = s->active_count;
    s->package = last.package;
    s->entry = last.entry + 1;
    s->tried = true;
}

/* Searches until it needs something or is done. After a status that asks, call
 * again with the same search. */
enum RsStatus sc_resolve_core_run(struct RsSearch *s, const struct RsTables *t) {
    for (;;) {
        switch (s->phase) {
            case RS_START:
                s->room = t->requirements.len;
                if (t->active.len < s->room) return RS_GROW;
                for (size_t i = 0; i < s->room; ++i) t->active[i] = i;
                s->active_count = s->room;
                s->phase = RS_CHECK;
                break;
            case RS_CHECK:
                if (lacks_matches(s, t)) return RS_MATCH;
                if (!registries_agree(s, t) || !choices_hold(s, t)) {
                    s->phase = RS_RETREAT;
                    break;
                }
                if (!pick_requirement(s, t)) return RS_SOLVED;
                enum RsStatus status = open_package(s, t);
                if (status != RS_SOLVED) return status;
                s->entry = 0;
                s->tried = false;
                s->phase = RS_CHOOSE;
                break;
            case RS_CHOOSE:
                if (!next_entry(s, t)) {
                    if (!s->tried) blame(s, t, s->package);
                    s->phase = RS_RETREAT;
                    break;
                }
                if (s->backtracks >= RS_MAX_BACKTRACKS) return RS_TOO_MANY_BACKTRACKS;
                s->room = s->active_count + t->entries[t->packages[s->package].first_entry + s->entry].requirement_count;
                if (t->active.len < s->room) return RS_GROW;
                choose(s, t);
                s->phase = RS_CHECK;
                break;
            case RS_RETREAT:
                if (s->depth == 0) return RS_UNSATISFIABLE;
                undo(s);
                s->phase = RS_CHOOSE;
                break;
        }
    }
}

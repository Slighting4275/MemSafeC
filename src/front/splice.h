#ifndef SC_FRONT_SPLICE_H
#define SC_FRONT_SPLICE_H

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* C joins a line that ends in `\` with the next one before it looks for tokens. Both lexers
 * read the joined text, and their tokens and errors have the place where the source has them. */

/* The length of the line splice at `at`, or 0 if there is none. */
static inline size_t sc_splice_len(const char *text, size_t len, size_t at) {
    if (text[at] != '\\') return 0;
    if (at + 1 < len && text[at + 1] == '\n') return 2;
    return at + 2 < len && text[at + 1] == '\r' && text[at + 2] == '\n' ? 3 : 0;
}

/* Copies a text without its line splices to `out`, which has room for all of it, and returns the
 * length. What a splice leaves behind does not make another one. */
static inline size_t sc_join_lines(char *out, const char *text, size_t len) {
    size_t used = 0;
    for (size_t at = 0; at < len;) {
        const size_t splice = sc_splice_len(text, len, at);
        if (splice == 0) out[used++] = text[at++];
        else at += splice;
    }
    return used;
}

/* From byte `at` of the joined text on, the source has this many bytes more before it. */
typedef struct ScJoin {
    size_t at;
    size_t removed;
} ScJoin;

typedef struct ScJoined {
    const char *text; /* With a NUL after it, as the source. It is the source if that has no splice. */
    size_t len;
    char *copy;
    ScJoin *joins;
    size_t count;
    size_t passed; /* The joins up to the start of the last place asked for. */
} ScJoined;

typedef struct ScPlace {
    size_t at;
    size_t len;
} ScPlace;

/* The source must have a NUL after it, and outlive the joined text. */
[[nodiscard]] static inline ScJoined sc_joined_open(const char *source, size_t len) {
    ScJoined joined = { .text = source, .len = len };
    size_t splices = 0;
    for (const char *p = source; (p = memchr(p, '\\', len - (size_t)(p - source))) != nullptr; ++p) {
        if (sc_splice_len(source, len, (size_t)(p - source)) != 0) ++splices;
    }
    if (splices == 0) return joined;

    joined.copy = malloc(len + 1);
    joined.joins = calloc(splices, sizeof *joined.joins);
    if (joined.copy == nullptr || joined.joins == nullptr) abort();
    joined.text = joined.copy;
    joined.len = 0;
    size_t removed = 0;
    for (size_t at = 0; at < len;) {
        const size_t splice = sc_splice_len(source, len, at);
        if (splice == 0) {
            joined.copy[joined.len++] = source[at++];
            continue;
        }
        at += splice;
        removed += splice;
        if (joined.count == 0 || joined.joins[joined.count - 1].at != joined.len) ++joined.count;
        joined.joins[joined.count - 1] = (ScJoin){ .at = joined.len, .removed = removed };
    }
    joined.copy[joined.len] = '\0';
    return joined;
}

static inline void sc_joined_close(ScJoined *joined) {
    free(joined->copy);
    free(joined->joins);
    *joined = (ScJoined){};
}

/* Where the source has a part of the joined text. A splice before the part or after it is not in it.
 * No part may start before the one asked for last. */
static inline ScPlace sc_joined_place(ScJoined *joined, size_t at, size_t len) {
    size_t n = joined->passed;
    while (n < joined->count && joined->joins[n].at <= at) ++n;
    joined->passed = n;
    const size_t start = at + (n == 0 ? 0 : joined->joins[n - 1].removed);
    if (len == 0) return (ScPlace){ .at = start };
    const size_t last = at + len - 1;
    while (n < joined->count && joined->joins[n].at <= last) ++n;
    return (ScPlace){ .at = start, .len = last + (n == 0 ? 0 : joined->joins[n - 1].removed) + 1 - start };
}

/* The first `\` with which a `//` comment takes in what may be code, or an empty place. A next line
 * that is blank or a `//` comment itself loses nothing. */
static inline ScPlace sc_joined_long_comment(ScJoined *joined, size_t at, size_t len) {
    const char *const text = joined->text;
    const size_t end = at + len;
    for (size_t n = joined->passed; n < joined->count && joined->joins[n].at < end; ++n) {
        const size_t line = joined->joins[n].at;
        if (line < at + 2) continue; /* The source has it before the comment or in the `//`. */
        size_t next = line;
        while (next < end && (text[next] == ' ' || (text[next] >= '\t' && text[next] <= '\r'))) ++next;
        if (next == end || (next + 1 < end && text[next] == '/' && text[next + 1] == '/')) continue;
        return (ScPlace){ .at = sc_joined_place(joined, line - 1, 1).at + 1, .len = 1 };
    }
    return (ScPlace){};
}

#endif /* SC_FRONT_SPLICE_H */

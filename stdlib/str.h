#ifndef SC_STDLIB_STR_H
#define SC_STDLIB_STR_H

#include <stddef.h>
#include <string.h>

typedef struct ScStrView {
    const char *ptr;
    size_t len;
} ScStrView;

static inline ScStrView sc_str_from_cstr(const char *s) {
    return (ScStrView){ .ptr = s, .len = strlen(s) };
}

static inline bool sc_str_eq(ScStrView a, ScStrView b) {
    return a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, a.len) == 0);
}

#endif /* SC_STDLIB_STR_H */

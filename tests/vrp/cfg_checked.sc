#include <stdint.h>
#include <stddef.h>

static void set_index(size_t *idx) {
    *idx = 1;
}

int checked_join(size_t i, bool narrow) {
    int a[4] = {};
    if (narrow && i >= 4) return 0;
    return a[i];
}

int checked_alias(const int[_Slice] s, size_t i) {
    if (i >= s.len) return 0;
    set_index(&i);
    return s[i];
}

int checked_narrowing(void) {
    int a[4] = {};
    uint32_t i = 2147483648u;
    if ((int)i < 4) return a[i];
    return 0;
}

int checked_goto(const int[_Slice] s, size_t i, bool skip) {
    if (skip) goto access;
    if (i >= s.len) return 0;
access:
    return s[i];
}

int checked_do_loop(const int[_Slice] s, size_t i) {
    do {
        return s[i];
    } while (i < s.len);
}

int checked_defer(const int[_Slice] s, size_t i) {
    if (i >= s.len) return 0;
    defer {
        (void)s[i];
    }
    i = s.len;
    return 1;
}

int checked_short_circuit(const int[_Slice] s, size_t i) {
    if (i < s.len && (i = s.len) != 0) return s[i];
    return 0;
}

int main(void) {
    int a[4] = { 1, 2, 3, 4 };
    const int[_Slice] s = a[0..1];
    return checked_alias(s, 0);
}

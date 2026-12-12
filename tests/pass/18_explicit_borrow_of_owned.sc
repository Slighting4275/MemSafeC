/* An _Owned value is lent with an explicit borrow, &*m: the borrow can
 * initialize a variable, be assigned, be passed and fill a field, and m
 * still owns the value, which is freed once when m goes out of scope. Shared
 * borrows may overlap; a mutable one is finished before m is used again. The
 * implicit forms (`int64_t *b = m;` and the rest) are SC0214, tests/fail/46
 * to 51. This fixture also exercises a checked borrow from an arena. */
#include <stddef.h>
#include <stdint.h>

struct R { const int64_t *b; };

static int64_t rd(const int64_t *b) { return *b; }
static void bump(int64_t *p) { *p += 1; }

static int64_t use(int64_t *_Owned m) {
    bump(&*m);
    int64_t *w = &*m;
    *w += 1;
    const int64_t *b = &*m;
    const int64_t *c = b;
    c = &*m;
    struct R r = { .b = &*m };
    return rd(&*m) + *b + *c + *r.b + *m;
}

int main(void) {
    arena A {
        int64_t *p = arena_alloc(A, int64_t);
        *p = 10;
        bump(p);
        int64_t *w = &*p;
        *w += 1;
        const int64_t *b = &*p;
        struct R r = { .b = b };
        return rd(b) + *r.b == 24 ? 0 : 1;
    }
}

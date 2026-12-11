/* An _Owned value is lent with an explicit borrow, &*m: the borrow can
 * initialize a variable, be assigned, be passed and fill a field, and m
 * still owns the value, which is freed once when m goes out of scope. Shared
 * borrows may overlap; a mutable one is finished before m is used again. The
 * implicit forms (`int64_t *b = m;` and the rest) are SC0214, tests/fail/46
 * to 51. Fil-C traps a double free or a use after free. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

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
    int64_t *_Owned _Nullable p = (int64_t *_Owned _Nullable)malloc(sizeof(int64_t));
    if (p == nullptr) return 1;
    *p = 10;
    return use(p) == 60 ? 0 : 1;
}

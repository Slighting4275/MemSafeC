// EXPECT: SC0505
/* A _Nullable value initialized a non-nullable field through a variable of
 * its own type: typeck left the same-type case to flowck, which checked only
 * dereferences of the variable itself, so `*s.m` read nullptr. */
#include <stdint.h>
#include <stddef.h>
struct M { int64_t *m; };
static int64_t *_Nullable maybe(int64_t *p, bool c) { return c ? p : nullptr; }
int main(int argc, char **argv) {
    (void)argv;
    int64_t x = 5;
    int64_t *_Nullable n = maybe(&x, argc > 5);
    struct M s = { .m = n };
    return (int)*s.m;
}

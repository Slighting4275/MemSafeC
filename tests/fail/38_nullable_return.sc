// EXPECT: SC0505
/* A function returning a non-nullable pointer returned a _Nullable value, and
 * its caller dereferenced nullptr. */
#include <stdint.h>
#include <stddef.h>
static int64_t *_Nullable maybe(int64_t *p, bool c) { return c ? p : nullptr; }
static int64_t *pass(int64_t *x, bool c) { return maybe(x, c); }
int main(int argc, char **argv) {
    (void)argv;
    int64_t x = 5;
    return (int)*pass(&x, argc > 5);
}

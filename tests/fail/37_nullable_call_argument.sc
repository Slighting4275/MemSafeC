// EXPECT: SC0505
/* A _Nullable call result passed straight to a non-nullable parameter; the
 * callee dereferenced nullptr. */
#include <stdint.h>
#include <stddef.h>
static int64_t *_Nullable maybe(int64_t *p, bool c) { return c ? p : nullptr; }
static int64_t rd(int64_t *p) { return *p; }
int main(int argc, char **argv) {
    (void)argv;
    int64_t x = 5;
    return (int)rd(maybe(&x, argc > 5));
}

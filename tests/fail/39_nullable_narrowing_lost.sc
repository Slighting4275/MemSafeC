// EXPECT: SC0505
/* Reassigning a narrowed _Nullable variable kept the narrowing: flowck did
 * not track a whole-variable write, so the new, possibly null value passed
 * as proven non-null. */
#include <stdint.h>
#include <stddef.h>
static int64_t *_Nullable maybe(int64_t *p, bool c) { return c ? p : nullptr; }
static int64_t rd(int64_t *p) { return *p; }
int main(int argc, char **argv) {
    (void)argv;
    int64_t x = 5;
    int64_t *_Nullable n = &x;
    if (n != nullptr) {
        n = maybe(&x, argc > 5);
        return (int)rd(n);
    }
    return 0;
}

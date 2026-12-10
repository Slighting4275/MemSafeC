/* A _Nullable value proven non-null by a test or an early return may go
 * into every non-nullable slot: a variable, a field, an array element, a
 * call argument and a return value. A _Nullable slot takes it untested. */
#include <stddef.h>
#include <stdint.h>

struct M { int64_t *m; };
struct MN { int64_t *_Nullable m; };

int64_t *_Nullable maybe(int64_t *p, bool c) { return c ? p : nullptr; }
int64_t rd(int64_t *p) { return *p; }

int64_t *first_or(int64_t *fallback, int64_t *p, bool c) {
    int64_t *_Nullable n = maybe(p, c);
    if (n == nullptr) return fallback;
    return n;
}

int main(int argc, char **argv) {
    (void)argv;
    int64_t x = 5;
    int64_t y = 7;
    int64_t total = 0;
    int64_t *_Nullable n = maybe(&x, argc > 0);
    if (n != nullptr) {
        int64_t *m = n;
        struct M s = { .m = n };
        int64_t *arr[1] = { n };
        total += rd(n) + *m + *s.m + *arr[0];
    }
    struct MN k = { .m = maybe(&y, argc > 100) };
    if (k.m == nullptr) total += 1;
    total += rd(first_or(&y, &x, argc > 100));
    sc_print_i64(total);
    sc_print("\n");
    return total == 28 ? 0 : 1;
}

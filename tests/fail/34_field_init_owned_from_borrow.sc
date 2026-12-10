// EXPECT: SC0214
/* A borrow of a local became an _Owned field, so the struct's drop freed a
 * stack address. */
#include <stdint.h>
#include <stddef.h>
struct Q { int64_t *_Owned p; int64_t k; };
int main(void) {
    int64_t x = 1;
    struct Q q = { .p = &x, .k = 0 };
    return (int)q.k;
}

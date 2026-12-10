// EXPECT: SC0505
/* A mutable borrow of a narrowed _Nullable variable let the callee store
 * nullptr in it, and the narrowing survived the call. */
#include <stdint.h>
#include <stddef.h>
static void set_null(int64_t *_Nullable *pp) { *pp = nullptr; }
static int64_t rd(int64_t *p) { return *p; }
int main(void) {
    int64_t x = 5;
    int64_t *_Nullable n = &x;
    if (n != nullptr) {
        set_null(&n);
        return (int)rd(n);
    }
    return 0;
}

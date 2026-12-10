// EXPECT: SC0214
/* A brace initializer that omitted a non-nullable pointer field left it
 * nullptr, here inside a nested struct, and safe code dereferenced it. */
#include <stdint.h>
#include <stddef.h>
struct R { const int64_t *b; int64_t k; };
struct N { struct R r; int64_t z; };
int main(void) {
    struct N n = { .r = { .k = 2 }, .z = 1 };
    return (int)*n.r.b;
}

// EXPECT: SC0214
/* A global with no initializer starts zero-filled, so its non-nullable
 * pointer field held nullptr and safe code dereferenced it. */
#include <stdint.h>
#include <stddef.h>
struct R { const int64_t *b; int64_t k; };
const struct R gr;
int main(void) {
    return (int)*gr.b;
}

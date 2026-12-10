// EXPECT: SC0214
/* An initializer item for a pointer field took an integer outside __unsafe,
 * so safe code dereferenced address argc + 4095. A compound literal took the
 * same path. */
#include <stdint.h>
#include <stddef.h>
struct R { const int64_t *b; int64_t k; };
int main(int argc, char **argv) {
    (void)argv;
    struct R r = { .b = argc + 4095 };
    struct R s = (struct R){ .b = 4096, .k = 1 };
    return (int)(*r.b + *s.b);
}

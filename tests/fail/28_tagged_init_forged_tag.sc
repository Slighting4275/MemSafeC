// EXPECT: SC0504
/* Before this was rejected, the initializer set the tag of the owned-pointer
 * variant while writing the integer one, and the drop glue freed 0x1000:
 * a Fil-C safety trap, a segfault under cc. */
#include <stdint.h>
#include <stddef.h>
enum Kind : uint8_t { K_NUM = 0, K_PTR = 1 };
[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_PTR)]] int64_t *_Owned _Nullable p; }; };
int main(int argc, char **argv) {
    (void)argv;
    { struct Val v = { .tag = K_PTR, .n = argc + 4095 }; (void)v.tag; }
    return 0;
}

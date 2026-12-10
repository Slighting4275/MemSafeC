// EXPECT: SC0502
/* A pointer to the tag would write it past the direct-write check: the tag
 * then selected the pointer variant over an integer, read as a pointer. */
#include <stdint.h>
#include <stddef.h>
enum Kind : uint8_t { K_NUM = 0, K_PTR = 1 };
[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_PTR)]] int64_t *_Nullable p; }; };
int main(int argc, char **argv) {
    (void)argv;
    struct Val v = { .tag = K_NUM, .n = argc + 4095 };
    enum Kind *t = &v.tag;
    *t = K_PTR;
    if (v.tag == K_PTR) { if (v.p != nullptr) { sc_print_i64(*v.p); } }
    return 0;
}

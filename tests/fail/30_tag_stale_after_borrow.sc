// EXPECT: SC0504
/* A tag test does not survive handing out `&v`: flip() replaced the whole
 * value, and the old test let main read the integer back as a pointer. */
#include <stdint.h>
#include <stddef.h>
enum Kind : uint8_t { K_NUM = 0, K_PTR = 1 };
[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_PTR)]] int64_t *_Nullable p; }; };
static void flip(struct Val *q, int64_t n) { struct Val w = { .tag = K_NUM, .n = n }; *q = w; }
int main(int argc, char **argv) {
    (void)argv;
    struct Val v = { .tag = K_PTR, .p = nullptr };
    if (v.tag == K_PTR) {
        flip(&v, argc + 4095);
        if (v.p != nullptr) { sc_print_i64(*v.p); }
    }
    return 0;
}

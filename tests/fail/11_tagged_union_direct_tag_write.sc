// EXPECT: SC0502
#include <stdint.h>

enum Kind : uint8_t {
    K_INT = 0,
    K_FLOAT = 1,
};

[[sc::tagged_by(tag)]]
struct Val {
    enum Kind tag;
    union {
        [[sc::when(K_INT)]] int i;
        [[sc::when(K_FLOAT)]] float f;
    };
};

int main(void) {
    struct Val v = { .tag = K_INT, .i = 7 };
    v.tag = K_FLOAT;
    return 0;
}

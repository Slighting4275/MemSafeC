// EXPECT: SC0503
#include <stddef.h>

struct Buf {
    [[sc::counted_by(len)]] const int *ptr;
    size_t len;
};

int main(void) {
    int x = 1;
    struct Buf b = { .ptr = &x, .len = 1 };
    b.len = 99;
    return 0;
}

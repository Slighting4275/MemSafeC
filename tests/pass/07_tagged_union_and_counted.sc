#include <stdint.h>
#include <stddef.h>

enum ValKind : uint8_t {
    VAL_INT = 0,
    VAL_DOUBLE = 1,
};

[[sc::tagged_by(tag)]]
struct Value {
    enum ValKind tag;
    union {
        [[sc::when(VAL_INT)]] int i;
        [[sc::when(VAL_DOUBLE)]] double d;
    };
};

struct CountedBuf {
    [[sc::counted_by(len)]] const int *ptr;
    size_t len;
};

int main(void) {
    struct Value v = { .tag = VAL_INT, .i = 123 };
    int out = 0;
    switch (v.tag) {
        case VAL_INT:
            out = v.i;
            break;
        case VAL_DOUBLE:
            out = 0;
            break;
    }

    /* Atomic whole-value variant switch (Q12) */
    v = (struct Value){ .tag = VAL_DOUBLE, .d = 4.5 };
    int ok_d = 0;
    if (v.tag == VAL_DOUBLE) {
        if (v.d > 4.0) {
            ok_d = 1;
        }
    }

    int x = 5;
    struct CountedBuf cb = { .ptr = &x, .len = 1 };
    if (out == 123 && ok_d == 1 && cb.len == 1) {
        return 0;
    }
    return 1;
}

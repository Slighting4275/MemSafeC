#include <stdint.h>

struct Payload {
    uint8_t bytes[65536];
};

struct Result {
    int value;
    int64_t padding[3];
};

static struct Result by_return(void) {
    arena A {
        struct Payload *p = arena_alloc(A, struct Payload);
        p->bytes[0] = 42;
        return (struct Result){ .value = p->bytes[0] };
    }
    return (struct Result){};
}

static int by_goto(void) {
    int value = 0;
    arena Outer {
        int *keep = arena_alloc(Outer, int);
        *keep = 2;
        arena Inner {
            struct Payload *p = arena_alloc(Inner, struct Payload);
            p->bytes[0] = 40;
            defer { value = (int)p->bytes[0]; }
            goto resume;
        }
        resume: value += *keep;
        goto done;
    }
    done: return value;
}

static int by_break(void) {
    int value = 0;
    do {
        arena A {
            struct Payload *p = arena_alloc(A, struct Payload);
            p->bytes[0] = 42;
            value = (int)p->bytes[0];
            break;
        }
    } while (false);
    return value;
}

int main(void) {
    for (uint32_t i = 0; i < 1024; ++i) {
        struct Result result = by_return();
        if (result.value != 42 || by_goto() != 42 || by_break() != 42) return 1;
        arena A {
            struct Payload *p = arena_alloc(A, struct Payload);
            p->bytes[0] = 42;
            if (p->bytes[0] == 42) continue;
        }
        return 2;
    }
    return 0;
}

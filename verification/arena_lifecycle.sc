#include <stdint.h>

struct Payload { uint64_t words[8200]; };

int main(void) {
    arena A {
        uint8_t *first = arena_alloc(A, uint8_t);
        *first = 3;
        struct Payload *second = arena_alloc(A, struct Payload);
        second->words[8199u] = 7;
        struct Payload *third = arena_alloc(A, struct Payload);
        third->words[0u] = 11;
        if (*first != 3 || second->words[8199u] != 7 || third->words[0u] != 11) return 1;
        arena reset A;
        struct Payload *fresh = arena_alloc(A, struct Payload);
        if (fresh->words[0u] != 0 || fresh->words[8199u] != 0) return 2;
        arena B {
            uint64_t *nested = arena_alloc(B, uint64_t);
            *nested = 13;
            fresh->words[1u] = *nested;
            arena free B;
        }
        if (fresh->words[1u] != 13) return 3;
        arena free A;
    }
    return 0;
}

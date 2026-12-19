#include <stdint.h>
struct First { uint8_t data[70000]; };
struct Second { uint8_t data[90000]; };
int drain(int early) {
    arena outer {
        int *v = arena_alloc(outer, int);
        *v = 9;
        arena inner {
            struct First *a = arena_alloc(inner, struct First);
            a->data[69999u] = 4;
            struct Second *b = arena_alloc(inner, struct Second);
            b->data[89999u] = 5;
            if (a->data[69999u] + b->data[89999u] != *v) return 1;
            sc_write_stdout("D", 1u);
            if (early) return 0;
            arena reset inner;
            sc_write_stdout("R", 1u);
            int *fresh = arena_alloc(inner, int);
            if (*fresh != 0) return 2;
        }
        if (*v != 9) return 3;
        sc_write_stdout("O", 1u);
    }
    return 0;
}
int main(int argc, char **argv) {
    if (argc == 2) return drain(1);
    if (drain(0)) return 4;
    sc_write_stdout("N", 1u);
    if (drain(1)) return 5;
    sc_write_stdout("E", 1u);
    return 0;
}

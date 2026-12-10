/* A struct with a handle destructor ([[sc::drop_ptr]]) is released only
 * through an owned pointer to it; held by value it needs no drop, so an array
 * of such values is accepted (ADR 0001, decision 9). */
#include <stdint.h>

[[sc::drop_ptr(res_close)]] struct Res { int64_t id; };
void res_close(struct Res *r) { (void)r; }

struct Table { struct Res slots[2]; };

int main(int argc, char **argv) {
    (void)argv;
    struct Table t = { .slots = { { .id = 1 }, { .id = argc } } };
    struct Res local[2] = { { .id = 3 }, { .id = 4 } };
    return (int)(t.slots[1].id + local[0].id - 4);
}

#include <stdint.h>
[[sc::packed]] struct P { uint8_t tag; uint64_t value; };
[[sc::packed]] struct Nested { uint8_t lead; struct P item; uint8_t trailer[2]; };
struct Holder { uint8_t lead; struct Nested nested; };
[[sc::packed]] struct Bytes { uint8_t a; uint8_t b; };
static_assert(sizeof(struct P) == 9);
static_assert(alignof(struct P) == 1);
static_assert(sizeof(struct P[2]) == 18);
static_assert(sizeof(struct Nested) == 12);
static_assert(sizeof(struct Holder) == 13);
static struct P echo(struct P p, uint8_t delta) {
    p.value += delta;
    return p;
}
static struct Bytes swap(struct Bytes x) { return (struct Bytes){x.b, x.a}; }
static uint64_t read_at(const struct P p[2], unsigned index) {
    return p[index].value;
}
int main(void) {
    struct P rows[2] = {{3, 11}, {5, 41}};
    struct P item = echo(rows[1u], 1);
    struct Holder h = {7, {8, {9, 55}, { 10, 11 }}};
    struct Bytes pair = swap((struct Bytes){3, 5});
    h.nested.item = item;
    h.nested.item.value %= 23;
    uint8_t *tag = &h.nested.item.tag;
    *tag = 6;
    if (item.value != 42 || read_at(rows, 1u) != 41 || read_at(rows, 0u) != 11) return 1;
    if (h.nested.item.value != 19 || h.nested.item.tag != 6 || h.nested.trailer[1u] != 11) return 2;
    if (h.lead != 7 || h.nested.lead != 8 || pair.a != 5 || pair.b != 3) return 3;
    sc_print_i64(sizeof(struct P)); sc_print(" ");
    sc_print_i64(alignof(struct P)); sc_print(" ");
    sc_print_i64(sizeof(rows)); sc_print(" ");
    sc_print_i64(sizeof(struct Nested)); sc_print(" ");
    sc_print_i64(sizeof(h)); sc_print("\n");
    return 0;
}

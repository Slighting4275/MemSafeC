#include <stddef.h>

/* Explicit lifetime parameter on struct (Q2: decl/type position only) */
struct IntView<'a> {
    const int *'a data;
    size_t len;
};

/* Explicit lifetime parameter on function */
static const int *'a pick_first(const int *'a x, const int *'a y) {
    (void)y;
    return x;
}

/* Q7: Interior-mutable Cell struct — codegen MUST NEVER emit `restrict` on pointers to it */
[[sc::cell]]
struct IntCell {
    int value;
};

static void cell_set(struct IntCell *c, int v) {
    c->value = v;
}

int main(void) {
    int a = 10;
    int b = 20;
    const int *r = pick_first(&a, &b);

    struct IntCell c = { .value = 1 };
    cell_set(&c, 77);

    struct IntView<'a> view = { .data = r, .len = 1 };
    if (*view.data == 10 && c.value == 77) {
        return 0;
    }
    return 1;
}

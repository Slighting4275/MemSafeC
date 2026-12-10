// EXPECT: SC0307
#include <stdint.h>

[[sc::drop_ptr(res_close)]] struct Res { int64_t id; };
static void res_close(struct Res *r) { (void)r; }

struct S { struct Res *_Owned _Nullable a; };

static void sink(struct Res *_Owned _Nullable r) { (void)r; }

/* The struct behind p still owns a, so its drop glue would close a second
 * time what sink has already closed. Empty the slot with _Take instead. */
void steal(struct S *p) {
    sink(p->a);
}

int main(void) { return 0; }

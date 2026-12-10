// EXPECT: SC0306
#include <stdint.h>

[[sc::drop_ptr(res_close)]] struct Res { int64_t id; };
static void res_close(struct Res *r) { (void)r; }

/* Drop glue drops both fields, so moving one out alone would leave it to be
 * dropped twice. Empty the slot with _Take instead. */
struct Pair { struct Res *_Owned _Nullable a; struct Res *_Owned _Nullable b; };

static void sink(struct Res *_Owned _Nullable r) { (void)r; }

void split(struct Pair p) {
    sink(p.a);
}

int main(void) { return 0; }

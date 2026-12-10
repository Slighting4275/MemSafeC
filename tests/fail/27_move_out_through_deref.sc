// EXPECT: SC0307
#include <stdint.h>

[[sc::drop_ptr(res_close)]] struct Res { int64_t id; };
static void res_close(struct Res *r) { (void)r; }

static void sink(struct Res *_Owned _Nullable r) { (void)r; }

/* The caller still owns *pp and drops it at the end of its scope, so moving
 * it out here would release it twice. Empty the slot with _Take instead. */
void steal(struct Res *_Owned _Nullable *pp) {
    sink(*pp);
}

int main(void) { return 0; }

// EXPECT: SC0238
#include <stdint.h>

/* A custom destructor gets a borrow and can release an owned field only with
 * _Take, which needs a _Nullable place. */
[[sc::drop(box_drop)]] struct Box { int64_t *_Owned data; };
static void box_drop(struct Box *b) { (void)b; }

int main(void) { return 0; }

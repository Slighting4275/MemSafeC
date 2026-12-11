// EXPECT: SC0214
/* Passing an _Owned value to a borrowed parameter moved it into the call and
 * nothing dropped it. Pass &*m to lend it. */
#include <stdint.h>
#include <stdlib.h>
static int64_t rd(int64_t *b) { return *b; }
int64_t f(int64_t *_Owned m) { return rd(m); }
int main(void) { return 0; }

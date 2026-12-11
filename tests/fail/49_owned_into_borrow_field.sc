// EXPECT: SC0214
/* A borrowed field initialized from an _Owned value took the only reference
 * to it, and the allocation leaked. */
#include <stdint.h>
#include <stdlib.h>
struct R { int64_t *b; };
int64_t f(int64_t *_Owned m) { struct R r = { .b = m }; return *r.b; }
int main(void) { return 0; }

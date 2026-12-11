// EXPECT: SC0214
/* An _Owned value does not convert to a borrow: `int64_t *b = m;` moved m
 * into b, which nothing drops, so the allocation leaked. Borrow it with &*m. */
#include <stdint.h>
#include <stdlib.h>
int64_t f(int64_t *_Owned m) { int64_t *b = m; return *b; }
int main(void) { return 0; }

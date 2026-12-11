// EXPECT: SC0401
/* Overwriting m drops the value &*m borrowed, so b dangles. */
#include <stdint.h>
#include <stdlib.h>
int64_t f(int64_t *_Owned m, int64_t *_Owned n) { int64_t *b = &*m; m = n; return *b; }
int main(void) { return 0; }

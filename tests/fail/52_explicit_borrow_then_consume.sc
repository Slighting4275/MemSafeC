// EXPECT: SC0401
/* The explicit borrow &*m is tracked: consuming m while it lives is a use
 * after free. */
#include <stdint.h>
#include <stdlib.h>
static void consume(int64_t *_Owned m) { (void)*m; }
int64_t f(int64_t *_Owned m) { int64_t *b = &*m; consume(m); return *b; }
int main(void) { return 0; }

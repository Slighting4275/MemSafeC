// EXPECT: SC0214
/* Returning an _Owned parameter as a borrow leaked it; returning &*m instead
 * is a dangling borrow (SC0402). Return it as _Owned. */
#include <stdint.h>
#include <stdlib.h>
int64_t *f(int64_t *_Owned m) { return m; }
int main(void) { return 0; }

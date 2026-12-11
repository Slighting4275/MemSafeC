// EXPECT: SC0402
/* m is dropped at return, so a borrow of it cannot be returned. */
#include <stdint.h>
#include <stdlib.h>
int64_t *f(int64_t *_Owned m) { return &*m; }
int main(void) { return 0; }

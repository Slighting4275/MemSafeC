// EXPECT: SC0214
/* `b = m;` moved the _Owned m into a borrow and leaked it. Borrow it with &*m. */
#include <stdint.h>
#include <stdlib.h>
int64_t f(int64_t *_Owned m, int64_t *b) { b = m; return *b; }
int main(void) { return 0; }

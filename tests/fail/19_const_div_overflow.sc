// EXPECT: SC0220
#include <stdint.h>

/* INT64_MIN / -1 overflows, so it is not an integer constant expression;
 * the folder must reject it instead of computing it (UB in the compiler). */
static_assert((-9223372036854775807 - 1) / -1 != 0);

int main(void) { return 0; }

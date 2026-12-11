// EXPECT: SC0214
/* The rule holds for slices: an _Owned slice does not convert to a borrowed
 * one; borrow it with s[0..s.len]. */
#include <stdint.h>
#include <stdlib.h>
int64_t f(int64_t[_Slice] _Owned s) { const int64_t[_Slice] v = s; return (int64_t)v.len; }
int main(void) { return 0; }

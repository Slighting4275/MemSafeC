// EXPECT: SC0301
/* An owned field written into a struct that was never initialized: the
 * struct does not own a value, so it is not dropped and the field's value
 * leaked (ADR 0002, decision 3). */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
struct S { int64_t *_Owned _Nullable a; int64_t k; };
static int64_t *_Owned _Nullable mk(void) { return (int64_t *_Owned _Nullable)malloc(sizeof(int64_t)); }
int main(void) {
    struct S s;
    s.a = mk();
    return 0;
}

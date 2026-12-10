// EXPECT: SC0302
/* An owned field written into a struct that was moved away: the moved-from
 * struct is not dropped, so the field's new value leaked
 * (ADR 0002, decision 3). */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
struct S { int64_t *_Owned _Nullable a; int64_t k; };
static int64_t *_Owned _Nullable mk(void) { return (int64_t *_Owned _Nullable)malloc(sizeof(int64_t)); }
static int64_t consume(struct S s) { return s.k; }
int main(void) {
    struct S s = { .a = mk(), .k = 0 };
    int64_t k = consume(s);
    s.a = mk();
    return (int)k;
}

// EXPECT: SC0308
/* An owned variable moved on one path only and then overwritten: after the
 * branch it owns a value on the other path, and nothing records which, so
 * the overwrite can neither drop the old value nor skip the drop
 * (ADR 0002, decision 1). */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
static int64_t *_Owned _Nullable mk(void) { return (int64_t *_Owned _Nullable)malloc(sizeof(int64_t)); }
static void sink(int64_t *_Owned _Nullable p) { free(p); }
int main(int argc, char **argv) {
    (void)argv;
    int64_t *_Owned _Nullable p = mk();
    if (argc > 1) sink(p);
    p = mk();
    sink(p);
    return 0;
}

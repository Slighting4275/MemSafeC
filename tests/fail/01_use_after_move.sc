// EXPECT: SC0302
#include <stdlib.h>

int main(void) {
    int *_Owned _Nullable p = (int *_Owned _Nullable)malloc(sizeof(int));
    int *_Owned _Nullable q = p;
    int *_Owned _Nullable r = p;
    (void)q;
    (void)r;
    return 0;
}

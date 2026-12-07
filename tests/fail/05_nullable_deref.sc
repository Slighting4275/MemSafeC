// EXPECT: SC0501
#include <stdlib.h>

int main(void) {
    int *_Owned _Nullable p = (int *_Owned _Nullable)malloc(sizeof(int));
    return *p;
}

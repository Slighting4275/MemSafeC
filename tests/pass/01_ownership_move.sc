#include <stdlib.h>

static int consume_box(int *_Owned _Nullable b) {
    if (b != nullptr) {
        return *b;
    }
    return -1;
}

int main(void) {
    int *_Owned _Nullable p = (int *_Owned _Nullable)malloc(sizeof(int));
    if (p != nullptr) {
        *p = 42;
        int *_Owned _Nullable q = p;
        int v = consume_box(q);
        if (v == 42) {
            return 0;
        }
    }
    return 1;
}

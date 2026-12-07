#include <stdlib.h>

int main(void) {
    int *_Owned _Nullable slot = (int *_Owned _Nullable)malloc(sizeof(int));
    if (slot != nullptr) {
        *slot = 99;
    }
    int *_Owned _Nullable taken = _Take(slot);
    if (taken != nullptr) {
        int v = *taken;
        if (v == 99) {
            return 0;
        }
    }
    return 1;
}

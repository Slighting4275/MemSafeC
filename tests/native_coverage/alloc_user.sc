#include <stdint.h>
#include <stdlib.h>

int main(void) {
    uint64_t *_Owned _Nullable p = (uint64_t *_Owned _Nullable)malloc(sizeof(uint64_t));
    if (p == nullptr) return 1;
    *p = 0x123456789ULL;
    if (*p != 0x123456789ULL) return 2;
    free(p);
    return 42;
}

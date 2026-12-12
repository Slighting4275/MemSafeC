// EXPECT: SC0241
#include <stdint.h>
#include <stdlib.h>

static int64_t *_Owned _Nullable make(int64_t value) {
    int64_t *_Owned _Nullable p;
    __unsafe { p = (int64_t *_Owned _Nullable)malloc(sizeof(int64_t)); }
    if (p != nullptr) *p = value;
    return p;
}

int main(void) {
    int64_t *_Owned _Nullable boxes[3] = { make(11), make(22) };
    size_t i = 0;
    int64_t *_Owned _Nullable first = _Take(boxes[i++]);
    if (first == nullptr) return 1;
    if (i != 1 || *first != 11 || boxes[0] != nullptr) return 1;
    boxes[1] = make(33);
    int64_t *_Owned _Nullable second = _Take(boxes[1]);
    if (second == nullptr) return 2;
    if (*second != 33 || boxes[1] != nullptr) return 2;
    boxes[2] = make(44);
    return 0;
}

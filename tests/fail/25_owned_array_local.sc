// EXPECT: SC0239
#include <stdint.h>

int main(void) {
    int64_t *_Owned _Nullable boxes[2] = { nullptr, nullptr };
    (void)boxes;
    return 0;
}

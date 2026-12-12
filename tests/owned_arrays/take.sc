#include <stdint.h>
#include <stddef.h>

static int probe(int64_t *_Owned _Nullable a[2]) {
    size_t i = 0;
    int64_t *_Owned _Nullable old = _Take(a[i++]);
    if (i != 1) return 2;
    if (old != nullptr) return 3;
    if (a[1] != nullptr) return 4;
    return 0;
}

int main(void) {
    int64_t *_Owned _Nullable slots[2] = { nullptr, nullptr };
    return probe(slots);
}

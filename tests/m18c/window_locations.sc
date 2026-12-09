#include <stddef.h>
#include <stdint.h>

static size_t match(const uint8_t[_Slice] bytes, size_t left, size_t right, size_t count) {
    size_t k = 0;
    while (k < count &&
           bytes[left + k] ==
           bytes[right + k]) ++k;
    return k;
}

static void copy(uint8_t[_Slice] dst, const uint8_t[_Slice] src, size_t out, size_t in, size_t count) {
    for (size_t k = 0; k < count; ++k) {
        dst[out + k] =
            src[in + k];
    }
}

int main(int argc, char *argv[]) {
    if (argc != 2) return 2;
    size_t mode = sc_strlen(argv[1]);
    uint8_t src[4] = { 7, 7, 7, 7 };
    uint8_t dst[4] = { 1, 2, 3, 4 };
    if (mode == 1) return (int)match(src[0..4], 2, 0, 3);
    if (mode == 2) return (int)match(src[0..4], 0, 2, 3);
    if (mode == 3) copy(dst[0..4], src[0..4], 2, 0, 3);
    if (mode == 4) copy(dst[0..4], src[0..4], 2, 2, 3);
    return 0;
}

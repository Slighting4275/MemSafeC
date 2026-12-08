#include <stddef.h>
#include <stdint.h>

static bool fill_tail(uint8_t[_Slice] bytes) {
    if (bytes.len < 2) return false;
    size_t length = bytes.len - 1;
    sc_memset(&bytes[1], 29, length);
    return true;
}

int main(void) {
    uint8_t bytes[4] = {7, 0, 0, 0};
    if (!fill_tail(bytes[0..4])) return 1;
    return bytes[0] == 7 && bytes[1] == 29 && bytes[2] == 29 && bytes[3] == 29 ? 0 : 2;
}

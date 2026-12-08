#include <stddef.h>
#include <stdint.h>

void fill_past_tail(uint8_t[_Slice] bytes) {
    if (bytes.len < 2) return;
    size_t length = bytes.len;
    sc_memset(&bytes[1], 29, length);
}

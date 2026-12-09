#include <stddef.h>
#include <stdint.h>

size_t extend_match(const uint8_t[_Slice] bytes, size_t start, size_t source, size_t count) {
    size_t k = 0;
    while (k < count && bytes[start + k] == bytes[source + k]) ++k;
    return k;
}

void copy_literal(uint8_t[_Slice] dst, const uint8_t[_Slice] src, size_t out, size_t in, size_t count) {
    for (size_t k = 0; k < count; ++k) dst[out + k] = src[in + k];
}

void copy_overlap(uint8_t[_Slice] dst, size_t out, size_t distance, size_t count) {
    size_t in = out - distance;
    for (size_t k = 0; k < count; ++k) dst[out + k] = dst[in + k];
}

uint16_t read_probe(const uint8_t[_Slice] bytes, size_t pos) {
    while (bytes.len - pos >= 2) {
        uint16_t word = (uint16_t)bytes[pos] | ((uint16_t)bytes[pos + 1] << 8);
        return word;
    }
    return 0;
}

uint16_t changed_cursor(const uint8_t[_Slice] bytes, size_t pos) {
    if (bytes.len - pos < 2 || (pos = 5) == 0) return 0;
    uint16_t word = (uint16_t)bytes[pos] | ((uint16_t)bytes[pos + 1] << 8);
    return word;
}

uint8_t next_byte(const uint8_t[_Slice] bytes, size_t pos) {
    uint8_t value = bytes[pos++];
    return value;
}

int main(int argc, char *argv[]) {
    if (argc != 2) return 2;
    size_t mode = sc_strlen(argv[1]);
    uint8_t data[6] = { 7, 7, 7, 7, 7, 7 };
    uint8_t dst[6] = { 1, 2, 3, 4, 5, 6 };
    if (mode == 1) return (int)extend_match(data[0..6], 2, 3, 4);
    if (mode == 2) return (int)extend_match(data[0..6], (size_t)-1, 0, 2);
    if (mode == 3) {
        copy_literal(dst[0..6], data[0..6], 4, 1, 3);
        return 3;
    }
    if (mode == 4) {
        copy_overlap(dst[0..6], 1, 3, 2);
        return 4;
    }
    if (mode == 5) return (int)read_probe(data[0..6], (size_t)-1);
    if (mode == 6) return (int)changed_cursor(data[0..6], 1);
    if (mode == 7) return (int)next_byte(data[0..6], (size_t)-1);

    /* A mismatch before exhaustion must not take a later bounds trap. */
    data[2] = 9;
    if (extend_match(data[0..6], 2, 3, 4) != 0 ||
        extend_match(data[0..6], (size_t)-1, 6, 0) != 0 ||
        read_probe(data[0..6], 4) != 1799 || read_probe(data[0..6], 5) != 0) return 8;
    copy_literal(dst[0..6], data[0..6], (size_t)-1, (size_t)-1, 0);
    copy_overlap(dst[0..6], 2, 2, 4);
    return dst[2] == 1 && dst[3] == 2 && dst[4] == 1 && dst[5] == 2 ? 0 : 9;
}

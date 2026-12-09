#include <stdint.h>
#include <stddef.h>

uint8_t lookahead(const uint8_t[_Slice] bytes, size_t pos) {
    if (bytes.len >= 4 && pos <= bytes.len - 4) return bytes[pos + 3];
    return 0;
}

uint8_t lookahead_add(const uint8_t[_Slice] bytes, size_t pos) {
    if (pos <= ((size_t)-1) - 4 && pos + 4 <= bytes.len) return bytes[pos + 3];
    return 0;
}

uint8_t unchecked_add(const uint8_t[_Slice] bytes, size_t pos) {
    if (pos + 4 <= bytes.len) return bytes[pos + 2];
    return 0;
}

uint8_t unchecked_sub(const uint8_t[_Slice] bytes, size_t pos) {
    if (bytes.len - pos >= 4) return bytes[pos];
    return 0;
}

uint8_t shifted_hash(const uint8_t *table, uint32_t word) {
    uint8_t entries[16] = {0};
    for (size_t i = 0; i < 16; ++i) entries[i] = *table;
    return entries[(word * 2654435761U) >> 28];
}

uint8_t narrow_mask(uint32_t word) {
    uint8_t entries[4] = { 2, 4, 6, 8 };
    return entries[3U & word];
}

uint8_t wide_mask(uint32_t word) {
    uint8_t entries[4] = { 2, 4, 6, 8 };
    return entries[word & 7U];
}

uint8_t signed_mask(int32_t word) {
    uint8_t entries[4] = { 2, 4, 6, 8 };
    return entries[(size_t)(word & -4)];
}

void guarded_copy(uint8_t[_Slice] bytes, size_t dest, size_t source, size_t length) {
    if (source > dest || dest > bytes.len || length > bytes.len - dest) return;
    for (size_t i = 0; i < length; ++i) bytes[dest + i] = bytes[source + i];
}

void unchecked_copy(uint8_t[_Slice] bytes, size_t dest, size_t source, size_t length) {
    if (dest > bytes.len || length > bytes.len - dest) return;
    for (size_t i = 0; i < length; ++i) bytes[dest + i] = bytes[source + i];
}

uint8_t shortened_slice(uint8_t[_Slice] bytes, size_t index) {
    uint8_t before = bytes[index];
    bytes = bytes[0..1];
    return before ^ bytes[index];
}

uint32_t narrow_arguments(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f, size_t rounds) {
    uint32_t state = a ^ f;
    for (size_t i = 0; i < rounds; ++i) state = (state << 1) ^ b ^ c ^ d ^ e ^ f;
    return state;
}

int main(int argc, char *argv[]) {
    if (argc != 2) return 2;
    const size_t mode = sc_strlen(argv[1]);
    uint8_t bytes[6] = { 2, 4, 6, 8, 10, 12 };
    if (mode == 1) return (int)unchecked_add(bytes[0..6], ((size_t)-1) - 2);
    if (mode == 2) return (int)unchecked_sub(bytes[0..6], 7);
    if (mode == 3) return (int)wide_mask(7);
    if (mode == 4) return (int)signed_mask(-1);
    if (mode == 5) {
        unchecked_copy(bytes[0..6], 1, 5, 2);
        return 3;
    }
    if (mode == 7) return (int)shortened_slice(bytes[0..6], 2);
    if (lookahead(bytes[0..6], 2) != 12 || lookahead_add(bytes[0..6], 2) != 12 ||
        lookahead(bytes[0..2], 0) != 0 || lookahead_add(bytes[0..6], ((size_t)-1) - 2) != 0 ||
        narrow_mask(7) != 8 || shifted_hash(&bytes[0], 0xffffffffU) != 2 ||
        narrow_arguments(1, 2, 4, 8, 16, 32, mode) != 3370) return 3;
    guarded_copy(bytes[0..6], 2, 0, 4);
    if (bytes[0] != 2 || bytes[1] != 4 || bytes[2] != 2 || bytes[3] != 4 ||
        bytes[4] != 2 || bytes[5] != 4) return 4;

    int8_t small = 126;
    uint16_t medium = 65532;
    uint32_t large = 0xfffffff8U;
    for (size_t i = 0; i < mode; ++i) {
        small = (int8_t)(small + 2);
        medium += 3;
        large += 5;
    }
    return small == -118 && medium == 14 && large == 22 ? 0 : 5;
}

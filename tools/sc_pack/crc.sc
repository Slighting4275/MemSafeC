#include "pack.h"

void pack_crc_init(struct PackCrcTable *table) {
    for (size_t i = 0; i < 256; ++i) {
        uint32_t crc = (uint32_t)i;
        for (size_t bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1U) != 0 ? 0xedb88320U : 0U);
        }
        table->entries[i] = crc;
    }
}

uint32_t pack_crc_block(const struct PackCrcTable *table, const uint8_t[_Slice] input, uint32_t *stream) {
    uint32_t block = PACK_CRC_MASK;
    uint32_t running = *stream;
    for (size_t i = 0; i < input.len; ++i) {
        uint8_t byte = input[i];
        block = (block >> 8) ^ table->entries[(uint8_t)(block ^ byte)];
        running = (running >> 8) ^ table->entries[(uint8_t)(running ^ byte)];
    }
    *stream = running;
    return block ^ PACK_CRC_MASK;
}

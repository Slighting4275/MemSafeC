#ifndef SC_PACK_H
#define SC_PACK_H

#include <stddef.h>
#include <stdint.h>
#include "format.h"

enum PackStatus { PACK_OK, PACK_IO, PACK_INVALID };

struct PackMatch {
    uint16_t position;
    uint16_t distance;
    uint16_t length;
};

struct PackCrcTable { uint32_t entries[256]; };

struct PackScratch {
    uint8_t raw[PACK_BLOCK_SIZE];
    uint8_t packed[PACK_BLOCK_SIZE];
    uint16_t last[PACK_HASH_SIZE];
    struct PackMatch matches[PACK_MATCH_CAPACITY];
    struct PackCrcTable crc;
};

struct PackStats {
    uint64_t raw_bytes;
    uint64_t framed_bytes;
    uint64_t blocks;
    uint32_t crc;
};

void pack_crc_init(struct PackCrcTable *table);
uint32_t pack_crc_block(const struct PackCrcTable *table, const uint8_t[_Slice] input, uint32_t *stream);
size_t pack_find_matches(const uint8_t[_Slice] input, uint16_t[_Slice] last, struct PackMatch[_Slice] matches);
size_t pack_emit_tokens(const uint8_t[_Slice] input, const struct PackMatch[_Slice] matches, uint8_t[_Slice] output);
bool pack_decode_tokens(const uint8_t[_Slice] input, uint8_t[_Slice] output);
int pack_read(int fd, uint8_t[_Slice] output, size_t *length);
int pack_compress(int fd, struct PackScratch *scratch, struct PackStats *stats);
int pack_decompress(int fd, struct PackScratch *scratch, struct PackStats *stats);

#endif

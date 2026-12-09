#include "pack.h"

static const uint8_t magic[PACK_MAGIC_SIZE] = { PACK_MAGIC_BYTES };

int pack_read(int fd, uint8_t[_Slice] output, size_t *length) {
    size_t pos = 0;
    while (pos < output.len) {
        uint8_t[_Slice] rest = output[pos..output.len];
        size_t remaining = rest.len;
        int64_t count = sc_read_fd(fd, &rest[0], remaining);
        if (count < 0 || (uint64_t)count > remaining) return PACK_IO;
        if (count == 0) break;
        pos += (size_t)count;
    }
    *length = pos;
    return PACK_OK;
}

static int read_exact(int fd, uint8_t[_Slice] output) {
    size_t length = 0;
    int status = pack_read(fd, output, &length);
    if (status != PACK_OK) return status;
    return length == output.len ? PACK_OK : PACK_INVALID;
}

static bool write_exact(const uint8_t[_Slice] input) {
    size_t pos = 0;
    while (pos < input.len) {
        const uint8_t[_Slice] rest = input[pos..input.len];
        const uint8_t *bytes = &rest[0];
        int64_t count = 0;
        /* The frozen stdout interface accepts char bytes. The slice is
         * nonempty and the character view has the same byte extent. */
        __unsafe { count = sc_write_stdout((const char *)bytes, rest.len); }
        if (count <= 0 || (uint64_t)count > rest.len) return false;
        pos += (size_t)count;
    }
    return true;
}

static uint32_t read32(const uint8_t[_Slice] bytes, size_t i) {
    return (uint32_t)bytes[i] | ((uint32_t)bytes[i + 1] << 8) |
           ((uint32_t)bytes[i + 2] << 16) | ((uint32_t)bytes[i + 3] << 24);
}

static void write32(uint8_t[_Slice] bytes, size_t i, uint32_t word) {
    for (size_t j = 0; j < 4; ++j) bytes[i + j] = (uint8_t)(word >> (8 * j));
}

static bool write_record(uint32_t raw, uint32_t packed, uint32_t crc) {
    uint8_t record[PACK_RECORD_SIZE] = {};
    write32(record[0..PACK_RECORD_SIZE], 0, raw);
    write32(record[0..PACK_RECORD_SIZE], 4, packed);
    write32(record[0..PACK_RECORD_SIZE], 8, crc);
    return write_exact(record[0..PACK_RECORD_SIZE]);
}

static bool account(struct PackStats *stats, size_t raw, size_t packed) {
    if (raw > ~(uint64_t)0 - stats->raw_bytes || packed + PACK_RECORD_SIZE > ~(uint64_t)0 - stats->framed_bytes)
        return false;
    stats->raw_bytes += raw;
    stats->framed_bytes += packed + PACK_RECORD_SIZE;
    if (raw != 0) ++stats->blocks;
    return true;
}

int pack_compress(int fd, struct PackScratch *scratch, struct PackStats *stats) {
    if (!write_exact(magic[0..PACK_MAGIC_SIZE])) return PACK_IO;
    stats->framed_bytes = PACK_MAGIC_SIZE;
    for (;;) {
        size_t raw = 0;
        int status = pack_read(fd, scratch->raw[0..PACK_BLOCK_SIZE], &raw);
        if (status != PACK_OK) return status;
        if (raw == 0) break;
        uint32_t crc = pack_crc_block(&scratch->crc, scratch->raw[0..raw], &stats->crc);
        size_t count = pack_find_matches(scratch->raw[0..raw], scratch->last[0..PACK_HASH_SIZE],
                                         scratch->matches[0..PACK_MATCH_CAPACITY]);
        size_t packed = pack_emit_tokens(scratch->raw[0..raw], scratch->matches[0..count], scratch->packed[0..raw]);
        size_t size = packed == 0 ? raw : packed;
        if (!account(stats, raw, size) || !write_record((uint32_t)raw, (uint32_t)size, crc)) return PACK_IO;
        if (packed == 0) {
            if (!write_exact(scratch->raw[0..raw])) return PACK_IO;
        } else if (!write_exact(scratch->packed[0..packed])) return PACK_IO;
        if (raw < PACK_BLOCK_SIZE) break;
    }
    if (!account(stats, 0, 0) || !write_record(0, 0, stats->crc ^ PACK_CRC_MASK)) return PACK_IO;
    return PACK_OK;
}

static int read_end(int fd, uint32_t crc, struct PackStats *stats) {
    if (crc != (stats->crc ^ PACK_CRC_MASK)) return PACK_INVALID;
    uint8_t trailer[1] = {};
    size_t length = 0;
    int status = pack_read(fd, trailer[0..1], &length);
    if (status != PACK_OK) return status;
    if (length != 0) return PACK_INVALID;
    return account(stats, 0, 0) ? PACK_OK : PACK_IO;
}

int pack_decompress(int fd, struct PackScratch *scratch, struct PackStats *stats) {
    uint8_t header[PACK_MAGIC_SIZE] = {};
    int status = read_exact(fd, header[0..PACK_MAGIC_SIZE]);
    if (status != PACK_OK) return status;
    for (size_t i = 0; i < PACK_MAGIC_SIZE; ++i) {
        if (header[i] != magic[i]) return PACK_INVALID;
    }
    stats->framed_bytes = PACK_MAGIC_SIZE;
    for (;;) {
        uint8_t record[PACK_RECORD_SIZE] = {};
        status = read_exact(fd, record[0..PACK_RECORD_SIZE]);
        if (status != PACK_OK) return status;
        size_t raw = read32(record[0..PACK_RECORD_SIZE], 0);
        size_t packed = read32(record[0..PACK_RECORD_SIZE], 4);
        uint32_t crc = read32(record[0..PACK_RECORD_SIZE], 8);
        if (raw == 0) return packed == 0 ? read_end(fd, crc, stats) : PACK_INVALID;
        if (raw > PACK_BLOCK_SIZE || packed == 0 || packed > raw) return PACK_INVALID;
        if (raw == packed) status = read_exact(fd, scratch->raw[0..raw]);
        else {
            status = read_exact(fd, scratch->packed[0..packed]);
            if (status == PACK_OK && !pack_decode_tokens(scratch->packed[0..packed], scratch->raw[0..raw]))
                status = PACK_INVALID;
        }
        if (status != PACK_OK) return status;
        if (pack_crc_block(&scratch->crc, scratch->raw[0..raw], &stats->crc) != crc) return PACK_INVALID;
        if (!account(stats, raw, packed) || !write_exact(scratch->raw[0..raw])) return PACK_IO;
    }
}

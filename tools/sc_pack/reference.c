/* Independent Plain C reference for the SCPK v1 byte format. */
#define _POSIX_C_SOURCE 200809L
#include "format.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum Status { OK, IO, INVALID };

struct Match { uint16_t pos, dist, length; };
struct State {
    uint8_t data[PACK_BLOCK_SIZE], tokens[PACK_BLOCK_SIZE];
    uint16_t hash[PACK_HASH_SIZE];
    struct Match matches[PACK_MATCH_CAPACITY];
    uint32_t crc_table[256], crc;
    uint64_t raw_size, frame_size, blocks;
};

static const uint8_t magic[] = { PACK_MAGIC_BYTES };

static size_t read_up_to(int fd, void *buffer, size_t size) {
    uint8_t *ptr = buffer;
    size_t total = 0;
    while (total < size) {
        ssize_t n = read(fd, ptr + total, size - total);
        if (n < 0) {
            if (errno == EINTR) continue;
            return SIZE_MAX;
        }
        if (n == 0) break;
        total += (size_t)n;
    }
    return total;
}

static enum Status read_exact(int fd, void *buffer, size_t size) {
    size_t n = read_up_to(fd, buffer, size);
    return n == size ? OK : n == SIZE_MAX ? IO : INVALID;
}

static bool write_all(const void *buffer, size_t size) {
    const uint8_t *ptr = buffer;
    while (size != 0) {
        ssize_t n = write(STDOUT_FILENO, ptr, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        ptr += n;
        size -= (size_t)n;
    }
    return true;
}

static uint32_t get32(const uint8_t *ptr) {
    return (uint32_t)ptr[0] | (uint32_t)ptr[1] << 8 | (uint32_t)ptr[2] << 16 | (uint32_t)ptr[3] << 24;
}

static bool write_header(uint32_t size, uint32_t packed, uint32_t crc) {
    uint8_t header[PACK_RECORD_SIZE];
    const uint32_t words[] = { size, packed, crc };
    for (size_t i = 0; i < 3; ++i) {
        uint32_t word = words[i];
        for (size_t j = 0; j < 4; ++j) {
            header[i * 4 + j] = (uint8_t)word;
            word >>= 8;
        }
    }
    return write_all(header, sizeof header);
}

static void crc_init(uint32_t table[256]) {
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t rem = i;
        for (int bit = 0; bit < 8; ++bit) {
            uint32_t low = rem & 1U;
            rem >>= 1;
            if (low) rem ^= 0xedb88320U;
        }
        table[i] = rem;
    }
}

static uint32_t crc_block(struct State *s, size_t size) {
    uint32_t block = PACK_CRC_MASK, total = s->crc;
    const uint32_t *table = s->crc_table;
    for (const uint8_t *cursor = s->data; cursor != s->data + size; ++cursor) {
        block = table[(block ^ *cursor) & 255U] ^ (block >> 8);
        total = table[(total ^ *cursor) & 255U] ^ (total >> 8);
    }
    s->crc = total;
    return ~block;
}

static size_t find_matches(struct State *s, size_t size) {
    memset(s->hash, 0, sizeof s->hash);
    size_t count = 0;
    const uint8_t *begin = s->data, *end = begin + size;
    for (const uint8_t *p = begin; end - p >= PACK_MIN_MATCH;) {
        uint32_t key = (get32(p) * UINT32_C(2654435761)) >> 20;
        uint16_t prior = s->hash[key];
        s->hash[key] = (uint16_t)(p - begin + 1);
        if (prior == 0) { ++p; continue; }
        const uint8_t *candidate = begin + prior - 1;
        size_t length = 0, max = (size_t)(end - p);
        if (max > PACK_MAX_MATCH) max = PACK_MAX_MATCH;
        while (length < max && p[length] == candidate[length]) ++length;
        if (length < PACK_MIN_MATCH) { ++p; continue; }
        s->matches[count++] = (struct Match){ (uint16_t)(p - begin), (uint16_t)(p - candidate), (uint16_t)length };
        p += length;
    }
    return count;
}

static bool literals(const uint8_t *begin, size_t size, uint8_t **out, const uint8_t *limit) {
    for (; size != 0;) {
        size_t n = size < PACK_MAX_LITERAL ? size : PACK_MAX_LITERAL;
        if ((size_t)(limit - *out) < 1 + n) return false;
        *(*out)++ = (uint8_t)(n - 1);
        memcpy(*out, begin, n);
        *out += n;
        begin += n;
        size -= n;
    }
    return true;
}

static size_t encode(struct State *s, size_t size) {
    size_t count = find_matches(s, size);
    if (count == 0) return 0;
    size_t begin = 0;
    uint8_t *out = s->tokens;
    const uint8_t *limit = out + size;
    for (const struct Match *m = s->matches; m != s->matches + count; ++m) {
        if (!literals(s->data + begin, m->pos - begin, &out, limit) || limit - out < 3) return 0;
        *out++ = (uint8_t)(0x80 | (m->length - PACK_MIN_MATCH));
        *out++ = (uint8_t)m->dist;
        *out++ = (uint8_t)(m->dist >> 8);
        begin = m->pos + m->length;
    }
    if (!literals(s->data + begin, size - begin, &out, limit) || out == limit) return 0;
    return (size_t)(out - s->tokens);
}

static bool decode(struct State *s, size_t packed, size_t size) {
    const uint8_t *p = s->tokens, *end = p + packed;
    uint8_t *out = s->data, *limit = out + size;
    while (p != end) {
        unsigned token = *p++;
        unsigned length = (token & 127) + (token < 128 ? 1 : PACK_MIN_MATCH);
        if ((size_t)(limit - out) < length) return false;
        if (token < 128) {
            if ((size_t)(end - p) < length) return false;
            memcpy(out, p, length);
            p += length;
            out += length;
        } else {
            if (end - p < 2) return false;
            unsigned distance = p[0] + 256U * p[1];
            p += 2;
            if (distance == 0 || distance > (size_t)(out - s->data)) return false;
            const uint8_t *from = out - distance;
            for (unsigned i = 0; i < length; ++i) *out++ = *from++;
        }
    }
    return out == limit;
}

static bool account(struct State *s, size_t size, size_t packed) {
    if (UINT64_MAX - s->raw_size < size || UINT64_MAX - s->frame_size < packed + PACK_RECORD_SIZE) return false;
    s->raw_size += size;
    s->frame_size += packed + PACK_RECORD_SIZE;
    s->blocks += size != 0;
    return true;
}

static enum Status compress(int fd, struct State *s) {
    if (!write_all(magic, sizeof magic)) return IO;
    s->frame_size = sizeof magic;
    for (;;) {
        size_t n = read_up_to(fd, s->data, sizeof s->data);
        if (n == SIZE_MAX) return IO;
        if (n == 0) break;
        uint32_t crc = crc_block(s, n);
        size_t packed = encode(s, n);
        const uint8_t *bytes = packed != 0 ? s->tokens : s->data;
        if (packed == 0) packed = n;
        if (!account(s, n, packed) || !write_header((uint32_t)n, (uint32_t)packed, crc) || !write_all(bytes, packed))
            return IO;
        if (n < sizeof s->data) break;
    }
    return account(s, 0, 0) && write_header(0, 0, ~s->crc) ? OK : IO;
}

static enum Status decompress(int fd, struct State *s) {
    uint8_t signature[sizeof magic];
    enum Status status = read_exact(fd, signature, sizeof signature);
    if (status != OK) return status;
    if (memcmp(magic, signature, sizeof magic) != 0) return INVALID;
    s->frame_size = sizeof magic;
    for (;;) {
        uint8_t header[PACK_RECORD_SIZE];
        status = read_exact(fd, header, sizeof header);
        if (status != OK) return status;
        uint32_t size = get32(header), packed = get32(header + 4), crc = get32(header + 8);
        if (size == 0) {
            if (packed != 0 || crc != ~s->crc) return INVALID;
            size_t trailing = read_up_to(fd, header, 1);
            if (trailing == SIZE_MAX) return IO;
            if (trailing != 0) return INVALID;
            return account(s, 0, 0) ? OK : IO;
        }
        if (size > PACK_BLOCK_SIZE || packed == 0 || packed > size) return INVALID;
        status = read_exact(fd, size == packed ? s->data : s->tokens, packed);
        if (status != OK) return status;
        if ((size != packed && !decode(s, packed, size)) || crc_block(s, size) != crc) return INVALID;
        if (!account(s, size, packed) || !write_all(s->data, size)) return IO;
    }
}

int main(int argc, char **argv) {
    if (argc != 3 || (strcmp(argv[1], "compress") && strcmp(argv[1], "decompress")) || argv[2][0] == '\0') {
        fputs("usage: sc_pack compress|decompress INPUT\n", stderr);
        return 2;
    }
    bool packing = strcmp(argv[1], "compress") == 0;
    int fd = open(argv[2], O_RDONLY);
    if (fd < 0) {
        fputs("sc_pack: I/O error\n", stderr);
        return 3;
    }
    struct State *state = calloc(1, sizeof *state);
    if (state == nullptr) {
        close(fd);
        fputs("sc_pack: I/O error\n", stderr);
        return 3;
    }
    crc_init(state->crc_table);
    state->crc = PACK_CRC_MASK;
    enum Status status = packing ? compress(fd, state) : decompress(fd, state);
    int closed = close(fd);
    int result = 0;
    if (status == INVALID) {
        fputs("sc_pack: invalid or corrupt frame\n", stderr);
        result = 4;
    } else if (status != OK || closed != 0) {
        fputs("sc_pack: I/O error\n", stderr);
        result = 3;
    } else {
        fprintf(stderr, "input_bytes=%" PRIu64 " output_bytes=%" PRIu64 " ratio=",
                packing ? state->raw_size : state->frame_size, packing ? state->frame_size : state->raw_size);
        if (state->raw_size == 0) fputs("na", stderr);
        else fprintf(stderr, "%" PRIu64 "/%" PRIu64, state->frame_size, state->raw_size);
        fprintf(stderr, " blocks=%" PRIu64 " crc32=%08" PRIx32 "\n", state->blocks, ~state->crc);
    }
    free(state);
    return result;
}

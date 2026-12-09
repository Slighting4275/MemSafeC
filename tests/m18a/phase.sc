#include "../../tools/sc_pack/pack.h"

struct PackTimes {
    int64_t crc_ns;
    int64_t match_ns;
    int64_t tokens_ns;
    int64_t decode_ns;
    int64_t decode_crc_ns;
    uint64_t raw_bytes;
    uint64_t decoded_bytes;
    uint64_t blocks;
    uint64_t compressed;
};

static int profile(int fd, struct PackScratch *scratch, struct PackScratch *decoded, struct PackTimes *time) {
    uint32_t stream = PACK_CRC_MASK;
    uint32_t decode_stream = PACK_CRC_MASK;
    pack_crc_init(&scratch->crc);
    for (;;) {
        size_t n = 0;
        if (pack_read(fd, scratch->raw[0..PACK_BLOCK_SIZE], &n) != PACK_OK) return 1;
        if (n == 0) break;
        const uint8_t[_Slice] raw = scratch->raw[0..n];
        int64_t start = sc_clock_ns();
        uint32_t crc = pack_crc_block(&scratch->crc, raw, &stream);
        int64_t after_crc = sc_clock_ns();
        size_t count = pack_find_matches(raw, scratch->last[0..PACK_HASH_SIZE], scratch->matches[0..PACK_MATCH_CAPACITY]);
        int64_t after_search = sc_clock_ns();
        size_t packed = pack_emit_tokens(raw, scratch->matches[0..count], scratch->packed[0..n]);
        int64_t after_emit = sc_clock_ns();
        time->crc_ns += after_crc - start;
        time->match_ns += after_search - after_crc;
        time->tokens_ns += after_emit - after_search;
        time->raw_bytes += n;
        ++time->blocks;
        if (packed != 0) {
            start = sc_clock_ns();
            if (!pack_decode_tokens(scratch->packed[0..packed], decoded->raw[0..n])) return 1;
            int64_t after_decode = sc_clock_ns();
            if (pack_crc_block(&scratch->crc, decoded->raw[0..n], &decode_stream) != crc) return 1;
            time->decode_crc_ns += sc_clock_ns() - after_decode;
            time->decode_ns += after_decode - start;
            time->decoded_bytes += n;
            ++time->compressed;
            for (size_t i = 0; i < n; ++i) if (raw[i] != decoded->raw[i]) return 1;
        }
    }
    sc_print("crc32=");
    sc_print_hex64(stream ^ PACK_CRC_MASK);
    sc_print("\n");
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc != 2) return 2;
    int fd = sc_open_read(argv[1]);
    if (fd < 0) return 1;
    struct PackTimes time = {};
    int status = 1;
    arena Scratch {
        struct PackScratch *scratch = arena_alloc(Scratch, struct PackScratch);
        struct PackScratch *decoded = arena_alloc(Scratch, struct PackScratch);
        status = profile(fd, scratch, decoded, &time);
    }
    if (sc_close_fd(fd) != 0 || status != 0) return 1;
    sc_print("raw_bytes="); sc_print_u64(time.raw_bytes);
    sc_print(" decoded_bytes="); sc_print_u64(time.decoded_bytes);
    sc_print(" blocks="); sc_print_u64(time.blocks);
    sc_print(" compressed_blocks="); sc_print_u64(time.compressed);
    sc_print("\ncrc_ns="); sc_print_i64(time.crc_ns);
    sc_print(" search_ns="); sc_print_i64(time.match_ns);
    sc_print(" emit_ns="); sc_print_i64(time.tokens_ns);
    sc_print(" decode_ns="); sc_print_i64(time.decode_ns);
    sc_print(" decode_crc_ns="); sc_print_i64(time.decode_crc_ns);
    sc_print("\n");
    return 0;
}

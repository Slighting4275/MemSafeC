#include "pack.h"

#define USAGE "usage: sc_pack compress|decompress INPUT\n"
#define IO_ERROR "sc_pack: I/O error\n"
#define INVALID "sc_pack: invalid or corrupt frame\n"

static void report_number(uint64_t value) {
    char digits[20] = {};
    size_t first = sizeof(digits);
    do {
        --first;
        digits[first] = (char)('0' + value % 10);
        value /= 10;
    } while (value != 0 && first != 0);
    if (first < sizeof(digits)) sc_write_stderr(&digits[first], sizeof(digits) - first);
}

static void report_metrics(const struct PackStats *stats, bool compress) {
    sc_write_stderr("input_bytes=", 12);
    report_number(compress ? stats->raw_bytes : stats->framed_bytes);
    sc_write_stderr(" output_bytes=", 14);
    report_number(compress ? stats->framed_bytes : stats->raw_bytes);
    sc_write_stderr(" ratio=", 7);
    if (stats->raw_bytes == 0) sc_write_stderr("na", 2);
    else {
        report_number(stats->framed_bytes);
        sc_write_stderr("/", 1);
        report_number(stats->raw_bytes);
    }
    sc_write_stderr(" blocks=", 8);
    report_number(stats->blocks);
    sc_write_stderr(" crc32=", 7);
    uint32_t crc = stats->crc ^ PACK_CRC_MASK;
    char digits[8] = {};
    for (size_t i = 0; i < 8; ++i) {
        uint32_t nibble = (crc >> (28 - 4 * i)) & 15U;
        digits[i] = (char)(nibble < 10 ? '0' + nibble : 'a' + nibble - 10);
    }
    sc_write_stderr(&digits[0], 8);
    sc_write_stderr("\n", 1);
}

static int usage(void) {
    sc_write_stderr(USAGE, 41);
    return 2;
}

int main(int argc, char *argv[]) {
    if (argc != 3) return usage();
    bool compress = sc_str_eq(argv[1], "compress");
    if (!compress && !sc_str_eq(argv[1], "decompress")) return usage();
    if (sc_strlen(argv[2]) == 0) return usage();
    int fd = sc_open_read(argv[2]);
    if (fd < 0) {
        sc_write_stderr(IO_ERROR, 19);
        return 3;
    }
    struct PackStats stats = { .crc = PACK_CRC_MASK };
    int status = PACK_IO;
    arena Scratch {
        struct PackScratch *scratch = arena_alloc(Scratch, struct PackScratch);
        pack_crc_init(&scratch->crc);
        status = compress ? pack_compress(fd, scratch, &stats) : pack_decompress(fd, scratch, &stats);
    }
    int closed = sc_close_fd(fd);
    if (status == PACK_INVALID) {
        sc_write_stderr(INVALID, 34);
        return 4;
    }
    if (status != PACK_OK || closed != 0) {
        sc_write_stderr(IO_ERROR, 19);
        return 3;
    }
    report_metrics(&stats, compress);
    return 0;
}

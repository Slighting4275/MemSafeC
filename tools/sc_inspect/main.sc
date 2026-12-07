#include <stddef.h>
#include <stdint.h>

struct FileHeaders {
    uint8_t prefix[64];
    uint8_t pe[136];
    size_t prefix_len;
    size_t pe_len;
    uint64_t pe_offset;
    uint64_t size;
    uint64_t digest;
};

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool read_headers(int fd, struct FileHeaders *file) {
    uint8_t chunk[4096] = {};
    file->digest = 14695981039346656037ULL;
    for (;;) {
        int64_t n = sc_read_fd(fd, chunk, sizeof(chunk));
        if (n < 0 || n > 4096) return false;
        if (n == 0) return true;
        size_t length = (size_t)n;
        if (file->size > 0xffffffffffffffffULL - length) return false;
        file->digest = inspect_fnv1a(file->digest, chunk[0..length]);
        for (size_t i = 0; i < length; ++i) {
            uint64_t offset = file->size + i;
            if (file->prefix_len < 64) {
                file->prefix[file->prefix_len] = chunk[i];
                ++file->prefix_len;
                if (file->prefix_len == 64 && file->prefix[0] == 'M' && file->prefix[1] == 'Z') {
                    file->pe_offset = inspect_word(file->prefix[0..64], 60, 4, true);
                }
            } else if (file->pe_offset >= 64 && offset >= file->pe_offset && file->pe_len < 136) {
                file->pe[file->pe_len] = chunk[i];
                ++file->pe_len;
            }
        }
        file->size += length;
    }
}

static bool inspect_headers(const struct FileHeaders *file, struct InspectReport *report) {
    const uint8_t[_Slice] prefix = file->prefix[0..file->prefix_len];
    if (prefix.len >= 2 && prefix[0] == 'M' && prefix[1] == 'Z') {
        return inspect_pe32plus(file->pe[0..file->pe_len], file->pe_offset, file->size, report);
    }
    if (prefix.len < 4) return false;
    if (prefix[0] == 0x7f && prefix[1] == 'E' && prefix[2] == 'L' && prefix[3] == 'F') {
        return inspect_elf64(prefix, file->size, report);
    }
    return inspect_macho64(prefix, file->size, report);
}

int main(int argc, char *argv[]) {
    if (argc < 2 || argc > 3) {
        sc_write_stderr("usage: sc_inspect FILE [FNV1A64]\n", 33);
        return 2;
    }
    const char *path = argv[1];
    if (sc_strlen(path) == 0) {
        sc_write_stderr("usage: sc_inspect FILE [FNV1A64]\n", 33);
        return 2;
    }
    uint64_t expected = 0;
    if (argc == 3) {
        const char *checksum = argv[2];
        size_t first = 0;
        size_t length = sc_strlen(checksum);
        if (length == 18 && checksum[0] == '0' && (checksum[1] == 'x' || checksum[1] == 'X')) first = 2;
        if (length != first + 16) {
            sc_write_stderr("invalid FNV-1a checksum\n", 24);
            return 2;
        }
        for (size_t i = first; i < length; ++i) {
            int digit = hex_digit(checksum[i]);
            if (digit < 0) {
                sc_write_stderr("invalid FNV-1a checksum\n", 24);
                return 2;
            }
            expected = (expected << 4) | (uint64_t)digit;
        }
    }

    int fd = sc_open_read(path);
    if (fd < 0) {
        sc_write_stderr("cannot open input file\n", 23);
        return 3;
    }

    int status = 0;
    arena Inspect {
        struct FileHeaders *file = arena_alloc(Inspect, struct FileHeaders);
        struct InspectReport *report = arena_alloc(Inspect, struct InspectReport);
        *file = (struct FileHeaders){};
        *report = (struct InspectReport){ .kind = IMAGE_INVALID, .invalid = 0 };
        bool read_ok = read_headers(fd, file);
        int closed = sc_close_fd(fd);
        if (!read_ok || closed != 0) {
            sc_write_stderr("cannot read input file\n", 23);
            status = 3;
        } else if (!inspect_headers(file, report)) {
            sc_write_stderr("invalid or unsupported binary header\n", 37);
            status = 4;
        } else {
            inspect_print(report, file->size, file->digest);
            if (argc == 3 && file->digest != expected) {
                sc_write_stderr("FNV-1a checksum mismatch\n", 25);
                status = 5;
            }
        }
    }
    return status;
}

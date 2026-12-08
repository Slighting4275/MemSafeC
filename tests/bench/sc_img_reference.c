#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { OK, IO, INVALID };
enum { TILE = 1024 };

struct Image {
    unsigned width, height, channels, origin;
    bool tga, alpha;
};

struct Tile {
    uint8_t input[4 * TILE], output[4 * TILE];
    float r[TILE], g[TILE], b[TILE], a[TILE];
    uint16_t bg[TILE], ra[TILE];
};

struct Stats {
    uint64_t count, sum;
    unsigned peak;
};

static ssize_t read_some(int fd, void *out, size_t count) {
    ssize_t size;
    do size = read(fd, out, count); while (size < 0 && errno == EINTR);
    return size;
}

static int read_all(int fd, uint8_t *out, size_t count) {
    while (count != 0) {
        ssize_t size = read_some(fd, out, count);
        if (size <= 0) return size == 0 ? INVALID : IO;
        out += size;
        count -= (size_t)size;
    }
    return OK;
}

static bool write_all(const void *data, size_t count) {
    const uint8_t *src = data;
    while (count != 0) {
        ssize_t size = write(STDOUT_FILENO, src, count);
        if (size < 0 && errno == EINTR) continue;
        if (size <= 0) return false;
        src += size;
        count -= (size_t)size;
    }
    return true;
}

static bool whitespace(uint8_t c) {
    return c == ' ' || (c >= '\t' && c <= '\r');
}

static int comment(int fd) {
    for (;;) {
        uint8_t c;
        int status = read_all(fd, &c, 1);
        if (status != OK || c == '\n' || c == '\r') return status;
    }
}

static int decimal(int fd, unsigned *value, bool final) {
    uint8_t c;
    for (;;) {
        int status = read_all(fd, &c, 1);
        if (status != OK) return status;
        if (c == '#') {
            status = comment(fd);
            if (status != OK) return status;
        } else if (!whitespace(c)) break;
    }
    if (c < '0' || c > '9') return INVALID;
    unsigned n = 0;
    for (;;) {
        unsigned digit = (unsigned)(c - '0');
        if (n > (65535u - digit) / 10u) return INVALID;
        n = 10u * n + digit;
        int status = read_all(fd, &c, 1);
        if (status != OK) return status;
        if (c < '0' || c > '9') break;
    }
    *value = n;
    if (!final && c == '#') return comment(fd);
    return whitespace(c) ? OK : INVALID;
}

static unsigned le16(const uint8_t *bytes) {
    return (unsigned)bytes[0] | (unsigned)bytes[1] << 8;
}

static int header(int fd, struct Image *image) {
    uint8_t bytes[18];
    int status = read_all(fd, bytes, 2);
    if (status != OK) return status;
    if (bytes[0] == 'P' && bytes[1] == '6') {
        uint8_t separator;
        status = read_all(fd, &separator, 1);
        if (status != OK) return status;
        if (!whitespace(separator)) return INVALID;
        unsigned maximum;
        if ((status = decimal(fd, &image->width, false)) != OK ||
            (status = decimal(fd, &image->height, false)) != OK ||
            (status = decimal(fd, &maximum, true)) != OK) return status;
        if (maximum != 255) return INVALID;
        image->channels = 3;
    } else {
        if (bytes[1] != 0) return INVALID;
        status = read_all(fd, bytes + 2, sizeof bytes - 2);
        if (status != OK) return status;
        unsigned depth = bytes[16], attributes = bytes[17] & 15;
        if (bytes[2] != 2 || (depth != 24 && depth != 32) || (bytes[17] & 192) != 0 ||
            (attributes != 0 && (depth != 32 || attributes != 8))) return INVALID;
        image->width = le16(bytes + 12);
        image->height = le16(bytes + 14);
        image->channels = depth / 8;
        image->origin = bytes[17] & 48;
        image->tga = true;
        image->alpha = attributes == 8;
        if (image->width == 0 || image->height == 0) return INVALID;
        uint8_t id[255];
        status = read_all(fd, id, bytes[0]);
        if (status != OK) return status;
    }
    return image->width != 0 && image->height != 0 ? OK : INVALID;
}

static bool write_header(const struct Image *image) {
    if (image->tga) {
        uint8_t h[18] = {
            [2] = 2, [12] = (uint8_t)image->width, [13] = (uint8_t)(image->width >> 8),
            [14] = (uint8_t)image->height, [15] = (uint8_t)(image->height >> 8),
            [16] = (uint8_t)(image->channels * 8),
            [17] = (uint8_t)(image->origin | (image->channels == 4 ? 8 : 0)),
        };
        return write_all(h, sizeof h);
    }
    char h[64];
    int size = snprintf(h, sizeof h, "P6\n%u %u\n255\n", image->width, image->height);
    return size > 0 && (size_t)size < sizeof h && write_all(h, (size_t)size);
}

static int trailer(int fd, bool tga) {
    static const uint8_t empty_footer[26] = "\0\0\0\0\0\0\0\0TRUEVISION-XFILE.";
    uint8_t bytes[26];
    ssize_t count = read_some(fd, bytes, 1);
    if (count <= 0) return count == 0 ? OK : IO;
    if (!tga) return INVALID;
    int status = read_all(fd, bytes + 1, sizeof bytes - 1);
    if (status != OK) return status;
    if (memcmp(bytes, empty_footer, sizeof bytes) != 0) return INVALID;
    count = read_some(fd, bytes, 1);
    return count == 0 ? OK : count < 0 ? IO : INVALID;
}

static void unpack_reference(struct Tile *tile, size_t n, const struct Image *image) {
    if (!image->tga) {
        for (size_t i = 0; i < n; ++i) {
            tile->r[i] = tile->input[3 * i];
            tile->g[i] = tile->input[3 * i + 1];
            tile->b[i] = tile->input[3 * i + 2];
        }
    } else if (image->channels == 4) {
        for (size_t i = 0; i < n; ++i) {
            tile->r[i] = tile->input[4 * i + 2];
            tile->g[i] = tile->input[4 * i + 1];
            tile->b[i] = tile->input[4 * i];
            tile->a[i] = tile->input[4 * i + 3];
        }
    } else {
        for (size_t i = 0; i < n; ++i) {
            tile->r[i] = tile->input[3 * i + 2];
            tile->g[i] = tile->input[3 * i + 1];
            tile->b[i] = tile->input[3 * i];
        }
    }
}

static void transform_reference(struct Tile *tile, size_t n, bool alpha, bool gray) {
    for (size_t i = 0; i < n; ++i) {
        float r = tile->r[i] * 1.25f - 16.0f;
        float g = tile->g[i] * 1.25f - 16.0f;
        float b = tile->b[i] * 1.25f - 16.0f;
        if (alpha) {
            float opacity = tile->a[i] * (1.0f / 255.0f);
            float inverse = 1.0f - opacity;
            r = r * opacity + 32.0f * inverse;
            g = g * opacity + 64.0f * inverse;
            b = b * opacity + 96.0f * inverse;
        }
        if (gray) r = g = b = (r * (77.0f / 256.0f) + g * (150.0f / 256.0f)) + b * (29.0f / 256.0f);
        tile->r[i] = r;
        tile->g[i] = g;
        tile->b[i] = b;
    }
}

static uint8_t quantize(float x) {
    if (x < 0.0f) x = 0.0f;
    if (x > 255.0f) x = 255.0f;
    return (uint8_t)x;
}

static void pack_reference(struct Tile *tile, size_t n, const struct Image *image, struct Stats *stats) {
    uint64_t sum = 0;
    unsigned peak = stats->peak;
    for (size_t i = 0; i < n; ++i) {
        unsigned r = quantize(tile->r[i]), g = quantize(tile->g[i]), b = quantize(tile->b[i]);
        unsigned light = (77u * r + 150u * g + 29u * b + 128u) / 256u;
        sum += light;
        if (peak < light) peak = light;
        if (image->channels == 4) {
            tile->bg[i] = (uint16_t)(b | g << 8);
            tile->ra[i] = (uint16_t)(r | 0xff00u);
        } else {
            uint8_t *out = &tile->output[3 * i];
            out[0] = (uint8_t)(image->tga ? b : r);
            out[1] = (uint8_t)g;
            out[2] = (uint8_t)(image->tga ? r : b);
        }
    }
    if (image->channels == 4) {
        for (size_t i = 0; i < n; ++i) {
            uint16_t bg = tile->bg[i], ra = tile->ra[i];
            tile->output[4 * i] = (uint8_t)bg;
            tile->output[4 * i + 1] = (uint8_t)(bg >> 8);
            tile->output[4 * i + 2] = (uint8_t)ra;
            tile->output[4 * i + 3] = (uint8_t)(ra >> 8);
        }
    }
    stats->count += n;
    stats->sum += sum;
    stats->peak = peak;
}

static int filter(int fd, const struct Image *image, bool gray, struct Stats *stats) {
    if (!write_header(image)) return IO;
    struct Tile tile;
    for (size_t row = 0; row < image->height; ++row) {
        for (size_t x = 0; x < image->width;) {
            size_t pixels = image->width - x;
            if (pixels > TILE) pixels = TILE;
            size_t bytes = pixels * image->channels;
            int status = read_all(fd, tile.input, bytes);
            if (status != OK) return status;
            unpack_reference(&tile, pixels, image);
            transform_reference(&tile, pixels, image->alpha, gray);
            pack_reference(&tile, pixels, image, stats);
            if (!write_all(tile.output, bytes)) return IO;
            x += pixels;
        }
    }
    return trailer(fd, image->tga);
}

int main(int argc, char **argv) {
    if (argc < 2 || argc > 3 || !argv[1][0] ||
        (argc == 3 && strcmp(argv[2], "color") != 0 && strcmp(argv[2], "gray") != 0)) {
        fputs("usage: sc_img INPUT [color|gray]\n", stderr);
        return 2;
    }
    int fd = open(argv[1], O_RDONLY);
    if (fd < 0) {
        fputs("sc_img: cannot open input\n", stderr);
        return 3;
    }
    struct Image image = {};
    struct Stats stats = {};
    int status = header(fd, &image);
    if (status == OK) status = filter(fd, &image, argc == 3 && strcmp(argv[2], "gray") == 0, &stats);
    int closed = close(fd);
    if (status == INVALID) {
        fputs("sc_img: invalid or unsupported image\n", stderr);
        return 4;
    }
    if (status != OK || closed != 0) {
        fputs("sc_img: I/O error\n", stderr);
        return 3;
    }
    fprintf(stderr, "pixels=%" PRIu64 " peak=%u luma_sum=%" PRIu64 "\n", stats.count, stats.peak, stats.sum);
    return 0;
}

#include "img.h"

int img_read_exact(int fd, uint8_t[_Slice] dst) {
    size_t offset = 0;
    while (offset < dst.len) {
        uint8_t[_Slice] rest = dst[offset..dst.len];
        size_t length = rest.len;
        int64_t count = sc_read_fd(fd, &rest[0], length);
        if (count < 0 || (uint64_t)count > rest.len) return IMG_IO;
        if (count == 0) return IMG_INVALID;
        offset += (size_t)count;
    }
    return IMG_OK;
}

bool img_write_exact(const char[_Slice] src) {
    size_t offset = 0;
    while (offset < src.len) {
        const char[_Slice] rest = src[offset..src.len];
        int64_t count = sc_write_stdout(&rest[0], rest.len);
        if (count <= 0 || (uint64_t)count > rest.len) return false;
        offset += (size_t)count;
    }
    return true;
}

static int filter(int fd, const struct ImgInfo *info, int mode, struct ImgStats *stats) {
    if (!img_write_header(info)) return IMG_IO;
    arena Scratch {
        struct ImgTile *tile = arena_alloc(Scratch, struct ImgTile);
        struct ImgBytes *bytes = arena_alloc(Scratch, struct ImgBytes);
        for (size_t row = 0; row < info->height; ++row) {
            size_t left = info->width;
            while (left != 0) {
                size_t pixels = left < IMG_TILE_PIXELS ? left : IMG_TILE_PIXELS;
                size_t length = pixels * info->channels;
                int status = img_read_exact(fd, bytes->input[0..length]);
                if (status != IMG_OK) return status;
                img_unpack(tile, bytes->input[0..length], pixels, info);
                img_transform(tile, pixels, info->alpha, mode);
                img_pack(tile, bytes->output[0..length], pixels, info, stats);
                if (!img_write_exact(bytes->output[0..length])) return IMG_IO;
                left -= pixels;
            }
        }
    }
    return img_read_trailer(fd, info->tga);
}

static void report_number(uint64_t value) {
    char digits[20] = {};
    size_t n = img_decimal(digits[0..20], value);
    if (n != 0 && n <= sizeof(digits)) sc_write_stderr(&digits[0], n);
}

static int usage(void) {
    sc_write_stderr("usage: sc_img INPUT [color|gray]\n", 33);
    return 2;
}

int main(int argc, char *argv[]) {
    if (argc < 2 || argc > 3) return usage();
    if (sc_strlen(argv[1]) == 0) return usage();
    int mode = IMG_COLOR;
    if (argc == 3) {
        if (sc_str_eq(argv[2], "gray")) mode = IMG_GRAY;
        else if (!sc_str_eq(argv[2], "color")) return usage();
    }

    int fd = sc_open_read(argv[1]);
    if (fd < 0) {
        sc_write_stderr("sc_img: cannot open input\n", 26);
        return 3;
    }
    struct ImgInfo info = {};
    struct ImgStats stats = {};
    int status = img_read_header(fd, &info);
    if (status == IMG_OK) status = filter(fd, &info, mode, &stats);
    int closed = sc_close_fd(fd);
    if (status == IMG_INVALID) {
        sc_write_stderr("sc_img: invalid or unsupported image\n", 37);
        return 4;
    }
    if (status != IMG_OK || closed != 0) {
        sc_write_stderr("sc_img: I/O error\n", 18);
        return 3;
    }

    sc_write_stderr("pixels=", 7);
    report_number(stats.pixels);
    sc_write_stderr(" peak=", 6);
    report_number(stats.peak);
    sc_write_stderr(" luma_sum=", 10);
    report_number(stats.luma_sum);
    sc_write_stderr("\n", 1);
    return 0;
}

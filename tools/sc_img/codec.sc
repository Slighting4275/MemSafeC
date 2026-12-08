#include "img.h"

static bool space(uint8_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

static int ppm_comment(int fd) {
    uint8_t c = 0;
    do {
        int64_t size = sc_read_fd(fd, &c, 1);
        if (size < 0) return IMG_IO;
        if (size != 1) return IMG_INVALID;
    } while (c != '\n' && c != '\r');
    return IMG_OK;
}

static int ppm_number(int fd, size_t *value, bool last) {
    uint8_t c = 0;
    for (;;) {
        int64_t size = sc_read_fd(fd, &c, 1);
        if (size < 0) return IMG_IO;
        if (size != 1) return IMG_INVALID;
        if (c == '#') {
            int status = ppm_comment(fd);
            if (status != IMG_OK) return status;
        } else if (!space(c)) break;
    }
    if (c < '0' || c > '9') return IMG_INVALID;
    size_t number = 0;
    do {
        number = number * 10 + (size_t)(c - '0');
        if (number > 65535) return IMG_INVALID;
        int64_t size = sc_read_fd(fd, &c, 1);
        if (size < 0) return IMG_IO;
        if (size != 1) return IMG_INVALID;
    } while (c >= '0' && c <= '9');
    if (!last && c == '#') {
        int status = ppm_comment(fd);
        if (status != IMG_OK) return status;
    } else if (!space(c)) return IMG_INVALID;
    *value = number;
    return IMG_OK;
}

static int read_ppm(int fd, struct ImgInfo *info) {
    uint8_t separator = 0;
    int64_t size = sc_read_fd(fd, &separator, 1);
    if (size < 0) return IMG_IO;
    if (size != 1 || !space(separator)) return IMG_INVALID;
    size_t maximum = 0;
    int status = ppm_number(fd, &info->width, false);
    if (status != IMG_OK) return status;
    status = ppm_number(fd, &info->height, false);
    if (status != IMG_OK) return status;
    status = ppm_number(fd, &maximum, true);
    if (status != IMG_OK) return status;
    if (maximum != 255 || info->width == 0 || info->height == 0) return IMG_INVALID;
    info->channels = 3;
    return IMG_OK;
}

static int read_tga(int fd, uint8_t[_Slice] header, struct ImgInfo *info) {
    if (header[1] != 0) return IMG_INVALID;
    int status = img_read_exact(fd, header[2..18]);
    if (status != IMG_OK) return status;
    if (header[2] != 2 || (header[16] != 24 && header[16] != 32) || (header[17] & 192) != 0)
        return IMG_INVALID;
    uint8_t attributes = (uint8_t)(header[17] & 15);
    if (attributes != 0 && (header[16] != 32 || attributes != 8)) return IMG_INVALID;
    info->width = (size_t)header[12] + (size_t)header[13] * 256;
    info->height = (size_t)header[14] + (size_t)header[15] * 256;
    if (info->width == 0 || info->height == 0) return IMG_INVALID;
    info->channels = (size_t)header[16] / 8;
    info->origin = (uint8_t)(header[17] & 48);
    info->alpha = attributes == 8;
    info->tga = true;
    uint8_t id[255] = {};
    size_t id_length = header[0];
    return img_read_exact(fd, id[0..id_length]);
}

int img_read_header(int fd, struct ImgInfo *info) {
    uint8_t header[18] = {};
    int status = img_read_exact(fd, header[0..2]);
    if (status != IMG_OK) return status;
    if (header[0] == 'P' && header[1] == '6') return read_ppm(fd, info);
    return read_tga(fd, header[0..18], info);
}

size_t img_decimal(char[_Slice] dst, uint64_t value) {
    char reverse[20] = {};
    size_t n = 0;
    do {
        reverse[n] = (char)('0' + value % 10);
        ++n;
        value /= 10;
    } while (value != 0 && n < 20);
    if (dst.len < n) return 0;
    for (size_t i = 0; i < n; ++i) dst[i] = reverse[n - i - 1];
    return n;
}

bool img_write_header(const struct ImgInfo *info) {
    if (info->tga) {
        char header[18] = {};
        header[2] = 2;
        header[12] = (char)(uint8_t)info->width;
        header[13] = (char)(uint8_t)(info->width >> 8);
        header[14] = (char)(uint8_t)info->height;
        header[15] = (char)(uint8_t)(info->height >> 8);
        header[16] = (char)(info->channels * 8);
        header[17] = (char)(info->origin | (info->channels == 4 ? 8 : 0));
        return img_write_exact(header[0..18]);
    }
    char header[64] = {'P', '6', '\n'};
    size_t cursor = 3;
    cursor += img_decimal(header[cursor..64], info->width);
    header[cursor++] = ' ';
    cursor += img_decimal(header[cursor..64], info->height);
    header[cursor++] = '\n';
    header[cursor++] = '2';
    header[cursor++] = '5';
    header[cursor++] = '5';
    header[cursor++] = '\n';
    return img_write_exact(header[0..cursor]);
}

int img_read_trailer(int fd, bool tga) {
    uint8_t footer[26] = {};
    int64_t size = sc_read_fd(fd, &footer[0], 1);
    if (size < 0) return IMG_IO;
    if (size == 0) return IMG_OK;
    if (!tga || size != 1) return IMG_INVALID;
    int status = img_read_exact(fd, footer[1..26]);
    if (status != IMG_OK) return status;
    const uint8_t signature[18] = {'T','R','U','E','V','I','S','I','O','N','-','X','F','I','L','E','.',0};
    for (size_t i = 0; i < 8; ++i) if (footer[i] != 0) return IMG_INVALID;
    for (size_t i = 0; i < 18; ++i) if (footer[i + 8] != signature[i]) return IMG_INVALID;
    uint8_t extra = 0;
    size = sc_read_fd(fd, &extra, 1);
    if (size < 0) return IMG_IO;
    return size == 0 ? IMG_OK : IMG_INVALID;
}

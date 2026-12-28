#ifndef SC_IMG_H
#define SC_IMG_H

#include <stddef.h>
#include <stdint.h>

#define IMG_TILE_PIXELS 1024
#define IMG_TILE_BYTES 4096

enum ImgStatus { IMG_OK, IMG_IO, IMG_INVALID };
enum ImgMode { IMG_COLOR, IMG_GRAY };

struct ImgInfo {
    size_t width;
    size_t height;
    size_t channels;
    bool tga;
    bool alpha;
    uint8_t origin;
};

/* The bytes read and written are kept apart from the tile, which the pixel
 * functions change through a mutable pointer. */
struct ImgBytes {
    uint8_t input[IMG_TILE_BYTES];
    char output[IMG_TILE_BYTES];
};

struct ImgTile {
    float red[IMG_TILE_PIXELS];
    float green[IMG_TILE_PIXELS];
    float blue[IMG_TILE_PIXELS];
    float alpha[IMG_TILE_PIXELS];
    int16_t bg[IMG_TILE_PIXELS];
    int16_t ra[IMG_TILE_PIXELS];
};

struct ImgStats {
    uint64_t pixels;
    uint64_t luma_sum;
    uint32_t peak;
};

int img_read_exact(int fd, uint8_t[_Slice] dst);
bool img_write_exact(const char[_Slice] src);
size_t img_decimal(char[_Slice] dst, uint64_t value);
int img_read_header(int fd, struct ImgInfo *info);
bool img_write_header(const struct ImgInfo *info);
int img_read_trailer(int fd, bool tga);
void img_unpack(struct ImgTile *tile, const uint8_t[_Slice] input, size_t pixels, const struct ImgInfo *info);
void img_transform(struct ImgTile *tile, size_t pixels, bool alpha, int mode);
void img_pack(struct ImgTile *tile, char[_Slice] output, size_t pixels, const struct ImgInfo *info,
              struct ImgStats *stats);

#endif

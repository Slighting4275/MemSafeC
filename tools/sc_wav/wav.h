#ifndef SC_WAV_H
#define SC_WAV_H

#include <stddef.h>
#include <stdint.h>

#define WAV_BLOCK_FRAMES 1024
#define WAV_BLOCK_BYTES 4096

enum WaveStatus { WAV_OK, WAV_IO_ERROR, WAV_INVALID };
enum WaveGain { WAV_HALF, WAV_UNITY, WAV_DOUBLE };

struct WaveInput {
    uint32_t sample_rate;
    uint32_t data_bytes;
    uint32_t after_data;
    uint32_t channels;
};

struct WaveChannel {
    float[_Slice] scaled;
    int32_t[_Slice] pcm;
};

struct WaveBlock {
    struct WaveChannel left;
    struct WaveChannel right;
};

struct ChannelReport {
    uint32_t peak;
    uint64_t squares;
};

struct WaveReport {
    uint64_t frames;
    struct ChannelReport left;
    struct ChannelReport right;
};

struct WaveInputBytes { uint8_t data[WAV_BLOCK_BYTES]; };
struct WaveOutputBytes { char data[WAV_BLOCK_BYTES]; };

int wav_read_exact(int fd, struct WaveInputBytes *dst, size_t length);
bool wav_write_exact(const struct WaveOutputBytes *src, size_t length);

int wav_read_header(int fd, struct WaveInput *input);
int wav_read_trailer(int fd, uint32_t remaining);
bool wav_write_header(const struct WaveInput *input);

struct WaveChannel wav_channel(float[_Slice] scaled, int32_t[_Slice] pcm, size_t frames);
void wav_process_block(const uint8_t[_Slice] bytes, char[_Slice] output, struct WaveBlock *block, bool stereo,
                       int gain, struct WaveReport *report);

#endif

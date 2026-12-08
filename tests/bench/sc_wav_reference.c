#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { BLOCK_FRAMES = 1024, BLOCK_BYTES = BLOCK_FRAMES * 4, WAV_HEADER_BYTES = 44 };
enum Status { OK, IO_ERROR, INVALID };

struct Wave {
    uint32_t rate, channels, data_bytes, trailing_bytes;
};

struct Chunk {
    uint8_t tag[4];
    uint32_t size;
};

struct ChannelMetrics {
    uint32_t peak;
    uint64_t squares;
};

struct Metrics {
    uint64_t frames;
    struct ChannelMetrics channels[2];
};

static enum Status read_exact(int fd, uint8_t *bytes, size_t size) {
    while (size != 0) {
        ssize_t n = read(fd, bytes, size);
        if (n < 0) return IO_ERROR;
        if (n == 0) return INVALID;
        bytes += n;
        size -= (size_t)n;
    }
    return OK;
}

static enum Status write_exact(const uint8_t *bytes, size_t size) {
    while (size != 0) {
        ssize_t n = write(STDOUT_FILENO, bytes, size);
        if (n <= 0) return IO_ERROR;
        bytes += n;
        size -= (size_t)n;
    }
    return OK;
}

static uint32_t little16(const uint8_t *bytes) {
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8;
}

static uint32_t little32(const uint8_t *bytes) {
    return little16(bytes) | little16(bytes + 2) << 16;
}

static void put32(uint8_t *bytes, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes[i] = (uint8_t)(value >> (8 * i));
}

static enum Status skip(int fd, uint32_t size) {
    uint8_t bytes[BLOCK_BYTES];
    while (size != 0) {
        size_t count = size < sizeof(bytes) ? size : sizeof(bytes);
        enum Status status = read_exact(fd, bytes, count);
        if (status != OK) return status;
        size -= (uint32_t)count;
    }
    return OK;
}

static enum Status next_chunk(int fd, uint32_t *remaining, struct Chunk *chunk) {
    uint8_t header[8];
    if (*remaining < sizeof(header)) return INVALID;
    enum Status status = read_exact(fd, header, sizeof(header));
    if (status != OK) return status;
    memcpy(chunk->tag, header, sizeof(chunk->tag));
    chunk->size = little32(header + 4);
    uint64_t span = 8u + (uint64_t)chunk->size + (chunk->size & 1u);
    if (span > *remaining) return INVALID;
    *remaining -= (uint32_t)span;
    return OK;
}

static enum Status parse_format(int fd, uint32_t size, struct Wave *wave) {
    uint8_t format[16];
    if (size < sizeof(format) || size == 17) return INVALID;
    enum Status status = read_exact(fd, format, sizeof(format));
    if (status != OK) return status;

    uint32_t channels = little16(format + 2);
    uint32_t rate = little32(format + 4);
    uint32_t stride = 2 * channels;
    if (little16(format) != 1 || (channels != 1 && channels != 2) ||
        rate == 0 || little16(format + 14) != 16 ||
        little16(format + 12) != stride || little32(format + 8) != (uint64_t)rate * stride) {
        return INVALID;
    }
    wave->channels = channels;
    wave->rate = rate;
    if (size == sizeof(format)) return OK;

    uint8_t extension[2];
    status = read_exact(fd, extension, sizeof(extension));
    if (status != OK) return status;
    uint32_t rest = size - 18;
    if (little16(extension) != rest) return INVALID;
    return skip(fd, rest + (size & 1u));
}

static enum Status parse_header(int fd, struct Wave *wave) {
    uint8_t riff[12];
    enum Status status = read_exact(fd, riff, sizeof(riff));
    if (status != OK) return status;
    uint32_t size = little32(riff + 4);
    if (size < 4 || memcmp(riff, "RIFF", 4) != 0 || memcmp(riff + 8, "WAVE", 4) != 0) return INVALID;

    uint32_t remaining = size - 4;
    while (remaining != 0) {
        struct Chunk chunk;
        status = next_chunk(fd, &remaining, &chunk);
        if (status != OK) return status;
        if (memcmp(chunk.tag, "data", 4) == 0) {
            if (wave->channels == 0 || chunk.size % (2 * wave->channels) != 0 ||
                chunk.size > UINT32_MAX - 36) return INVALID;
            wave->data_bytes = chunk.size;
            wave->trailing_bytes = remaining;
            return OK;
        }
        if (memcmp(chunk.tag, "fmt ", 4) == 0) {
            if (wave->channels != 0) return INVALID;
            status = parse_format(fd, chunk.size, wave);
        } else {
            status = skip(fd, chunk.size + (chunk.size & 1u));
        }
        if (status != OK) return status;
    }
    return INVALID;
}

static enum Status validate_trailer(int fd, uint32_t remaining) {
    while (remaining != 0) {
        struct Chunk chunk;
        enum Status status = next_chunk(fd, &remaining, &chunk);
        if (status != OK) return status;
        if (memcmp(chunk.tag, "data", 4) == 0 || memcmp(chunk.tag, "fmt ", 4) == 0) return INVALID;
        status = skip(fd, chunk.size + (chunk.size & 1u));
        if (status != OK) return status;
    }
    uint8_t byte;
    ssize_t n = read(fd, &byte, 1);
    return n < 0 ? IO_ERROR : n == 0 ? OK : INVALID;
}

static enum Status write_header(const struct Wave *wave) {
    uint8_t header[WAV_HEADER_BYTES] = {
        'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E',
        'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0,
    };
    header[22] = (uint8_t)wave->channels;
    header[32] = (uint8_t)(2 * wave->channels);
    put32(header + 4, 36 + wave->data_bytes);
    put32(header + 24, wave->rate);
    put32(header + 28, wave->rate * header[32]);
    put32(header + 40, wave->data_bytes);
    return write_exact(header, sizeof(header));
}

static float read_sample(const uint8_t *bytes) {
    uint32_t bits = little16(bytes);
    return (float)(bits >= 32768 ? (int32_t)bits - 65536 : (int32_t)bits);
}

static void store_sample(uint8_t *bytes, int32_t sample) {
    uint16_t bits = (uint16_t)sample;
    bytes[0] = (uint8_t)bits;
    bytes[1] = (uint8_t)(bits >> 8);
}

static void filter_channel(float *samples, int32_t *pcm, size_t frames, float gain,
                           struct ChannelMetrics *metrics) {
    if (gain != 1.0f) {
        for (size_t i = 0; i < frames; ++i) samples[i] *= gain;
    }
    uint32_t peak = metrics->peak;
    for (size_t i = 0; i < frames; ++i) {
        float value = samples[i];
        if (value < -32768.0f) value = -32768.0f;
        if (value > 32767.0f) value = 32767.0f;
        int32_t sample = (int32_t)value;
        pcm[i] = sample;
        uint32_t magnitude = (uint32_t)(sample < 0 ? -sample : sample);
        if (magnitude > peak) peak = magnitude;
    }
    uint64_t squares = 0;
    for (size_t i = 0; i < frames; ++i) squares += (uint64_t)((int64_t)pcm[i] * pcm[i]);
    metrics->peak = peak;
    metrics->squares += squares;
}

static enum Status process(int fd, const struct Wave *wave, float gain, struct Metrics *metrics) {
    enum Status status = write_header(wave);
    if (status != OK) return status;
    size_t stride = 2 * wave->channels;
    size_t capacity = stride * BLOCK_FRAMES;
    bool stereo = wave->channels == 2;
    uint8_t bytes[BLOCK_BYTES];
    float left[BLOCK_FRAMES], right[BLOCK_FRAMES];
    int32_t left_pcm[BLOCK_FRAMES], right_pcm[BLOCK_FRAMES];
    for (uint32_t remaining = wave->data_bytes; remaining != 0;) {
        size_t size = remaining < capacity ? remaining : capacity;
        status = read_exact(fd, bytes, size);
        if (status != OK) return status;
        size_t frames = size / stride;
        for (size_t i = 0; i < frames; ++i) {
            left[i] = read_sample(bytes + i * stride);
            if (stereo) right[i] = read_sample(bytes + i * stride + 2);
        }
        filter_channel(left, left_pcm, frames, gain, &metrics->channels[0]);
        if (stereo) filter_channel(right, right_pcm, frames, gain, &metrics->channels[1]);
        for (size_t i = 0; i < frames; ++i) {
            store_sample(bytes + i * stride, left_pcm[i]);
            if (stereo) store_sample(bytes + i * stride + 2, right_pcm[i]);
        }
        status = write_exact(bytes, size);
        if (status != OK) return status;
        metrics->frames += frames;
        remaining -= (uint32_t)size;
    }
    return validate_trailer(fd, wave->trailing_bytes);
}

static int usage(void) {
    fputs("usage: sc_wav INPUT [half|unity|double]\n", stderr);
    return 2;
}

int main(int argc, char **argv) {
    if (argc < 2 || argc > 3 || argv[1][0] == '\0') return usage();
    float gain = 1.0f;
    if (argc == 3) {
        if (strcmp(argv[2], "half") == 0) gain = 0.5f;
        else if (strcmp(argv[2], "double") == 0) gain = 2.0f;
        else if (strcmp(argv[2], "unity") != 0) return usage();
    }
    int fd = open(argv[1], O_RDONLY);
    if (fd < 0) {
        fputs("sc_wav: cannot open input\n", stderr);
        return 3;
    }
    struct Wave wave = {0};
    struct Metrics metrics = {0};
    enum Status status = parse_header(fd, &wave);
    if (status == OK) status = process(fd, &wave, gain, &metrics);
    int closed = close(fd);
    if (status == INVALID) {
        fputs("sc_wav: invalid or unsupported WAV\n", stderr);
        return 4;
    }
    if (status != OK || closed != 0) {
        fputs("sc_wav: I/O error\n", stderr);
        return 3;
    }
    fprintf(stderr, "frames=%" PRIu64 "\n", metrics.frames);
    for (uint32_t c = 0; c < wave.channels; ++c) {
        fprintf(stderr, "channel %" PRIu32 " peak=%" PRIu32 " squares=%" PRIu64 "\n",
                c + 1, metrics.channels[c].peak, metrics.channels[c].squares);
    }
    return 0;
}

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HEADER = 44, BUFFER = 16384 };
static const char invalid[] = "sc_wav: invalid or unsupported WAV\n";

typedef struct Wave {
    uint8_t data[BUFFER];
    size_t size;
} Wave;

static const char *directory;

static void require(bool condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "M14a fixtures: %s\n", message);
        exit(1);
    }
}

static void put_le(uint8_t *dst, uint32_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) {
        dst[i] = (uint8_t)value;
        value >>= 8;
    }
}

static Wave wave(unsigned frames, unsigned channels) {
    unsigned bytes = frames * channels * 2;
    require(HEADER + bytes <= BUFFER, "fixture exceeds buffer");
    Wave wav = { .size = HEADER + bytes };
    memcpy(wav.data, "RIFF\0\0\0\0WAVEfmt ", 16);
    put_le(wav.data + 4, 36 + bytes, 4);
    put_le(wav.data + 16, 16, 4);
    put_le(wav.data + 20, 1, 2);
    put_le(wav.data + 22, channels, 2);
    put_le(wav.data + 24, 44100, 4);
    put_le(wav.data + 28, 44100 * channels * 2, 4);
    put_le(wav.data + 32, channels * 2, 2);
    put_le(wav.data + 34, 16, 2);
    memcpy(wav.data + 36, "data", 4);
    put_le(wav.data + 40, bytes, 4);
    return wav;
}

static void insert(Wave *wav, size_t at, const uint8_t *data, size_t size) {
    require(at <= wav->size && size <= sizeof(wav->data) - wav->size, "bad chunk insertion");
    memmove(wav->data + at + size, wav->data + at, wav->size - at);
    memcpy(wav->data + at, data, size);
    wav->size += size;
    put_le(wav->data + 4, (uint32_t)(wav->size - 8), 4);
}

static void save(const char *name, const char *ext, const void *data, size_t size) {
    char path[256];
    int length = snprintf(path, sizeof(path), "%s/%s.%s", directory, name, ext);
    require(length > 0 && (size_t)length < sizeof(path), "path exceeds buffer");
    FILE *file = fopen(path, "wb");
    require(file != nullptr, path);
    require(fwrite(data, 1, size, file) == size && fclose(file) == 0, path);
}

static void fixture(const char *name, const char *gain, int status, const Wave *input,
                    const Wave *output, size_t bytes, const char *report) {
    save(name, "in", input->data, input->size);
    save(name, "stdout", output->data, bytes);
    save(name, "stderr", report, strlen(report));
    printf("%s %s %d\n", name, gain, status);
}

static int sample_at(unsigned frame, unsigned channel) {
    static const int edge[] = {-32768, 32767, -32767, 16384, -16385, -16384, -3, -1, 0, 1, 3, 16383};
    if (frame % 32 < 12) return edge[(frame + channel * 5) % 12];
    return (int)((frame * 1987 + channel * 37) & 65535U) - 32768;
}

static void valid(const char *name, unsigned frames, unsigned channels, int gain, bool ancillary) {
    Wave in = wave(frames, channels);
    Wave out = in;
    uint64_t sum[2] = {};
    int peak[2] = {};
    for (unsigned f = 0; f < frames; ++f) {
        for (unsigned c = 0; c < channels; ++c) {
            int sample = sample_at(f, c);
            size_t offset = HEADER + (f * channels + c) * 2;
            put_le(in.data + offset, (uint16_t)sample, 2);
            int expected = gain == 0 ? sample / 2 : sample * gain;
            if (expected > 32767) expected = 32767;
            if (expected < -32768) expected = -32768;
            put_le(out.data + offset, (uint16_t)expected, 2);
            int magnitude = abs(expected);
            if (magnitude > peak[c]) peak[c] = magnitude;
            sum[c] += (uint64_t)expected * (uint64_t)expected;
        }
    }
    if (ancillary) {
        static const uint8_t extension[2] = {};
        static const uint8_t odd[] = {'J', 'U', 'N', 'K', 3, 0, 0, 0, 4, 5, 6, 0};
        insert(&in, 36, extension, sizeof(extension));
        put_le(in.data + 16, 18, 4);
        insert(&in, 12, odd, sizeof(odd));
        insert(&in, in.size, odd, sizeof(odd));
    }

    char report[192];
    int length = snprintf(report, sizeof(report), "frames=%u\nchannel 1 peak=%d squares=%" PRIu64 "\n",
                          frames, peak[0], sum[0]);
    require(length > 0 && (size_t)length < sizeof(report), "bad mono report");
    if (channels == 2) {
        int tail = snprintf(report + length, sizeof(report) - (size_t)length,
                            "channel 2 peak=%d squares=%" PRIu64 "\n", peak[1], sum[1]);
        require(tail > 0 && (size_t)tail < sizeof(report) - (size_t)length, "bad stereo report");
    }
    const char *mode = gain == 0 ? "half" : gain == 2 ? "double" : ancillary ? "unity" : "default";
    fixture(name, mode, 0, &in, &out, out.size, report);
}

static void bad_field(const char *name, size_t pos, uint32_t value, unsigned width) {
    Wave wav = wave(4, 2);
    put_le(wav.data + pos, value, width);
    fixture(name, "unity", 4, &wav, &wav, 0, invalid);
}

static void malformed(void) {
    bad_field("bad-riff", 0, 'R' | ('I' << 8) | ('F' << 16) | ('X' << 24), 4);
    bad_field("bad-wave", 8, 'X', 1);
    bad_field("missing-fmt", 12, 'X', 1);
    bad_field("fmt-too-short", 16, 14, 4);
    bad_field("unsupported-encoding", 20, 3, 2);
    bad_field("unsupported-channels", 22, 3, 2);
    bad_field("zero-rate", 24, 0, 4);
    bad_field("invalid-byte-rate", 28, 1, 4);
    bad_field("bad-frame-size", 32, 3, 2);
    bad_field("unsupported-bits", 34, 24, 2);
    bad_field("missing-data", 36, 'X', 1);
    bad_field("incomplete-frame", 40, 15, 4);
    bad_field("chunk-length-overflow", 40, UINT32_MAX, 4);

    Wave canonical = wave(4, 2);
    Wave wav = canonical;
    wav.size = 11;
    fixture("truncated-riff", "unity", 4, &wav, &canonical, 0, invalid);
    wav.size = 19;
    fixture("truncated-chunk-header", "unity", 4, &wav, &canonical, 0, invalid);
    wav.size = 35;
    fixture("truncated-format", "unity", 4, &wav, &canonical, 0, invalid);
    wav.size = canonical.size - 1;
    fixture("truncated-samples", "unity", 4, &wav, &canonical, HEADER, invalid);

    static const uint8_t ancillary[] = {'J', 'U', 'N', 'K', 1, 0, 0, 0, 0, 0};
    wav = canonical;
    insert(&wav, wav.size, ancillary, sizeof(ancillary));
    --wav.size;
    fixture("missing-trailer-padding", "unity", 4, &wav, &canonical, canonical.size, invalid);
    wav = canonical;
    ++wav.size;
    fixture("extra-byte-after-riff", "unity", 4, &wav, &canonical, canonical.size, invalid);
    wav = canonical;
    insert(&wav, wav.size, canonical.data + 36, 8);
    fixture("duplicate-data", "unity", 4, &wav, &canonical, canonical.size, invalid);
    fixture("invalid-gain", "triple", 2, &canonical, &canonical, 0,
            "usage: sc_wav INPUT [half|unity|double]\n");
}

int main(int argc, char **argv) {
    require(argc == 2, "expected output directory");
    directory = argv[1];
    valid("empty-mono", 0, 1, 1, false);
    valid("empty-stereo", 0, 2, 1, false);
    valid("mono-half-simd-tail", 15, 1, 0, false);
    valid("mono-unity-extremes", 17, 1, 1, false);
    valid("stereo-double-clipping", 9, 2, 2, false);
    valid("stereo-double-block-tail", 1029, 2, 2, false);
    valid("mono-half-two-blocks", 2051, 1, 0, false);
    valid("stereo-unity-ancillary", 1031, 2, 1, true);
    malformed();
    return 0;
}

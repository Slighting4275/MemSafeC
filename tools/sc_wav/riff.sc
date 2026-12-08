#include "wav.h"

static bool fourcc(const uint8_t[_Slice] bytes, uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    return bytes[0] == a && bytes[1] == b && bytes[2] == c && bytes[3] == d;
}

static uint32_t read_u16(const uint8_t[_Slice] bytes, size_t pos) {
    return (uint32_t)bytes[pos] | ((uint32_t)bytes[pos + 1] << 8);
}

static uint32_t read_u32(const uint8_t[_Slice] bytes, size_t pos) {
    return read_u16(bytes, pos) | (read_u16(bytes, pos + 2) << 16);
}

static void write_u32(char[_Slice] bytes, size_t pos, uint32_t value) {
    for (size_t i = 0; i < 4; ++i) {
        bytes[pos + i] = (char)(uint8_t)value;
        value >>= 8;
    }
}

static int skip_bytes(int fd, struct WaveInputBytes *scratch, uint32_t length) {
    while (length != 0) {
        size_t count = length < sizeof(scratch->data) ? length : sizeof(scratch->data);
        int status = wav_read_exact(fd, scratch->data[0..count]);
        if (status != WAV_OK) return status;
        length -= (uint32_t)count;
    }
    return WAV_OK;
}

static int read_format(int fd, struct WaveInputBytes *scratch, uint32_t length, struct WaveInput *input) {
    if (length < 16 || length == 17) return WAV_INVALID;
    int status = wav_read_exact(fd, scratch->data[0..16]);
    if (status != WAV_OK) return status;

    const uint8_t[_Slice] format = scratch->data[0..16];
    uint32_t channels = read_u16(format, 2);
    uint32_t rate = read_u32(format, 4);
    if (read_u16(format, 0) != 1 || (channels != 1 && channels != 2) ||
        read_u16(format, 14) != 16 || rate == 0) return WAV_INVALID;

    uint32_t frame_bytes = channels * 2;
    if (read_u16(format, 12) != frame_bytes ||
        read_u32(format, 8) != (uint64_t)rate * frame_bytes) return WAV_INVALID;

    input->channels = channels;
    input->sample_rate = rate;
    if (length == 16) return WAV_OK;

    status = wav_read_exact(fd, scratch->data[0..2]);
    if (status != WAV_OK) return status;
    if (read_u16(scratch->data[0..2], 0) != length - 18) return WAV_INVALID;
    return skip_bytes(fd, scratch, length - 18 + (length & 1));
}

int wav_read_header(int fd, struct WaveInput *input) {
    struct WaveInputBytes scratch = {};
    int status = wav_read_exact(fd, scratch.data[0..12]);
    if (status != WAV_OK) return status;
    if (!fourcc(scratch.data[0..4], 'R', 'I', 'F', 'F') ||
        !fourcc(scratch.data[8..12], 'W', 'A', 'V', 'E')) return WAV_INVALID;
    uint32_t remaining = read_u32(scratch.data[0..12], 4);
    if (remaining < 4) return WAV_INVALID;
    remaining -= 4;

    while (remaining >= 8) {
        status = wav_read_exact(fd, scratch.data[0..8]);
        if (status != WAV_OK) return status;
        remaining -= 8;
        uint32_t length = read_u32(scratch.data[0..8], 4);
        uint64_t padded = (uint64_t)length + (length & 1);
        if (padded > remaining) return WAV_INVALID;
        remaining -= (uint32_t)padded;

        if (fourcc(scratch.data[0..4], 'f', 'm', 't', ' ')) {
            if (input->channels != 0) return WAV_INVALID;
            status = read_format(fd, &scratch, length, input);
        } else if (fourcc(scratch.data[0..4], 'd', 'a', 't', 'a')) {
            if (input->channels == 0 || length % (input->channels * 2) != 0 ||
                (uint64_t)length + 36 > 0xffffffffU) return WAV_INVALID;
            input->data_bytes = length;
            input->after_data = remaining;
            return WAV_OK;
        } else {
            status = skip_bytes(fd, &scratch, (uint32_t)padded);
        }
        if (status != WAV_OK) return status;
    }
    return WAV_INVALID;
}

int wav_read_trailer(int fd, uint32_t remaining) {
    struct WaveInputBytes chunk = {};
    while (remaining != 0) {
        if (remaining < 8) return WAV_INVALID;
        int status = wav_read_exact(fd, chunk.data[0..8]);
        if (status != WAV_OK) return status;
        remaining -= 8;
        uint32_t length = read_u32(chunk.data[0..8], 4);
        uint64_t padded = (uint64_t)length + (length & 1);
        if (padded > remaining || fourcc(chunk.data[0..4], 'f', 'm', 't', ' ') ||
            fourcc(chunk.data[0..4], 'd', 'a', 't', 'a')) return WAV_INVALID;
        status = skip_bytes(fd, &chunk, (uint32_t)padded);
        if (status != WAV_OK) return status;
        remaining -= (uint32_t)padded;
    }

    int64_t extra = sc_read_fd(fd, chunk.data, 1);
    if (extra < 0) return WAV_IO_ERROR;
    return extra == 0 ? WAV_OK : WAV_INVALID;
}

bool wav_write_header(const struct WaveInput *input) {
    struct WaveOutputBytes header = { .data = {
        'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E',
        'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0
    } };
    header.data[22] = (char)input->channels;
    header.data[32] = (char)(input->channels * 2);
    write_u32(header.data[0..44], 4, input->data_bytes + 36);
    write_u32(header.data[0..44], 24, input->sample_rate);
    write_u32(header.data[0..44], 28, input->sample_rate * input->channels * 2);
    write_u32(header.data[0..44], 40, input->data_bytes);
    return wav_write_exact(header.data[0..44]);
}

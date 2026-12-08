#include "wav.h"

struct WaveFloatBlock { float samples[WAV_BLOCK_FRAMES]; };
struct WavePcmBlock { int32_t samples[WAV_BLOCK_FRAMES]; };

int wav_read_exact(int fd, struct WaveInputBytes *dst, size_t length) {
    if (length > sizeof(dst->data)) return WAV_INVALID;
    size_t offset = 0;
    while (offset < length) {
        size_t remaining = length - offset;
        if (offset >= sizeof(dst->data) || remaining > sizeof(dst->data) - offset) return WAV_INVALID;
        int64_t n = sc_read_fd(fd, &dst->data[offset], remaining);
        if (n < 0 || (uint64_t)n > remaining) return WAV_IO_ERROR;
        if (n == 0) return WAV_INVALID;
        offset += (size_t)n;
    }
    return WAV_OK;
}

bool wav_write_exact(const struct WaveOutputBytes *src, size_t length) {
    if (length > sizeof(src->data)) return false;
    size_t offset = 0;
    while (offset < length) {
        size_t remaining = length - offset;
        if (offset >= sizeof(src->data) || remaining > sizeof(src->data) - offset) return false;
        int64_t n = sc_write_stdout(&src->data[offset], remaining);
        if (n <= 0 || (uint64_t)n > remaining) return false;
        offset += (size_t)n;
    }
    return true;
}

static int filter(int fd, const struct WaveInput *input, int gain,
                              struct WaveReport *report) {
    if (!wav_write_header(input)) return WAV_IO_ERROR;
    bool stereo = input->channels == 2;
    size_t frame_bytes = stereo ? 4 : 2;
    size_t block_bytes = WAV_BLOCK_FRAMES * frame_bytes;
    uint32_t remaining = input->data_bytes;

    arena Scratch {
        struct WaveInputBytes *bytes = arena_alloc(Scratch, struct WaveInputBytes);
        struct WaveOutputBytes *output = arena_alloc(Scratch, struct WaveOutputBytes);
        struct WaveFloatBlock *left_fp = arena_alloc(Scratch, struct WaveFloatBlock);
        struct WaveFloatBlock *right_fp = arena_alloc(Scratch, struct WaveFloatBlock);
        struct WavePcmBlock *left_pcm = arena_alloc(Scratch, struct WavePcmBlock);
        struct WavePcmBlock *right_pcm = arena_alloc(Scratch, struct WavePcmBlock);
        while (remaining != 0) {
            size_t count = remaining < block_bytes ? remaining : block_bytes;
            int status = wav_read_exact(fd, bytes, count);
            if (status != WAV_OK) return status;
            size_t frames = count / frame_bytes;
            struct WaveBlock block = {
                wav_channel(left_fp->samples[0..WAV_BLOCK_FRAMES],
                            left_pcm->samples[0..WAV_BLOCK_FRAMES], frames),
                wav_channel(right_fp->samples[0..WAV_BLOCK_FRAMES],
                            right_pcm->samples[0..WAV_BLOCK_FRAMES], stereo ? frames : 0)
            };
            wav_process_block(bytes->data[0..count], output->data[0..count], &block, stereo, gain, report);
            if (!wav_write_exact(output, count)) return WAV_IO_ERROR;
            remaining -= (uint32_t)count;
        }
    }
    return wav_read_trailer(fd, input->after_data);
}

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

static void print_channel(const struct ChannelReport *channel) {
    sc_write_stderr(" peak=", 6);
    report_number(channel->peak);
    sc_write_stderr(" squares=", 9);
    report_number(channel->squares);
    sc_write_stderr("\n", 1);
}

static int usage(void) {
    sc_write_stderr("usage: sc_wav INPUT [half|unity|double]\n", 40);
    return 2;
}

int main(int argc, char *argv[]) {
    if (argc < 2 || argc > 3) return usage();
    const char *path = argv[1];
    if (sc_strlen(path) == 0) return usage();
    int gain = WAV_UNITY;
    if (argc == 3) {
        const char *arg = argv[2];
        if (sc_str_eq(arg, "half")) gain = WAV_HALF;
        else if (sc_str_eq(arg, "double")) gain = WAV_DOUBLE;
        else if (!sc_str_eq(arg, "unity")) return usage();
    }

    int fd = sc_open_read(path);
    if (fd < 0) {
        sc_write_stderr("sc_wav: cannot open input\n", 26);
        return 3;
    }
    struct WaveInput input = {};
    struct WaveReport report = {};
    int status = wav_read_header(fd, &input);
    if (status == WAV_OK) status = filter(fd, &input, gain, &report);
    int closed = sc_close_fd(fd);

    if (status == WAV_INVALID) {
        sc_write_stderr("sc_wav: invalid or unsupported WAV\n", 35);
        return 4;
    }
    if (status != WAV_OK || closed != 0) {
        sc_write_stderr("sc_wav: I/O error\n", 18);
        return 3;
    }
    sc_write_stderr("frames=", 7);
    report_number(report.frames);
    sc_write_stderr("\nchannel 1", 10);
    print_channel(&report.left);
    if (input.channels == 2) {
        sc_write_stderr("channel 2", 9);
        print_channel(&report.right);
    }
    return 0;
}

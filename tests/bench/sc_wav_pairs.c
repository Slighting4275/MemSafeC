#define _GNU_SOURCE

#include "backend/sha256.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sched.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { PAIRS = 11, PCM_BYTES = 16 * 1024 * 1024, HEADER_BYTES = 44, PATH_BYTES = 256 };

typedef struct Workload {
    const char *name, *gain;
    unsigned channels;
    uint32_t frames;
    size_t size;
    char input[PATH_BYTES], golden[PATH_BYTES];
    char report[192], digest[65];
} Workload;

typedef struct Target {
    const char *name, *reference;
    bool emulate;
} Target;

typedef struct Capture {
    char wave[PATH_BYTES], report[PATH_BYTES];
} Capture;

static void require(bool condition, const char *message) {
    if (condition) return;
    fprintf(stderr, "sc_wav benchmark: %s\n", message);
    exit(1);
}

static void join(char path[PATH_BYTES], const char *directory, const char *name) {
    int length = snprintf(path, PATH_BYTES, "%s/%s", directory, name);
    require(length > 0 && length < PATH_BYTES, "path too long");
}

static void put(uint8_t *dst, uint32_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) dst[i] = (uint8_t)(value >> (8 * i));
}

static void generate(const char *directory, Workload *workload) {
    char name[48];
    snprintf(name, sizeof(name), "%s-input.wav", workload->name);
    join(workload->input, directory, name);
    snprintf(name, sizeof(name), "%s-golden.wav", workload->name);
    join(workload->golden, directory, name);

    FILE *in = fopen(workload->input, "wb");
    FILE *out = fopen(workload->golden, "wb");
    require(in != nullptr && out != nullptr, "create benchmark workload");
    unsigned stride = 2 * workload->channels;
    workload->frames = PCM_BYTES / stride + 17;
    uint32_t size = workload->frames * stride;
    workload->size = size + HEADER_BYTES;
    uint8_t header[HEADER_BYTES] = {};
    memcpy(header, "RIFF\0\0\0\0WAVEfmt ", 16);
    put(header + 4, 36 + size, 4);
    put(header + 16, 16, 4);
    put(header + 20, 1, 2);
    put(header + 22, workload->channels, 2);
    put(header + 24, 48000, 4);
    put(header + 28, 48000 * stride, 4);
    put(header + 32, stride, 2);
    put(header + 34, 16, 2);
    memcpy(header + 36, "data", 4);
    put(header + 40, size, 4);
    require(fwrite(header, 1, sizeof(header), in) == sizeof(header) &&
            fwrite(header, 1, sizeof(header), out) == sizeof(header), "write benchmark WAV headers");

    int peak[2] = {};
    uint64_t squares[2] = {};
    uint32_t random = 0x9e3779b9U;
    uint8_t input[4096], output[4096];
    uint32_t frame = 0;
    while (frame < workload->frames) {
        uint32_t count = workload->frames - frame;
        if (count > 1024) count = 1024;
        for (uint32_t i = 0; i < count; ++i) {
            for (unsigned channel = 0; channel < workload->channels; ++channel) {
                random = random * 1664525U + 1013904223U;
                int sample = (int)(random >> 16) - 32768;
                if ((i & 127U) == 0) sample = channel == 0 ? -32768 : 32767;
                size_t offset = i * stride + channel * 2;
                put(input + offset, (uint16_t)sample, 2);

                /* Use integer arithmetic as an independent oracle for the
                 * exactly representable binary32 gains of these workloads. */
                int scaled = workload->channels == 1 ? sample / 2 : sample * 2;
                if (scaled > 32767) scaled = 32767;
                if (scaled < -32768) scaled = -32768;
                int magnitude = abs(scaled);
                if (magnitude > peak[channel]) peak[channel] = magnitude;
                squares[channel] += (uint64_t)magnitude * (uint64_t)magnitude;
                put(output + offset, (uint16_t)scaled, 2);
            }
        }
        size_t block_size = count * stride;
        require(fwrite(input, 1, block_size, in) == block_size &&
                fwrite(output, 1, block_size, out) == block_size, "write benchmark PCM");
        frame += count;
    }
    require(fclose(in) == 0 && fclose(out) == 0, "close benchmark workload");
    size_t used = (size_t)snprintf(workload->report, sizeof(workload->report), "frames=%" PRIu32 "\n",
                                  workload->frames);
    require(used < sizeof(workload->report), "format frame count");
    for (unsigned c = 0; c < workload->channels; ++c) {
        int length = snprintf(workload->report + used, sizeof(workload->report) - used,
                              "channel %u peak=%d squares=%" PRIu64 "\n", c + 1, peak[c], squares[c]);
        require(length > 0 && (size_t)length < sizeof(workload->report) - used, "format channel metrics");
        used += (size_t)length;
    }
}

static void digest_wave(const char *path, uint8_t *buffer, size_t size, char hex[65]) {
    FILE *wave = fopen(path, "rb");
    require(wave != nullptr, "open WAV for SHA-256");
    require(fread(buffer, 1, size, wave) == size && fgetc(wave) == EOF && !ferror(wave) &&
            fclose(wave) == 0, "unexpected WAV output length");
    uint8_t digest[32];
    sc_sha256(buffer, size, digest);
    const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < sizeof(digest); ++i) {
        hex[2 * i] = digits[digest[i] >> 4];
        hex[2 * i + 1] = digits[digest[i] & 15];
    }
    hex[64] = '\0';
}

static uint64_t now_ns(void) {
    struct timespec current;
    require(clock_gettime(CLOCK_MONOTONIC, &current) == 0, "clock_gettime");
    return (uint64_t)current.tv_sec * 1000000000U + (uint64_t)current.tv_nsec;
}

static uint64_t timed_run(const char *binary, const Workload *workload, bool emulate, const Capture *capture) {
    int out = open(capture->wave, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    int err = open(capture->report, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    require(out >= 0 && err >= 0, "open capture files");
    uint64_t start = now_ns();
    pid_t pid = fork();
    require(pid >= 0, "fork");
    if (pid == 0) {
        if (dup2(out, STDOUT_FILENO) < 0 || dup2(err, STDERR_FILENO) < 0) _exit(126);
        close(out);
        close(err);
        if (emulate) execlp("qemu-aarch64", "qemu-aarch64", binary, workload->input, workload->gain, nullptr);
        else execl(binary, binary, workload->input, workload->gain, nullptr);
        _exit(127);
    }
    close(out);
    close(err);
    int status;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    uint64_t elapsed = now_ns() - start;
    if (waited != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "sc_wav benchmark: %s failed on %s (see %s)\n", binary, workload->name, capture->report);
        exit(1);
    }
    return elapsed;
}

static void verify(const Capture *capture, const Workload *workload, uint8_t *buffer) {
    char hex[65];
    digest_wave(capture->wave, buffer, workload->size, hex);
    if (strcmp(hex, workload->digest) != 0) {
        fprintf(stderr, "sc_wav benchmark: SHA-256 mismatch on %s: %s (expected %s)\n",
                capture->wave, hex, workload->digest);
        exit(1);
    }

    FILE *report = fopen(capture->report, "rb");
    require(report != nullptr, "open captured report");
    char text[256];
    size_t size = fread(text, 1, sizeof(text), report);
    require(!ferror(report) && fclose(report) == 0, "read captured report");
    if (size != strlen(workload->report) || memcmp(text, workload->report, size) != 0) {
        fprintf(stderr, "sc_wav benchmark: stderr metrics differ in %s\n", capture->report);
        exit(1);
    }
}

static int compare(const void *a, const void *b) {
    double left = *(const double *)a, right = *(const double *)b;
    return (left > right) - (left < right);
}

static double median(double values[PAIRS]) {
    qsort(values, PAIRS, sizeof(values[0]), compare);
    return values[PAIRS / 2];
}

static void benchmark(const char *directory, const Target *target, const Workload *workload,
                      const Capture captures[2], uint8_t *buffer, FILE *raw) {
    char bins[2][PATH_BYTES];
    join(bins[0], directory, target->reference);
    join(bins[1], directory, target->name);
    for (unsigned i = 0; i < 2; ++i) {
        (void)timed_run(bins[i], workload, target->emulate, &captures[i]);
        verify(&captures[i], workload, buffer);
    }

    /* Slot 2 reruns the plain reference as a same-binary control. */
    static const char *const first_name[] = { "plain", "native", "control" };
    double plain_ms[PAIRS], native_ms[PAIRS], ratios[PAIRS], controls[PAIRS];
    for (unsigned pair = 0; pair < PAIRS; ++pair) {
        uint64_t times[3];
        for (unsigned run = 0; run < 3; ++run) {
            unsigned slot = (pair + run) % 3, bin = slot == 1;
            times[slot] = timed_run(bins[bin], workload, target->emulate, &captures[bin]);
            verify(&captures[bin], workload, buffer);
        }
        require(times[0] != 0 && times[1] != 0 && times[2] != 0, "empty timing interval");
        plain_ms[pair] = (double)times[0] / 1e6;
        native_ms[pair] = (double)times[1] / 1e6;
        ratios[pair] = (double)times[1] / (double)times[0];
        controls[pair] = (double)times[2] / (double)times[0];
        fprintf(raw, "%s\t%s\t%u\t%s\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%s\n",
                target->name, workload->name, pair + 1, first_name[pair % 3],
                times[0], times[1], times[2], workload->digest);
        require(fflush(raw) == 0, "flush timings");
    }
    printf("%s\t%s\t%s\t%.3f\t%.3f\t%.4f\t%.4f\n", target->name, workload->name, workload->gain,
           median(plain_ms), median(native_ms), median(ratios), median(controls));
    fflush(stdout);
}

int main(int argc, char **argv) {
    require(argc == 2, "expected the benchmark directory");
    cpu_set_t cpus;
    CPU_ZERO(&cpus);
    require(sched_getaffinity(0, sizeof(cpus), &cpus) == 0 && CPU_COUNT(&cpus) == 1 &&
            CPU_ISSET(1, &cpus), "pin this process to logical CPU 1");
    const char *directory = argv[1];
    Workload workloads[] = {
        { .name = "mono", .gain = "half", .channels = 1 },
        { .name = "stereo", .gain = "double", .channels = 2 },
    };
    const Target targets[] = { {"sse2", "plain-x64", false}, {"avx2", "plain-x64", false},
                               {"neon", "plain-a64", true} };
    uint8_t *buffer = malloc(PCM_BYTES + 17 * 4 + HEADER_BYTES);
    require(buffer != nullptr, "allocate verification buffer");
    Capture captures[2];
    join(captures[0].wave, directory, "plain-output.wav");
    join(captures[1].wave, directory, "native-output.wav");
    join(captures[0].report, directory, "plain.stderr");
    join(captures[1].report, directory, "native.stderr");
    char path[PATH_BYTES];
    join(path, directory, "workloads.txt");
    FILE *manifest = fopen(path, "wb");
    require(manifest != nullptr, "open workload manifest");
    for (size_t i = 0; i < sizeof(workloads) / sizeof(workloads[0]); ++i) {
        generate(directory, &workloads[i]);
        digest_wave(workloads[i].golden, buffer, workloads[i].size, workloads[i].digest);
        fprintf(manifest, "%s %s %zu bytes %s\n%s\n", workloads[i].name, workloads[i].gain,
                workloads[i].size, workloads[i].digest, workloads[i].report);
    }
    require(fclose(manifest) == 0, "close workload manifest");

    join(path, directory, "pairs.tsv");
    FILE *raw = fopen(path, "wb");
    require(raw != nullptr, "open raw timings");
    fputs("target\tworkload\tpair\tfirst\tplain_ns\tnative_ns\tcontrol_ns\twav_sha256\n", raw);
    puts("target\tworkload\tgain\tplain_ms\tnative_ms\tmedian_native_over_plain\tmedian_control");
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        if(targets[i].emulate){fputs("UNSUPPORTED AArch64 plain C timing\n",stderr);continue;}
        for (size_t j = 0; j < sizeof(workloads) / sizeof(workloads[0]); ++j) {
            benchmark(directory, &targets[i], &workloads[j], captures, buffer, raw);
        }
    }
    require(fclose(raw) == 0, "close raw timings");
    free(buffer);
    return 0;
}

#define _POSIX_C_SOURCE 200809L
#include "filcc_workflows.h"
#include "backend/sha256.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static const char *const img_sources[] = {
    "tools/sc_img/main.sc", "tools/sc_img/codec.sc", "tools/sc_img/pixels.sc", nullptr,
};
static const char *const pixel_sources[] = { "tests/m16b/pixels.sc", "tools/sc_img/pixels.sc", nullptr };

typedef struct Raster {
    const char *name, *mode;
    unsigned width, height, channels;
    bool tga, alpha, footer;
    unsigned origin, id;
} Raster;

static void bytes(FILE *file, const void *buffer, size_t count) {
    REQUIRE(fwrite(buffer, 1, count, file) == count);
}

static void tga_header(uint8_t h[18], Raster r) {
    h[0] = (uint8_t)r.id;
    h[2] = 2;
    h[12] = (uint8_t)r.width;
    h[13] = (uint8_t)(r.width >> 8);
    h[14] = (uint8_t)r.height;
    h[15] = (uint8_t)(r.height >> 8);
    h[16] = (uint8_t)(r.channels * 8);
    h[17] = (uint8_t)(r.origin | (r.alpha ? 8 : 0));
}

static void write_raster(const char *path, Raster r) {
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr);
    if (r.tga) {
        uint8_t h[18] = {};
        tga_header(h, r);
        bytes(file, h, sizeof h);
        for (unsigned i = 0; i < r.id; ++i) REQUIRE(fputc('A' + (int)(i % 26), file) != EOF);
    } else {
        REQUIRE(fprintf(file, "P6\n# raster fixture\r\n%u\t%u # dimensions\n255\n", r.width, r.height) > 0);
    }
    uint8_t buffer[4096];
    static const uint8_t edges[] = {0, 1, 254, 255, 10, 32, 35, 128};
    size_t count = (size_t)r.width * r.height * r.channels;
    uint32_t prng = UINT32_C(0xf3ca52b9);
    for (size_t i = 0; i < count;) {
        size_t n = count - i;
        if (n > sizeof buffer) n = sizeof buffer;
        for (size_t j = 0; j < n; ++j) {
            prng = prng * UINT32_C(1664525) + UINT32_C(1013904223);
            size_t offset = (i + j) % 103;
            buffer[j] = offset < sizeof edges ? edges[offset] : (uint8_t)(prng >> 24);
        }
        bytes(file, buffer, n);
        i += n;
    }
    if (r.footer) {
        const uint8_t footer[26] = "\0\0\0\0\0\0\0\0TRUEVISION-XFILE.";
        bytes(file, footer, sizeof footer);
    }
    REQUIRE(fclose(file) == 0);
}

typedef struct ImgCase {
    const char *name, *mode;
    int status;
} ImgCase;

static void generate_cases(const char *work) {
    static const Raster images[] = {
        { .name = "ppm-1", .width = 1, .height = 1, .channels = 3 },
        { .name = "ppm-odd", .width = 7, .height = 5, .channels = 3 },
        { .name = "ppm-tiles", .width = 1025, .height = 3, .channels = 3 },
        { .name = "tga-24", .width = 17, .height = 3, .channels = 3, .origin = 16, .id = 7, .tga = true },
        { .name = "tga-32", .width = 33, .height = 2, .channels = 4, .origin = 32, .tga = true, .alpha = true },
        { .name = "tga-tiles", .width = 1027, .height = 3, .channels = 4, .origin = 32, .tga = true, .alpha = true, .footer = true },
        { .name = "tga-xrgb", .width = 5, .height = 1, .channels = 4, .tga = true, .footer = true },
    };
    Path path;
    for (size_t i = 0; i < sizeof images / sizeof images[0]; ++i) {
        path_format(path, "%s/%s.img", work, images[i].name);
        write_raster(path, images[i]);
    }
    static const struct { const char *name, *data; size_t size; } malformed[] = {
        { "empty", "", 0 },
        { "ppm-header", "P6\n1 1\n25", sizeof("P6\n1 1\n25") - 1 },
        { "ppm-max", "P6\n1 1\n256\n", sizeof("P6\n1 1\n256\n") - 1 },
        { "ppm-width-zero", "P6\n0 1\n255\n", sizeof("P6\n0 1\n255\n") - 1 },
        { "ppm-height-zero", "P6\n1 0\n255\n", sizeof("P6\n1 0\n255\n") - 1 },
        { "ppm-overflow", "P6\n1000000000000000 1\n255\n", sizeof("P6\n1000000000000000 1\n255\n") - 1 },
        { "ppm-malformed", "P6\n1 x\n255\n", sizeof("P6\n1 x\n255\n") - 1 },
        { "ppm-short-raster", "P6\n2 1\n255\n\0\1\2\3\4", sizeof("P6\n2 1\n255\n\0\1\2\3\4") - 1 },
        { "ppm-trailing", "P6\n1 1\n255\n\n#\377\0", sizeof("P6\n1 1\n255\n\n#\377\0") - 1 },
        { "ppm-raster-separator", "P6\n1 1\n255\n\n#\377", sizeof("P6\n1 1\n255\n\n#\377") - 1 },
    };
    for (size_t i = 0; i < sizeof malformed / sizeof malformed[0]; ++i) {
        path_format(path, "%s/%s.img", work, malformed[i].name);
        put_blob(path, (Blob){ (char *)malformed[i].data, malformed[i].size });
    }
    uint8_t h[44] = {};
    tga_header(h, (Raster){ .width = 1, .height = 1, .channels = 4, .alpha = true });
    path_format(path, "%s/tga-header.img", work);
    put_blob(path, (Blob){ (char *)h, 17 });
    path_format(path, "%s/tga-short-raster.img", work);
    put_blob(path, (Blob){ (char *)h, 21 });
    path_format(path, "%s/tga-footer.img", work);
    put_blob(path, (Blob){ (char *)h, sizeof h });
    h[2] = 10;
    path_format(path, "%s/tga-encoding.img", work);
    put_blob(path, (Blob){ (char *)h, 18 });
    h[2] = 2;
    h[17] = 64;
    path_format(path, "%s/tga-descriptor.img", work);
    put_blob(path, (Blob){ (char *)h, 18 });
    h[17] = 8;
    h[0] = 4;
    path_format(path, "%s/tga-short-id.img", work);
    put_blob(path, (Blob){ (char *)h, 20 });
}

static void compile_reference(const char *work, bool arm) {
    Path dest, log;
    path_format(dest, "%s/plain-%s", work, arm ? "a64" : "x64");
    bool cross = arm && !tool_available("aarch64-linux-gnu-gcc");
    const char *cc = !arm ? "gcc" : cross ? "zig" : "aarch64-linux-gnu-gcc";
    Args args = {};
    add_arg(&args, cc);
    if (cross) append_args(&args, (const char *const[]){ "cc", "-target", "aarch64-linux-musl", nullptr });
    append_args(&args, (const char *const[]){ arm ? "-static" : "-march=x86-64", "-std=c23", "-O3",
        "-ffp-contract=off", "-Wall", "-Wextra", "-Werror", "-o", dest, "tests/bench/sc_img_reference.c", nullptr });
    command_ok(args.items);
    path_format(log, "%s/plain-%s-toolchain.txt", work, arm ? "a64" : "x64");
    Blob version = command_output((const char *const[]){ cc, cross ? "version" : "--version", nullptr });
    put_blob(log, version);
    free(version.data);
}

static void digest(Blob blob, char hex[65]) {
    static const char alphabet[] = "0123456789abcdef";
    uint8_t hash[32];
    sc_sha256((const uint8_t *)blob.data, blob.size, hash);
    for (size_t i = 0; i < sizeof hash; ++i) {
        hex[2 * i] = alphabet[hash[i] >> 4];
        hex[2 * i + 1] = alphabet[hash[i] & 15];
    }
    hex[64] = '\0';
}

static void img_parity(void) {
    static const ImgCase cases[] = {
        { "ppm-1", nullptr, 0 }, { "ppm-odd", "gray", 0 }, { "ppm-tiles", "color", 0 },
        { "tga-24", "color", 0 }, { "tga-32", "gray", 0 }, { "tga-tiles", "color", 0 },
        { "tga-xrgb", nullptr, 0 }, { "ppm-raster-separator", nullptr, 0 },
        { "missing", nullptr, 3 }, { "ppm-1", "sepia", 2 }, { "empty", nullptr, 4 },
        { "ppm-header", nullptr, 4 }, { "ppm-max", nullptr, 4 }, { "ppm-width-zero", nullptr, 4 },
        { "ppm-height-zero", nullptr, 4 }, { "ppm-overflow", nullptr, 4 }, { "ppm-malformed", nullptr, 4 },
        { "ppm-short-raster", nullptr, 4 }, { "ppm-trailing", nullptr, 4 }, { "tga-header", nullptr, 4 },
        { "tga-short-raster", nullptr, 4 }, { "tga-footer", nullptr, 4 }, { "tga-encoding", nullptr, 4 },
        { "tga-descriptor", nullptr, 4 }, { "tga-short-id", nullptr, 4 },
    };
    Path work, reference, source, path;
    work_dir(work, "build/m16b", "parity");
    generate_cases(work);
    compile_reference(work, false);
    path_format(reference, "%s/plain-x64", work);
    const size_t count = sizeof cases / sizeof cases[0];
    Result expected[sizeof cases / sizeof cases[0]];
    for (size_t i = 0; i < count; ++i) {
        path_format(source, "%s/%s.img", work, cases[i].name);
        expected[i] = run_test(BACKEND_CC, reference, (const char *const[]){ source, cases[i].mode, nullptr });
        REQUIRE(expected[i].status == cases[i].status);
    }
    path_format(path, "%s/results.tsv", work);
    FILE *log = fopen(path, "w");
    REQUIRE(log != nullptr);
    fputs("backend\tfixture\tmode\texit\tstdout_sha256\n", log);
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        REQUIRE(backend_available(b));
        Path app, pixel;
        path_format(app, "%s/img-%s", work, backend_names[b]);
        path_format(pixel, "%s/pixel-%s", work, backend_names[b]);
        build_test(b, app, img_sources, nullptr);
        build_test(b, pixel, pixel_sources, nullptr);
        require_result("pixel matrix", run_test(b, pixel, nullptr), 0, "pixel matrix passed\n", nullptr);
        require_result("short packed input", run_test(b, pixel, (const char *const[]){ "u", nullptr }),
                       trap_status(b), "before\n", trap_message(b));
        require_result("short packed output", run_test(b, pixel, (const char *const[]){ "p", nullptr }),
                       trap_status(b), "before\n", trap_message(b));
        for (size_t i = 0; i < count; ++i) {
            const ImgCase *c = &cases[i];
            path_format(source, "%s/%s.img", work, c->name);
            Result actual = run_test(b, app, (const char *const[]){ source, c->mode, nullptr });
            if (actual.status != c->status || !blob_equal(actual.out, expected[i].out) || !blob_equal(actual.err, expected[i].err)) {
                fprintf(stderr, "FAIL image %s %s (exit %d, expected %d, bytes %zu, wanted %zu)\n%s",
                        backend_names[b], c->name, actual.status, c->status, actual.out.size, expected[i].out.size, actual.err.data);
                exit(1);
            }
            char hash[65];
            digest(actual.out, hash);
            fprintf(log, "%s\t%s\t%s\t%d\t%s\n", backend_names[b], c->name, c->mode == nullptr ? "default" : c->mode, actual.status, hash);
            free_result(actual);
        }
        printf("PASS [M16b] %s: %zu CLI cases, 2,176 pixel cases and two checked-access traps\n", backend_names[b], count);
    }
    for (size_t i = 0; i < count; ++i) free_result(expected[i]);
    REQUIRE(fclose(log) == 0);
    printf("sc_img parity passed %zu/%zu CLI cases. Results: %s\n", count * BACKEND_COUNT, count * BACKEND_COUNT, path);
}

enum { IMG_PAIRS = 11 };

static const Raster bench_rasters[] = {
    { .name = "ppm-color", .mode = "color", .width = 2049, .height = 2047, .channels = 3 },
    { .name = "tga-gray", .mode = "gray", .width = 2051, .height = 1537, .channels = 4, .origin = 32,
      .tga = true, .alpha = true, .footer = true },
};

typedef struct Capture {
    Path output, report;
} Capture;

typedef struct Golden {
    char hash[65];
    Blob report;
} Golden;

typedef struct ImgTarget {
    const char *name, *plain;
    TestBackend backend;
} ImgTarget;

static const ImgTarget img_targets[] = {
    { "sse2", "plain-x64", BACKEND_SSE2 },
    { "avx2", "plain-x64", BACKEND_AVX2 },
    { "neon", "plain-a64", BACKEND_NEON },
};

static uint64_t now_ns(void) {
    struct timespec time;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC, &time) == 0);
    return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

static uint64_t timed_image(const Capture *capture, const char *binary, const char *input, const char *mode, bool arm) {
    int out = open(capture->output, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int err = open(capture->report, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    REQUIRE(out >= 0 && err >= 0);
    const char *args[] = { "qemu-aarch64", binary, input, mode, nullptr };
    const char *const *run = args + (arm ? 0 : 1);
    uint64_t start = now_ns();
    pid_t child = fork();
    REQUIRE(child >= 0);
    if (child == 0) {
        if (dup2(out, STDOUT_FILENO) < 0 || dup2(err, STDERR_FILENO) < 0) _exit(126);
        close(out);
        close(err);
        execvp(run[0], (char *const *)run);
        _exit(127);
    }
    REQUIRE(close(out) == 0 && close(err) == 0);
    int status;
    pid_t waited;
    do waited = waitpid(child, &status, 0); while (waited < 0 && errno == EINTR);
    uint64_t elapsed = now_ns() - start;
    if (waited != child || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "FAIL image benchmark %s %s. See %s\n", binary, input, capture->report);
        exit(1);
    }
    return elapsed;
}

static Golden read_golden(const Capture *capture) {
    Blob output = read_file(capture->output);
    REQUIRE(output.size != 0);
    Golden golden = { .report = read_file(capture->report) };
    digest(output, golden.hash);
    free(output.data);
    return golden;
}

static Blob verify_image(const Capture *capture, const Golden *golden, bool profile) {
    Golden actual = read_golden(capture);
    REQUIRE(strcmp(actual.hash, golden->hash) == 0);
    if (profile) {
        REQUIRE(actual.report.size > golden->report.size &&
                memcmp(actual.report.data, golden->report.data, golden->report.size) == 0);
    } else REQUIRE(blob_equal(actual.report, golden->report));
    return actual.report;
}

static int cmp_double(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static double middle(double values[IMG_PAIRS]) {
    qsort(values, IMG_PAIRS, sizeof values[0], cmp_double);
    return values[IMG_PAIRS / 2];
}

static void img_bench(const char *const *baseline, size_t baseline_count) {
    REQUIRE(native_avx2());
    Path work, input, plain, native, path;
    const char *const labels[] = { "plain", baseline_count == 1 ? "baseline" : "baseline1", "baseline2" };
    work_dir(work, baseline_count == 0 ? "build/m16b" : baseline_count == 1 ? "build/m16c" : "build/m16c2", "bench");
    printf("sc_img benchmark directory: %s\n", work);
    compile_reference(work, false);
    compile_reference(work, true);
    for (size_t i = 0; i < sizeof img_targets / sizeof img_targets[0]; ++i) {
        const ImgTarget *target = &img_targets[i];
        path_format(native, "%s/%s", work, target->name);
        build_test(target->backend, native, img_sources, nullptr);
        for (size_t b = 0; b < baseline_count; ++b) {
            path_format(path, "%s/%s-%s", work, labels[b + 1], target->name);
            const char *candidate = compiler;
            compiler = baseline[b];
            build_test(target->backend, path, img_sources, nullptr);
            compiler = candidate;
        }
    }
    path_format(path, "%s/pairs.tsv", work);
    FILE *log = fopen(path, "w");
    REQUIRE(log != nullptr);
    fputs("target\tworkload\treference\tpair\tfirst\treference_ns\tnative_ns\tcontrol_ns\tsha256\n", log);
    Capture capture;
    path_format(capture.output, "%s/captured.image", work);
    path_format(capture.report, "%s/captured.stderr", work);
    puts("target\tworkload\treference\treference_ms\tnative_ms\tmedian_native_over_reference\tmedian_control");
    for (size_t w = 0; w < sizeof bench_rasters / sizeof bench_rasters[0]; ++w) {
        Raster raster = bench_rasters[w];
        path_format(input, "%s/%s.img", work, raster.name);
        write_raster(input, raster);
        path_format(plain, "%s/plain-x64", work);
        (void)timed_image(&capture, plain, input, raster.mode, false);
        Golden golden = read_golden(&capture);
        path_format(path, "%s/%s.metrics", work, raster.name);
        put_blob(path, golden.report);
        path_format(path, "%s/%s.sha256", work, raster.name);
        write_file(path, golden.hash);
        for (size_t t = 0; t < sizeof img_targets / sizeof img_targets[0]; ++t) {
            const ImgTarget *target = &img_targets[t];
            bool arm = target->backend == BACKEND_NEON;
            path_format(native, "%s/%s", work, target->name);
            for (size_t ref = 0; ref <= baseline_count; ++ref) {
                const char *label = labels[ref];
                if (ref == 0) path_format(plain, "%s/%s", work, target->plain);
                else path_format(plain, "%s/%s-%s", work, label, target->name);
                /* Slot 2 reruns the reference binary as a same-binary control. */
                const char *const bins[] = { plain, native, plain };
                const char *const first_name[] = { label, "native", "control" };
                for (size_t b = 0; b < 2; ++b) {
                    (void)timed_image(&capture, bins[b], input, raster.mode, arm);
                    free(verify_image(&capture, &golden, false).data);
                }
                double plain_ms[IMG_PAIRS], native_ms[IMG_PAIRS], ratios[IMG_PAIRS], controls[IMG_PAIRS];
                for (size_t p = 0; p < IMG_PAIRS; ++p) {
                    uint64_t elapsed[3];
                    for (size_t j = 0; j < 3; ++j) {
                        size_t b = (p + j) % 3;
                        elapsed[b] = timed_image(&capture, bins[b], input, raster.mode, arm);
                        free(verify_image(&capture, &golden, false).data);
                    }
                    plain_ms[p] = (double)elapsed[0] / 1e6;
                    native_ms[p] = (double)elapsed[1] / 1e6;
                    ratios[p] = (double)elapsed[1] / (double)elapsed[0];
                    controls[p] = (double)elapsed[2] / (double)elapsed[0];
                    fprintf(log, "%s\t%s\t%s\t%zu\t%s\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%s\n",
                            target->name, raster.name, label, p + 1, first_name[p % 3],
                            elapsed[0], elapsed[1], elapsed[2], golden.hash);
                    REQUIRE(fflush(log) == 0);
                }
                printf("%s\t%s\t%s\t%.3f\t%.3f\t%.4f\t%.4f\n", target->name, raster.name, label,
                       middle(plain_ms), middle(native_ms), middle(ratios), middle(controls));
            }
        }
        free(golden.report.data);
    }
    REQUIRE(fclose(log) == 0);
    printf("Raw CPU 1 pairs, checksums, and stderr metrics: %s\n", work);
}

static void img_profile(const char *work, const char *profile, bool arm) {
    Path input, path;
    Capture capture;
    path_format(capture.output, "%s/captured.image", profile);
    path_format(capture.report, "%s/captured.stderr", profile);
    puts("target\tworkload\tvariant\tpair\twall_ns\tread_ns\tunpack_ns\ttransform_ns\tpack_ns\twrite_ns\tinterleave_ns");
    for (size_t w = 0; w < sizeof bench_rasters / sizeof bench_rasters[0]; ++w) {
        Raster raster = bench_rasters[w];
        path_format(input, "%s/%s.img", work, raster.name);
        path_format(path, "%s/%s.metrics", work, raster.name);
        Golden golden = { .report = read_file(path) };
        path_format(path, "%s/%s.sha256", work, raster.name);
        Blob hash = read_file(path);
        REQUIRE(hash.size == 64);
        memcpy(golden.hash, hash.data, hash.size);
        free(hash.data);
        size_t first = arm ? 2 : 0;
        size_t last = arm ? 3 : 2;
        size_t repetitions = arm ? 5 : IMG_PAIRS;
        for (size_t t = first; t < last; ++t) {
            Path bins[4];
            path_format(bins[0], "%s/plain-%s", profile, img_targets[t].name);
            path_format(bins[1], "%s/%s", work, img_targets[t].name);
            path_format(bins[2], "%s/plain-%s-phase", profile, img_targets[t].name);
            path_format(bins[3], "%s/%s-phase", profile, img_targets[t].name);
            const char *const labels[] = { "plain", "native", "plain-phase", "native-phase" };
            for (size_t p = 0; p <= repetitions; ++p) {
                for (size_t j = 0; j < 4; ++j) {
                    size_t b = (j + p) % 4;
                    uint64_t elapsed = timed_image(&capture, bins[b], input, raster.mode, arm);
                    Blob report = verify_image(&capture, &golden, b >= 2);
                    uint64_t phases[6] = {};
                    if (b >= 2) {
                        const char *suffix = report.data + golden.report.size;
                        REQUIRE(sscanf(suffix, "PROFILE %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64,
                                       &phases[0], &phases[1], &phases[2], &phases[3], &phases[4], &phases[5]) == 6);
                    }
                    if (p != 0) {
                        printf("%s\t%s\t%s\t%zu\t%" PRIu64, img_targets[t].name, raster.name, labels[b], p, elapsed);
                        for (size_t k = 0; k < sizeof phases / sizeof phases[0]; ++k) printf("\t%" PRIu64, phases[k]);
                        putchar('\n');
                    }
                    free(report.data);
                }
            }
        }
        free(golden.report.data);
    }
}

static void img_simd(void) {
    Path work, binary;
    work_dir(work, "build/m16c", "parity");
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        REQUIRE(backend_available(b));
        path_format(binary, "%s/%s", work, backend_names[b]);
        build_test(b, binary, (const char *const[]){ "tests/m16c/planar.sc", nullptr }, nullptr);
        require_result("planar boundary and overlap matrix", run_test(b, binary, nullptr),
                       0, "planar matrix passed\n", nullptr);
        static const char *const cases[] = { "c", "u", "p" };
        for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
            require_result("planar short slice", run_test(b, binary, (const char *const[]){ cases[i], nullptr }),
                           trap_status(b), "before\n", trap_message(b));
        }
        printf("PASS [M16c] %s: 272 width/offset cases, 317 alias cases, three checked-access traps\n",
               backend_names[b]);
    }
}

static void img_metrics(void) {
    Path work, binary;
    make_dir("build/m16c2");
    work_dir(work, "build/m16c2", "parity");
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        REQUIRE(backend_available(b));
        path_format(binary, "%s/%s", work, backend_names[b]);
        build_test(b, binary, (const char *const[]){ "tests/m16c2/metrics.sc", "tools/sc_img/pixels.sc", nullptr }, nullptr);
        require_result("byte metrics matrix", run_test(b, binary, nullptr), 0, "byte metrics matrix passed\n", nullptr);
        require_result("short truncation input", run_test(b, binary, (const char *const[]){ "s", nullptr }),
                       trap_status(b), "before\n", trap_message(b));
        const char *const modes[][2] = { { "v", "r" }, { "p", "q" } };
        for (size_t i = 0; i < sizeof modes / sizeof *modes; ++i) {
            Result tuned = run_test(b, binary, (const char *const[]){ modes[i][0], "*", nullptr });
            Result scalar = run_test(b, binary, (const char *const[]){ modes[i][1], "*", nullptr });
            if (tuned.status != 0 || scalar.status != 0 || tuned.err.size != 0 || scalar.err.size != 0 ||
                !blob_equal(tuned.out, scalar.out)) {
                fprintf(stderr, "FAIL %s exceptional pack mode %s: vector %d scalar %d\n%s%s",
                        backend_names[b], modes[i][0], tuned.status, scalar.status, tuned.err.data, scalar.err.data);
                exit(1);
            }
            size_t trials = 0;
            const char *marker = tuned.out.data;
            while ((marker = strstr(marker, "before\n")) != nullptr) { ++trials; marker += 7; }
            REQUIRE(trials == 30);
            free_result(tuned);
            free_result(scalar);
        }
        printf("PASS [M16c2] %s: 272 width/offset cases, 256 overlaps, one bounds trap, 30 exceptional conversions and 90 image pack/metrics fallback cases (first, middle and final packets)\n",
               backend_names[b]);
    }
}

void img_workflow(const char *mode, int argc, char **argv) {
    make_dir("build/m16b");
    if (strcmp(mode, "img-parity") == 0 && argc == 0) img_parity();
    else if (strcmp(mode, "img-simd") == 0 && argc == 0) {
        make_dir("build/m16c");
        img_simd();
    }
    else if (strcmp(mode, "img-metrics") == 0 && argc == 0) img_metrics();
    else if (strcmp(mode, "img-bench") == 0 && argc <= 2) {
        if (argc == 1) make_dir("build/m16c");
        if (argc == 2) make_dir("build/m16c2");
        img_bench((const char *const *)argv, (size_t)argc);
    }
    else if (strcmp(mode, "img-profile") == 0 && argc == 2) img_profile(argv[0], argv[1], false);
    else if (strcmp(mode, "img-profile-neon") == 0 && argc == 2) img_profile(argv[0], argv[1], true);
    else REQUIRE(false);
}

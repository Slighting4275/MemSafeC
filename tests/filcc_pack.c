#define _GNU_SOURCE
#include "filcc_workflows.h"
#include "backend/sha256.h"
#include "../tools/sc_pack/format.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

const char *const pack_sources[] = {
    "tools/sc_pack/main.sc", "tools/sc_pack/frame.sc", "tools/sc_pack/codec.sc", "tools/sc_pack/crc.sc", nullptr,
};

static const char invalid[] = "sc_pack: invalid or corrupt frame\n";
static const char usage[] = "usage: sc_pack compress|decompress INPUT\n";
static const char io_error[] = "sc_pack: I/O error\n";
static const uint8_t magic[] = { PACK_MAGIC_BYTES };

static uint32_t crc_update(uint32_t crc, const uint8_t *data, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        crc ^= data[i];
        for (size_t bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
    }
    return crc;
}

static void put32(uint8_t *p, uint32_t value) {
    for (size_t i = 0; i < 4; ++i) {
        p[i] = (uint8_t)value;
        value >>= 8;
    }
}

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void record(uint8_t *p, uint32_t size, uint32_t stored, uint32_t crc) {
    put32(p, size);
    put32(p + 4, stored);
    put32(p + 8, crc);
}

static Blob literal(const char *text) {
    return (Blob){ (char *)text, strlen(text) };
}

static void digest(Blob blob, char hex[65]) {
    uint8_t hash[32];
    sc_sha256((const uint8_t *)blob.data, blob.size, hash);
    for (size_t i = 0; i < 32; ++i) snprintf(hex + 2 * i, 3, "%02x", (unsigned)hash[i]);
}

static void compare_result(const char *target, const char *label, Result got, int status, Blob bytes, Blob metrics) {
    if (got.status != status || !blob_equal(got.out, bytes) || !blob_equal(got.err, metrics)) {
        fprintf(stderr, "%s %s exit=%d expected=%d stdout=%zu expected=%zu\n%s\nexpected stderr:\n%s",
                target, label, got.status, status, got.out.size, bytes.size, got.err.data, metrics.data);
        REQUIRE(false);
    }
}

static void audit_result(FILE *log, const char *target, const char *mode, const char *label, Result found) {
    char hash[65];
    digest(found.out, hash);
    fprintf(log, "%s\t%s\t%s\t%d\t%zu\t%s\n", target, mode, label, found.status, found.out.size, hash);
}

static void compile_reference(const char *output, bool arm) {
    if (arm && tool_available("aarch64-linux-gnu-gcc")) {
        command_ok((const char *const[]){ "aarch64-linux-gnu-gcc", "-static", "-std=c23", "-O3", "-Wall", "-Wextra",
            "-Werror", "-o", output, "tools/sc_pack/reference.c", nullptr });
    } else if (arm) {
        command_ok((const char *const[]){ "zig", "cc", "-target", "aarch64-linux-musl", "-static", "-std=c23", "-O3",
            "-Wall", "-Wextra", "-Werror", "-o", output, "tools/sc_pack/reference.c", nullptr });
    } else {
        command_ok((const char *const[]){ "gcc", "-march=x86-64", "-std=c23", "-O3", "-Wall", "-Wextra", "-Werror",
            "-o", output, "tools/sc_pack/reference.c", nullptr });
    }
}

static uint8_t noise(uint32_t *state) {
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return (uint8_t)(*state >> 24);
}

static void metrics(Path out, size_t raw, size_t frame, size_t blocks, uint32_t crc, bool compress) {
    Path ratio;
    if (raw == 0) path_format(ratio, "na");
    else path_format(ratio, "%zu/%zu", frame, raw);
    path_format(out, "input_bytes=%zu output_bytes=%zu ratio=%s blocks=%zu crc32=%08" PRIx32 "\n",
                compress ? raw : frame, compress ? frame : raw, ratio, blocks, crc);
}

static size_t verify_frame(Blob frame, Blob raw, bool check_raw) {
    REQUIRE(frame.size >= PACK_MAGIC_SIZE + PACK_RECORD_SIZE && memcmp(frame.data, magic, sizeof magic) == 0);
    size_t pos = PACK_MAGIC_SIZE, uncompressed = 0, blocks = 0, compressed = 0;
    uint32_t stream = PACK_CRC_MASK;
    while (frame.size - pos >= PACK_RECORD_SIZE) {
        const uint8_t *h = (const uint8_t *)frame.data + pos;
        size_t size = get32(h), stored = get32(h + 4);
        uint32_t block_crc = get32(h + 8);
        pos += PACK_RECORD_SIZE;
        if (size == 0) {
            REQUIRE(stored == 0 && uncompressed == raw.size && pos == frame.size && block_crc == ~stream);
            return compressed;
        }
        REQUIRE(size <= PACK_BLOCK_SIZE && size <= raw.size - uncompressed && stored != 0 && stored <= size &&
                stored <= frame.size - pos);
        REQUIRE(blocks == uncompressed / PACK_BLOCK_SIZE && (size == PACK_BLOCK_SIZE || size == raw.size - uncompressed));
        const uint8_t *original = (const uint8_t *)raw.data + uncompressed;
        REQUIRE(block_crc == ~crc_update(PACK_CRC_MASK, original, size));
        stream = crc_update(stream, original, size);
        if (stored == size && check_raw) REQUIRE(memcmp(frame.data + pos, original, size) == 0);
        compressed += stored < size;
        uncompressed += size;
        pos += stored;
        ++blocks;
    }
    REQUIRE(false);
}

static void roundtrip(const char *work, const char *ref, const Path targets[BACKEND_COUNT], FILE *log,
                      const char *label, Blob raw, bool expect_compression) {
    Path input, frame, expected_pack, expected_unpack;
    path_format(input, "%s/%s.raw", work, label);
    path_format(frame, "%s/%s.scp", work, label);
    put_blob(input, raw);
    Result encoded = run_test(BACKEND_CC, ref, (const char *const[]){ "compress", input, nullptr });
    REQUIRE(encoded.status == 0);
    size_t blocks = raw.size / PACK_BLOCK_SIZE + (raw.size % PACK_BLOCK_SIZE != 0);
    uint32_t crc = ~crc_update(PACK_CRC_MASK, (const uint8_t *)raw.data, raw.size);
    metrics(expected_pack, raw.size, encoded.out.size, blocks, crc, true);
    metrics(expected_unpack, raw.size, encoded.out.size, blocks, crc, false);
    REQUIRE(blob_equal(encoded.err, literal(expected_pack)));
    size_t compressed = verify_frame(encoded.out, raw, true);
    REQUIRE((compressed != 0) == expect_compression);
    put_blob(frame, encoded.out);
    Result original = run_test(BACKEND_CC, ref, (const char *const[]){ "decompress", frame, nullptr });
    compare_result("Plain C", label, original, 0, raw, literal(expected_unpack));
    free_result(original);
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        Result pack = run_test(b, targets[b], (const char *const[]){ "compress", input, nullptr });
        compare_result(backend_names[b], label, pack, 0, encoded.out, literal(expected_pack));
        audit_result(log, backend_names[b], "compress", label, pack);
        free_result(pack);
        Result decoded = run_test(b, targets[b], (const char *const[]){ "decompress", frame, nullptr });
        compare_result(backend_names[b], label, decoded, 0, raw, literal(expected_unpack));
        audit_result(log, backend_names[b], "decompress", label, decoded);
        free_result(decoded);
    }
    free_result(encoded);
}

static void overlap_fixture(uint8_t *frame, size_t *frame_size, uint8_t *raw, size_t *raw_size) {
    const size_t distances[] = { 1, 2, 3, 4, 7, 8, 15, 16, 32 };
    size_t pos = PACK_MAGIC_SIZE, total = 0;
    memcpy(frame, magic, sizeof magic);
    for (size_t k = 0; k < sizeof distances / sizeof *distances; ++k) {
        size_t distance = distances[k], n = distance + 131 + 7;
        uint8_t *tokens = frame + pos + PACK_RECORD_SIZE;
        tokens[0] = (uint8_t)(distance - 1);
        for (size_t i = 0; i < n; ++i) raw[total + i] = (uint8_t)(37 * (i % distance) + k);
        memcpy(tokens + 1, raw + total, distance);
        tokens[distance + 1] = 255;
        tokens[distance + 2] = (uint8_t)distance;
        tokens[distance + 3] = 0;
        tokens[distance + 4] = 131;
        tokens[distance + 5] = (uint8_t)distance;
        tokens[distance + 6] = 0;
        record(frame + pos, (uint32_t)n, (uint32_t)(distance + 7), ~crc_update(PACK_CRC_MASK, raw + total, n));
        total += n;
        pos += PACK_RECORD_SIZE + distance + 7;
    }
    record(frame + pos, 0, 0, ~crc_update(PACK_CRC_MASK, raw, total));
    *frame_size = pos + PACK_RECORD_SIZE;
    *raw_size = total;
}

static void decode_case(const char *work, const char *ref, const Path targets[BACKEND_COUNT], FILE *log,
                        const char *label, Blob frame, Blob output, const char *report, int status) {
    Path name;
    path_format(name, "%s/%s.scp", work, label);
    put_blob(name, frame);
    const char *const args[] = { "decompress", name, nullptr };
    Result gold = run_test(BACKEND_CC, ref, args);
    compare_result("Plain C", label, gold, status, output, literal(report));
    free_result(gold);
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        Result got = run_test(b, targets[b], args);
        compare_result(backend_names[b], label, got, status, output, literal(report));
        audit_result(log, backend_names[b], "decompress", label, got);
        free_result(got);
    }
}

static void malformed(const char *work, const char *ref, const Path targets[BACKEND_COUNT], FILE *log) {
    uint8_t frame[2048], raw[2048];
    size_t bytes, size;
    overlap_fixture(frame, &bytes, raw, &size);
    Path report;
    metrics(report, size, bytes, 9, ~crc_update(PACK_CRC_MASK, raw, size), false);
    Blob valid = { (char *)frame, bytes }, plain = { (char *)raw, size }, none = literal("");
    decode_case(work, ref, targets, log, "explicit-overlap-distances", valid, plain, report, 0);
    static const struct { const char *name; size_t prefix; } cut[] = {
        { "missing-header", 0 }, { "truncated-header", 7 }, { "missing-block-header", 8 },
        { "truncated-block-header", 19 }, { "truncated-block-payload", 24 },
    };
    for (size_t i = 0; i < sizeof cut / sizeof *cut; ++i)
        decode_case(work, ref, targets, log, cut[i].name, (Blob){ valid.data, cut[i].prefix }, none, invalid, 4);
    decode_case(work, ref, targets, log, "missing-terminator", (Blob){valid.data, bytes - 12}, plain, invalid, 4);
    decode_case(work, ref, targets, log, "truncated-terminator", (Blob){valid.data, bytes - 1}, plain, invalid, 4);
    static const struct { const char *name; size_t offset; uint8_t replace; } mutations[] = {
        { "bad-magic", 0, 0 }, { "unknown-version", 4, 2 }, { "reserved-header", 6, 1 },
        { "oversize-block", 9, 0x80 }, { "empty-payload", 12, 0 }, { "payload-exceeds-block", 12, 255 },
        { "corrupt-block-crc", 16, 0 }, { "literal-exceeds-payload", 20, 126 },
        { "match-exceeds-output", 8, 130 }, { "zero-distance", 23, 0 },
        { "distance-before-block", 23, 2 }, { "extra-token", 12, 9 },
        { "short-offset", 12, 4 }, { "short-decoded-block", 8, 150 },
    };
    for (size_t i = 0; i < sizeof mutations / sizeof *mutations; ++i) {
        size_t offset = mutations[i].offset;
        uint8_t original = frame[offset];
        REQUIRE(original != mutations[i].replace);
        frame[offset] = mutations[i].replace;
        decode_case(work, ref, targets, log, mutations[i].name, valid, none, invalid, 4);
        frame[offset] = original;
    }
    frame[bytes - 1] ^= 1;
    decode_case(work, ref, targets, log, "corrupt-stream-crc", valid, plain, invalid, 4);
    frame[bytes - 1] ^= 1;
    frame[bytes - 8] = 1;
    decode_case(work, ref, targets, log, "terminator-with-payload", valid, plain, invalid, 4);
    frame[bytes - 8] = 0;
    frame[bytes] = 0;
    decode_case(work, ref, targets, log, "trailing-data", (Blob){valid.data, bytes + 1}, plain, invalid, 4);

    memcpy(frame, magic, sizeof magic);
    record(frame + PACK_MAGIC_SIZE, 3, 3, 0);
    frame[PACK_MAGIC_SIZE + PACK_RECORD_SIZE] = 0;
    decode_case(work, ref, targets, log, "truncated-raw-block", (Blob){valid.data, 21}, none, invalid, 4);
}

/* A writer that loses stdout must exit 3 with the I/O error, not print success metrics. */
static void stdout_failure(const char *ref, const Path targets[BACKEND_COUNT]) {
    int full = open("/dev/full", O_WRONLY | O_CLOEXEC);
    REQUIRE(full >= 0);
    const char *const writers[] = { ref, targets[BACKEND_CC], targets[BACKEND_SSE2], targets[BACKEND_FILC] };
    for (size_t i = 0; i < sizeof writers / sizeof *writers; ++i) {
        Result failed = run_command_with_stdout(
            (const char *const[]){ writers[i], "compress", "/dev/null", nullptr }, full);
        compare_result(writers[i], "failed stdout", failed, 3, literal(""), literal(io_error));
        free_result(failed);
    }
    REQUIRE(close(full) == 0);
    printf("PASS sc_pack failed stdout returns an I/O error on Backend A, SSE2, Fil-C and Plain C\n");
}

static void pack_parity(void) {
    Path work, ref, targets[BACKEND_COUNT], path;
    work_dir(work, "build/tests", "m18a-parity");
    path_format(ref, "%s/plain", work);
    compile_reference(ref, false);
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        path_format(targets[b], "%s/%s%s", work, backend_names[b], b == BACKEND_WIN64 ? ".exe" : "");
        build_test(b, targets[b], pack_sources, nullptr);
    }
    path_format(path, "%s/results.tsv", work);
    FILE *log = fopen(path, "w");
    REQUIRE(log != nullptr);
    fputs("backend\toperation\tfixture\texit\tstdout_bytes\tstdout_sha256\n", log);
    roundtrip(work, ref, targets, log, "empty", literal(""), false);
    roundtrip(work, ref, targets, log, "one", literal("\377"), false);
    roundtrip(work, ref, targets, log, "short", literal("ABC"), false);
    REQUIRE(~crc_update(PACK_CRC_MASK, (const uint8_t *)"123456789", 9) == UINT32_C(0xcbf43926));
    roundtrip(work, ref, targets, log, "ieee-check", literal("123456789"), false);
    uint8_t samples[2 * PACK_BLOCK_SIZE + 47];
    memset(samples, 255, sizeof samples);
    roundtrip(work, ref, targets, log, "rle-two-blocks", (Blob){(char *)samples, 2 * PACK_BLOCK_SIZE}, true);
    uint32_t seed = UINT32_C(0xf43152eb);
    for (size_t i = 0; i < sizeof samples; ++i) samples[i] = noise(&seed);
    roundtrip(work, ref, targets, log, "entropy", (Blob){(char *)samples, sizeof samples}, false);
    memset(samples + 100, 42, PACK_BLOCK_SIZE - 100);
    roundtrip(work, ref, targets, log, "block-minus-one", (Blob){(char *)samples, PACK_BLOCK_SIZE - 1}, true);
    roundtrip(work, ref, targets, log, "block-exact", (Blob){(char *)samples, PACK_BLOCK_SIZE}, true);
    roundtrip(work, ref, targets, log, "block-plus-one", (Blob){(char *)samples, PACK_BLOCK_SIZE + 1}, true);
    roundtrip(work, ref, targets, log, "mixed-blocks", (Blob){(char *)samples, sizeof samples}, true);
    malformed(work, ref, targets, log);
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        Result bad_args = run_test(b, targets[b], (const char *const[]){ "unknown", nullptr });
        compare_result(backend_names[b], "usage", bad_args, 2, literal(""), literal(usage));
        audit_result(log, backend_names[b], "cli", "usage", bad_args);
        free_result(bad_args);
        Path absent, trap;
        path_format(absent, "%s/missing.scp", work);
        Result bad_file = run_test(b, targets[b], (const char *const[]){ "decompress", absent, nullptr });
        compare_result(backend_names[b], "missing-file", bad_file, 3, literal(""), literal(io_error));
        audit_result(log, backend_names[b], "cli", "missing-file", bad_file);
        free_result(bad_file);
        path_format(trap, "%s/trap-%s%s", work, backend_names[b], b == BACKEND_WIN64 ? ".exe" : "");
        build_test(b, trap, (const char *const[]){ "tests/m18a/bounds.sc", nullptr }, nullptr);
        require_result("valid copy control", run_test(b, trap, (const char *const[]){ "abc", nullptr }), 0, "", nullptr);
        Result failure = run_test(b, trap, (const char *const[]){ "abcd", nullptr });
        audit_result(log, backend_names[b], "bounds", "intentional-trap", failure);
        require_result("unproven overlapping copy bounds", failure, trap_status(b), "", trap_message(b));
        printf("PASS [M18a] %s round trips, malformed input, explicit overlap distances, and bounds trap\n", backend_names[b]);
    }
    REQUIRE(fclose(log) == 0);
    printf("M18a parity results %s\n", path);
    stdout_failure(ref, targets);
}

/* The pre-tag gate runs only this check, so it builds just the writers it needs. */
static void pack_stdout(void) {
    Path work, ref, targets[BACKEND_COUNT];
    work_dir(work, "build/tests", "m18-stdout");
    path_format(ref, "%s/plain", work);
    compile_reference(ref, false);
    const TestBackend needed[] = { BACKEND_CC, BACKEND_SSE2, BACKEND_FILC };
    for (size_t i = 0; i < sizeof needed / sizeof *needed; ++i) {
        TestBackend b = needed[i];
        path_format(targets[b], "%s/%s", work, backend_names[b]);
        build_test(b, targets[b], pack_sources, nullptr);
    }
    stdout_failure(ref, targets);
}

static const struct PackTarget {
    const char *name;
    TestBackend backend;
} pack_targets[] = { { "sse2", BACKEND_SSE2 }, { "avx2", BACKEND_AVX2 }, { "neon-tcg", BACKEND_NEON } };

static void check_scalar_guards(const char *binary) {
    static const struct {
        const char *signature;
        bool checked;
    } cases[] = {
        { "uint8_t lookahead(", false }, { "uint8_t lookahead_add(", false },
        { "uint8_t shifted_hash(", false }, { "uint8_t narrow_mask(", false },
        { "void guarded_copy(", false }, { "void unchecked_copy(", true },
        { "uint8_t unchecked_add(", true }, { "uint8_t unchecked_sub(", true },
        { "uint8_t wide_mask(", true }, { "uint8_t signed_mask(", true },
    };
    Path path;
    path_format(path, "%s.c", binary);
    Blob generated = read_file(path);
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const char *start = strstr(generated.data, cases[i].signature);
        REQUIRE(start != nullptr);
        const char *end = strstr(start, "\n}\n");
        REQUIRE(end != nullptr);
        const char *check = strstr(start, "SC_TRAP()");
        REQUIRE((check != nullptr && check < end) == cases[i].checked);
    }
    free(generated.data);
}

static void pack_bounds(const TestBackend backends[], size_t count) {
    Path work, binary;
    work_dir(work, "build/tests", "m18b-bounds");
    const char *const sources[] = { "tests/m18b/scalar.sc", nullptr };
    const char *const bad[] = { "x", "xx", "xxx", "xxxx", "xxxxx", "xxxxxxx" };
    for (size_t k = 0; k < count; ++k) {
        TestBackend b = backends[k];
        path_format(binary, "%s/%s%s", work, backend_names[b], b == BACKEND_WIN64 ? ".exe" : "");
        build_test(b, binary, sources, nullptr);
        if (b == BACKEND_CC) check_scalar_guards(binary);
        require_result("guarded lookahead, hash, overlap and narrow locals",
                       run_test(b, binary, (const char *const[]){ "xxxxxx", nullptr }), 0, "", nullptr);
        for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
            require_result("unproven wrap, mask, cursor or shortened-slice bounds",
                           run_test(b, binary, (const char *const[]){ bad[i], nullptr }),
                           trap_status(b), "", trap_message(b));
        }
        printf("PASS [M18b] %s guarded operations and six retained bounds traps\n", backend_names[b]);
    }
}

static void pack_windows(const TestBackend backends[], size_t count) {
    Path work, binary;
    work_dir(work, "build/tests", "m18c-windows");
    const char *const sources[] = { "tests/m18c/windows.sc", nullptr };
    const char *const bad[] = { "x", "xx", "xxx", "xxxx", "xxxxx", "xxxxxx", "xxxxxxx" };
    for (size_t k = 0; k < count; ++k) {
        TestBackend b = backends[k];
        path_format(binary, "%s/%s%s", work, backend_names[b], b == BACKEND_WIN64 ? ".exe" : "");
        build_test(b, binary, sources, nullptr);
        require_result("early mismatch, empty windows and valid overlapping copy",
                       run_test(b, binary, (const char *const[]){ "xxxxxxxx", nullptr }), 0, "", nullptr);
        for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
            require_result("off-by-one, wrapped cursor or invalid copy distance",
                           run_test(b, binary, (const char *const[]){ bad[i], nullptr }),
                           trap_status(b), "", trap_message(b));
        }
        printf("PASS [M18c] %s early exit, zero trip, overlap and seven retained traps\n", backend_names[b]);
    }
}

static void pack_safety(void) {
    static const TestBackend backends[] = { BACKEND_FILC, BACKEND_SSE2 };
    Path work, input, frame, binary;
    work_dir(work, "build/tests", "pack-safety");
    path_format(input, "%s/input", work);
    path_format(frame, "%s/frame.scp", work);
    uint8_t bytes[PACK_BLOCK_SIZE + 17];
    for (size_t i = 0; i < sizeof bytes; ++i) bytes[i] = (uint8_t)(i % 13);
    Blob raw = { (char *)bytes, sizeof bytes };
    put_blob(input, raw);
    Blob previous = {};
    for (size_t k = 0; k < sizeof backends / sizeof *backends; ++k) {
        TestBackend b = backends[k];
        path_format(binary, "%s/%s", work, backend_names[b]);
        build_test(b, binary, pack_sources, nullptr);
        Result encoded = run_test(b, binary, (const char *const[]){ "compress", input, nullptr });
        REQUIRE(encoded.status == 0 && verify_frame(encoded.out, raw, true) != 0);
        put_blob(frame, encoded.out);
        if (previous.data == nullptr) {
            previous = encoded.out;
            encoded.out = (Blob){};
        } else REQUIRE(blob_equal(previous, encoded.out));
        free_result(encoded);
        Result decoded = run_test(b, binary, (const char *const[]){ "decompress", frame, nullptr });
        REQUIRE(decoded.status == 0 && blob_equal(decoded.out, raw));
        free_result(decoded);
    }
    free(previous.data);
    puts("PASS sc_pack multi-block byte-for-byte round trip and frame parity under Fil-C and native code");
    pack_bounds(backends, sizeof backends / sizeof *backends);
    pack_windows(backends, sizeof backends / sizeof *backends);
}

static void benchmark_input(const char *name) {
    FILE *file = fopen(name, "wb");
    REQUIRE(file != nullptr);
    uint8_t data[PACK_BLOCK_SIZE];
    uint32_t seed = UINT32_C(0xe8217b6d);
    const size_t periods[] = { 3, 7, 15, 32 };
    for (size_t block = 0; block < 512; ++block) {
        for (size_t i = 0; i < sizeof data; ++i) {
            size_t period = periods[(block + i / 512) % (sizeof periods / sizeof *periods)];
            data[i] = (block % 4 == 0 || i % 512 < 48 + (block & 31)) ? noise(&seed) : data[i - period];
        }
        REQUIRE(fwrite(data, 1, sizeof data, file) == sizeof data);
    }
    REQUIRE(fclose(file) == 0);
}

static uint64_t now_ns(void) {
    struct timespec ts;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

static uint64_t measure(const char *binary, const char *input, const char *mode, bool arm,
                        const char *output, const char *report) {
    int out = open(output, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    int err = open(report, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    REQUIRE(out >= 0 && err >= 0);
    const char *args[] = { "qemu-aarch64", binary, mode, input, nullptr };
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
    uint64_t duration = now_ns() - start;
    if (waited != child || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
        fprintf(stderr, "sc_pack benchmark failed for %s %s. See %s\n", binary, mode, report);
    REQUIRE(waited == child && WIFEXITED(status) && WEXITSTATUS(status) == 0 && duration != 0);
    return duration;
}

static void verify_output(const char *output, const char *report, const char *sha, Blob expected) {
    Blob bytes = read_file(output), result = read_file(report);
    char actual[65];
    digest(bytes, actual);
    REQUIRE(strcmp(sha, actual) == 0 && blob_equal(expected, result));
    free(bytes.data);
    free(result.data);
}

static int cmp_double(const void *a, const void *b) {
    double left = *(const double *)a, right = *(const double *)b;
    return (left > right) - (left < right);
}

enum { PAIRS = 11 };

static double median(double data[PAIRS]) {
    qsort(data, PAIRS, sizeof *data, cmp_double);
    return data[PAIRS / 2];
}

static void pack_bench(const char *baseline) {
    cpu_set_t cpus;
    REQUIRE(sched_getaffinity(0, sizeof cpus, &cpus) == 0 && CPU_COUNT(&cpus) == 1 && CPU_ISSET(1, &cpus));
    REQUIRE(native_avx2());
    Path work, plain[2], targets[3], baseline_targets[3], raw, frame, output, report, path;
    const char *base_name = baseline == nullptr ? "plain-c" : "baseline";
    work_dir(work, "build/tests", "pack-bench");
    printf("sc_pack benchmark directory %s\n", work);
    path_format(raw, "%s/mixed.raw", work);
    path_format(frame, "%s/mixed.scp", work);
    path_format(output, "%s/captured.bin", work);
    path_format(report, "%s/captured.stderr", work);
    for (size_t i = 0; i < 2; ++i) {
        path_format(plain[i], "%s/plain-%s", work, i == 0 ? "x86" : "a64");
        compile_reference(plain[i], i == 1);
    }
    for (size_t i = 0; i < 3; ++i) {
        path_format(targets[i], "%s/%s", work, pack_targets[i].name);
        build_test(pack_targets[i].backend, targets[i], pack_sources, nullptr);
        if (baseline != nullptr) {
            const char *candidate = compiler;
            compiler = baseline;
            path_format(baseline_targets[i], "%s/baseline-%s", work, pack_targets[i].name);
            build_test(pack_targets[i].backend, baseline_targets[i], pack_sources, nullptr);
            compiler = candidate;
        }
    }
    benchmark_input(raw);
    (void)measure(plain[0], raw, "compress", false, frame, report);
    Blob expected[2] = {read_file(report), {}};
    Blob input = read_file(raw), encoded = read_file(frame);
    size_t compressed = verify_frame(encoded, input, true);
    REQUIRE(compressed > 0 && compressed < 512);
    char sha[2][65];
    digest(encoded, sha[0]);
    digest(input, sha[1]);
    printf("Workload %zu raw bytes, %zu framed bytes, %zu compressed and %zu stored blocks\n",
           input.size, encoded.size, compressed, 512 - compressed);
    free(input.data);
    free(encoded.data);
    (void)measure(plain[0], frame, "decompress", false, output, report);
    expected[1] = read_file(report);
    verify_output(output, report, sha[1], expected[1]);
    path_format(path, "%s/pairs.tsv", work);
    FILE *log = fopen(path, "w");
    REQUIRE(log != nullptr);
    fprintf(log, "target\toperation\tpair\tfirst\t%s_ns\tsafec_ns\tcontrol_ns\tsha256\n", base_name);
    const char *const mode[] = { "compress", "decompress" };
    printf("target\toperation\t%s_ms\tsafec_ms\tmedian_safec_over_%s\tmedian_control\n", base_name, base_name);
    for (size_t op = 0; op < 2; ++op) {
        path_format(path, "%s/%s.metrics", work, mode[op]);
        put_blob(path, expected[op]);
        const char *source = op == 0 ? raw : frame;
        for (size_t i = 0; i < 3; ++i) {
            bool arm = pack_targets[i].backend == BACKEND_NEON;
            /* Slot 2 reruns the reference binary as a same-binary control. */
            const char *base_image = baseline == nullptr ? plain[arm] : baseline_targets[i];
            const char *const images[] = { base_image, targets[i], base_image };
            const char *const first_name[] = { base_name, "safec", "control" };
            for (size_t b = 0; b < 2; ++b) {
                (void)measure(images[b], source, mode[op], arm, output, report);
                verify_output(output, report, sha[op], expected[op]);
            }
            double base_ms[PAIRS], safe_ms[PAIRS], ratios[PAIRS], controls[PAIRS];
            for (size_t pair = 0; pair < PAIRS; ++pair) {
                uint64_t elapsed[3];
                for (size_t run = 0; run < 3; ++run) {
                    size_t b = (pair + run) % 3;
                    elapsed[b] = measure(images[b], source, mode[op], arm, output, report);
                    verify_output(output, report, sha[op], expected[op]);
                }
                base_ms[pair] = (double)elapsed[0] / 1e6;
                safe_ms[pair] = (double)elapsed[1] / 1e6;
                ratios[pair] = (double)elapsed[1] / (double)elapsed[0];
                controls[pair] = (double)elapsed[2] / (double)elapsed[0];
                fprintf(log, "%s\t%s\t%zu\t%s\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%s\n", pack_targets[i].name,
                        mode[op], pair + 1, first_name[pair % 3], elapsed[0], elapsed[1], elapsed[2], sha[op]);
                REQUIRE(fflush(log) == 0);
            }
            printf("%s\t%s\t%.3f\t%.3f\t%.4f\t%.4f\n", pack_targets[i].name, mode[op], median(base_ms),
                   median(safe_ms), median(ratios), median(controls));
        }
        free(expected[op].data);
    }
    REQUIRE(fclose(log) == 0);
    printf("sc_pack CPU-1 pairs, checksums and stderr metrics %s\n", work);
}

void pack_workflow(const char *mode, const char *baseline) {
    static const TestBackend all[] = { BACKEND_CC, BACKEND_SSE2, BACKEND_AVX2, BACKEND_NEON, BACKEND_WIN64, BACKEND_FILC };
    make_dir("build/tests");
    if (strcmp(mode, "pack-parity") == 0) pack_parity();
    else if (strcmp(mode, "pack-stdout") == 0) pack_stdout();
    else if (strcmp(mode, "pack-bounds") == 0) pack_bounds(all, sizeof all / sizeof *all);
    else if (strcmp(mode, "pack-windows") == 0) pack_windows(all, sizeof all / sizeof *all);
    else if (strcmp(mode, "pack-safety") == 0) pack_safety();
    else if (strcmp(mode, "pack-bench") == 0) pack_bench(baseline);
    else REQUIRE(false);
}

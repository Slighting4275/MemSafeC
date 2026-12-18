#include "filcc_workflows.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static uint64_t read_le(Blob data, size_t off, unsigned width) {
    REQUIRE(off <= data.size && width <= data.size - off && width <= 8);
    uint64_t value = 0;
    for (unsigned i = 0; i < width; ++i) value |= (uint64_t)(uint8_t)data.data[off + i] << (8 * i);
    return value;
}

static void write_le32(Blob data, size_t off, uint32_t value) {
    REQUIRE(off <= data.size && 4 <= data.size - off);
    for (unsigned i = 0; i < 4; ++i) data.data[off + i] = (char)(value >> (8 * i));
}

static uint64_t fnv1a(Blob data) {
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (size_t i = 0; i < data.size; ++i) hash = (hash ^ (uint8_t)data.data[i]) * UINT64_C(0x100000001b3);
    return hash;
}

static void binary_report(Path report, Blob data) {
    Path header;
    if (read_le(data, 0, 4) == UINT64_C(0x464c457f)) {
        path_format(header, "ELF64 machine=%" PRIu64 " type=%" PRIu64 " entry=0x%016" PRIx64
            " phnum=%" PRIu64 " shnum=%" PRIu64, read_le(data, 18, 2), read_le(data, 16, 2),
            read_le(data, 24, 8), read_le(data, 56, 2), read_le(data, 60, 2));
    } else if (read_le(data, 0, 2) == 0x5a4d) {
        size_t pe = (size_t)read_le(data, 60, 4);
        path_format(header, "PE32+ machine=%" PRIu64 " sections=%" PRIu64 " entry-rva=0x%016" PRIx64
            " image-base=0x%016" PRIx64 " characteristics=0x%016" PRIx64,
            read_le(data, pe + 4, 2), read_le(data, pe + 6, 2), read_le(data, pe + 40, 4),
            read_le(data, pe + 48, 8), read_le(data, pe + 22, 2));
    } else {
        REQUIRE(read_le(data, 0, 4) == UINT64_C(0xfeedfacf));
        path_format(header, "Mach-O 64 cpu=%" PRIu64 " filetype=%" PRIu64 " commands=%" PRIu64
            " flags=0x%016" PRIx64, read_le(data, 4, 4), read_le(data, 12, 4), read_le(data, 16, 4),
            read_le(data, 24, 4));
    }
    path_format(report, "%s\nbytes=%zu\nfnv1a64=0x%016" PRIx64 "\n", header, data.size, fnv1a(data));
}

static Blob late_pe(Blob pe) {
    size_t off = (size_t)read_le(pe, 60, 4);
    size_t old_headers = (size_t)read_le(pe, off + 84, 4);
    size_t optional_size = (size_t)read_le(pe, off + 20, 2);
    size_t sections = (size_t)read_le(pe, off + 6, 2);
    REQUIRE(off <= old_headers && old_headers <= pe.size && pe.size < UINT32_MAX - 4096);
    size_t late = 4096 - 8, header_size = old_headers + 4096;
    Blob new_pe = { calloc(pe.size + 4096, 1), pe.size + 4096 };
    REQUIRE(new_pe.data != nullptr);
    memcpy(new_pe.data, pe.data, off);
    memcpy(new_pe.data + late, pe.data + off, old_headers - off);
    memcpy(new_pe.data + header_size, pe.data + old_headers, pe.size - old_headers);
    write_le32(new_pe, 60, (uint32_t)late);
    write_le32(new_pe, late + 84, (uint32_t)header_size);
    for (size_t s = 0; s < sections; ++s) {
        size_t field = late + 24 + optional_size + s * 40 + 20;
        uint32_t raw = (uint32_t)read_le(new_pe, field, 4);
        if (raw != 0) write_le32(new_pe, field, raw + 4096);
    }
    return new_pe;
}

typedef struct InspectorTests {
    const char *work;
    Path binaries[BACKEND_COUNT];
    FILE *log;
    unsigned cases, runs;
} InspectorTests;

static void inspect_case(InspectorTests *tests, const char *label, const char *const args[],
                         int status, const char *out, const char *err) {
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        if (b == BACKEND_AVX2) continue;
        Result r = run_test(b, tests->binaries[b], args);
        fprintf(tests->log, "%s\t%s\t%d\t%zu\t%zu\n", label, backend_names[b], r.status, r.out.size, r.err.size);
        if (r.status != status || !blob_equal(r.out, (Blob){ (char *)out, strlen(out) }) ||
            !blob_equal(r.err, (Blob){ (char *)err, strlen(err) })) {
            fprintf(stderr, "FAIL %s / %s: exit %d (expected %d)\n%s%s", label, backend_names[b],
                    r.status, status, r.out.data, r.err.data);
            exit(1);
        }
        free_result(r);
        ++tests->runs;
    }
    ++tests->cases;
    printf("PASS %s on all five configurations\n", label);
}

static void malformed(InspectorTests *tests, const char *name, Blob bytes, size_t off,
                      const char *patch, size_t length) {
    REQUIRE(off <= bytes.size && length <= bytes.size - off);
    Blob data = { malloc(bytes.size), bytes.size };
    REQUIRE(data.data != nullptr);
    memcpy(data.data, bytes.data, bytes.size);
    if (length != 0) memcpy(data.data + off, patch, length);
    Path path;
    path_format(path, "%s/%s.bin", tests->work, name);
    put_blob(path, data);
    free(data.data);
    inspect_case(tests, name, (const char *const[]){ path, nullptr }, 4, "", "invalid or unsupported binary header\n");
}

void inspector_workflow(bool debug) {
    const char *const sources[] = {
        "tools/sc_inspect/report.sc", "tools/sc_inspect/elf64.sc", "tools/sc_inspect/pe32plus.sc",
        "tools/sc_inspect/macho64.sc", "tools/sc_inspect/main.sc", nullptr,
    };
    InspectorTests tests = { .work = debug ? "build/sc-inspect-parity-debug" : "build/sc-inspect-parity" };
    make_dir(tests.work);
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        if (b == BACKEND_AVX2) continue;
        path_format(tests.binaries[b], "%s/inspect-%s.exe", tests.work, backend_names[b]);
        if (debug && b == BACKEND_CC) {
            Path emitted;
            path_format(emitted, "%s/inspect.c", tests.work);
            command_ok((const char *const[]){ compiler, "emit-c", "-o", emitted,
                sources[0], sources[1], sources[2], sources[3], sources[4], nullptr });
            command_ok((const char *const[]){ "/opt/fil/bin/filcc", "-std=c23", "-O3", "-g", "-fwrapv", "-Wall", "-Wextra", "-Wno-unused-function",
                "-Werror", "-Iinclude", "-Istdlib", "-o", tests.binaries[b], emitted, nullptr });
        } else {
            const char *const flags[] = { debug && (b == BACKEND_SSE2 || b == BACKEND_NEON) ? "-g" : nullptr, nullptr };
            build_test(b, tests.binaries[b], sources, flags);
        }
    }
    static const char *const names[] = { "linux-x64", "linux-a64", "win64", "mac-x64", "mac-a64" };
    static const char *const targets[] = { "--target=x86_64-linux-gnu", "--target=aarch64-linux-gnu",
        "--target=x86_64-windows-msvc", "--target=x86_64-macos", "--target=aarch64-macos" };
    Path fixture[5], tiny, path, report;
    path_format(tiny, "%s/fixture.sc", tests.work);
    write_file(tiny, "int main(void) { return 0; }\n");
    path_format(path, "%s/results.tsv", tests.work);
    tests.log = fopen(path, "w");
    REQUIRE(tests.log != nullptr);
    fputs("case\tconfiguration\texit\tstdout_bytes\tstderr_bytes\n", tests.log);
    Blob images[5];
    for (size_t i = 0; i < 5; ++i) {
        path_format(fixture[i], "%s/fixture-%s.bin", tests.work, names[i]);
        command_ok((const char *const[]){ compiler, "build", "--backend=native", targets[i], "-o", fixture[i], tiny, nullptr });
        images[i] = read_file(fixture[i]);
        binary_report(report, images[i]);
        inspect_case(&tests, names[i], (const char *const[]){ fixture[i], nullptr }, 0, report, "");
        Path check, label;
        if (i == 2) path_format(check, "%016" PRIX64, fnv1a(images[i]));
        else path_format(check, "0x%016" PRIx64, fnv1a(images[i]));
        path_format(label, "%s-verify", names[i]);
        inspect_case(&tests, label, (const char *const[]){ fixture[i], check, nullptr }, 0, report, "");
    }

    Blob elf = images[0], pe = images[2], macho = images[4], late = late_pe(pe);
    path_format(path, "%s/late-pe.bin", tests.work);
    put_blob(path, late);
    binary_report(report, late);
    inspect_case(&tests, "pe-header-crosses-chunk", (const char *const[]){ path, nullptr }, 0, report, "");
    free(late.data);
    path_format(path, "%s/fixture with spaces.bin", tests.work);
    put_blob(path, elf);
    binary_report(report, elf);
    inspect_case(&tests, "path-with-spaces", (const char *const[]){ path, nullptr }, 0, report, "");

    size_t off = (size_t)read_le(pe, 60, 4);
    malformed(&tests, "truncated-elf", (Blob){ elf.data, 40 }, 0, nullptr, 0);
    malformed(&tests, "truncated-pe", (Blob){ pe.data, off + 40 }, 0, nullptr, 0);
    malformed(&tests, "truncated-macho", (Blob){ macho.data, 24 }, 0, nullptr, 0);
    malformed(&tests, "corrupt-elf-class", elf, 4, "\1", 1);
    malformed(&tests, "corrupt-pe-signature", pe, off, "Q", 1);
    malformed(&tests, "corrupt-pe-offset", pe, 60, "\xff\xff\xff\xff", 4);
    malformed(&tests, "corrupt-macho-command-size", macho, 20, "\xff\xff\xff\xff", 4);
    char unknown[] = "This is a text file.\n";
    malformed(&tests, "unknown-format", (Blob){ unknown, sizeof unknown - 1 }, 0, nullptr, 0);
    inspect_case(&tests, "checksum-mismatch", (const char *const[]){ fixture[0], "0000000000000000", nullptr },
                 5, report, "FNV-1a checksum mismatch\n");
    path_format(path, "%s/never-created.bin", tests.work);
    REQUIRE(access(path, F_OK) != 0);
    inspect_case(&tests, "missing-file", (const char *const[]){ path, nullptr }, 3, "", "cannot open input file\n");
    const char *usage = "usage: sc_inspect FILE [FNV1A64]\n";
    const char *checksum = "invalid FNV-1a checksum\n";
    inspect_case(&tests, "no-arguments", nullptr, 2, "", usage);
    inspect_case(&tests, "empty-path", (const char *const[]){ "", nullptr }, 2, "", usage);
    inspect_case(&tests, "too-many-arguments", (const char *const[]){ fixture[0], "0000000000000000", "extra", nullptr }, 2, "", usage);
    inspect_case(&tests, "bad-checksum-length", (const char *const[]){ fixture[0], "beef", nullptr }, 2, "", checksum);
    inspect_case(&tests, "bad-checksum-digit", (const char *const[]){ fixture[0], "z000000000000000", nullptr }, 2, "", checksum);
    for (size_t i = 0; i < 5; ++i) free(images[i].data);
    REQUIRE(tests.cases == 27 && tests.runs == 135 && fclose(tests.log) == 0);
    printf("PASS %u cases, %u runs%s\n", tests.cases, tests.runs,
           debug ? " (Backend A and native ELF64 with -g)" : "");
}

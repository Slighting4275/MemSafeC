#define _POSIX_C_SOURCE 200809L

#include "filcc_workflows.h"
#include "backend/sha256.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *const wav_sources[] = {
    "tools/sc_wav/main.sc", "tools/sc_wav/riff.sc", "tools/sc_wav/dsp.sc", nullptr,
};

static bool match_file(Blob actual, const char *expected) {
    Blob want = read_file(expected);
    bool same = blob_equal(actual, want);
    free(want.data);
    return same;
}

static FILE *wav_cases(const char *work, const char *generator) {
    Path cases;
    path_format(cases, "%s/cases", work);
    Blob output = command_output((const char *const[]){ generator, work, nullptr });
    put_blob(cases, output);
    free(output.data);
    FILE *file = fopen(cases, "r");
    REQUIRE(file != nullptr);
    return file;
}

static void wav_parity(const char *generator) {
    Path work, path;
    work_dir(work, "build/m14b", "parity");
    FILE *cases = wav_cases(work, generator);
    path_format(path, "%s/results.tsv", work);
    FILE *log = fopen(path, "w");
    REQUIRE(log != nullptr);
    fputs("configuration\tcase\texit\tstdout_sha256\n", log);
    for (TestBackend backend = 0; backend < BACKEND_COUNT; ++backend) {
        const char *name = backend_names[backend];
        Path image;
        path_format(image, "%s/%s", work, name);
        REQUIRE(backend_available(backend));
        build_test(backend, image, wav_sources, nullptr);
        rewind(cases);
        char fixture[128], gain[24];
        int status, counts[2] = {};
        while (fscanf(cases, "%127s %23s %d", fixture, gain, &status) == 3) {
            Path input, stdout_path, stderr_path;
            path_format(input, "%s/%s.in", work, fixture);
            path_format(stdout_path, "%s/%s.stdout", work, fixture);
            path_format(stderr_path, "%s/%s.stderr", work, fixture);
            const char *args[] = { input, strcmp(gain, "default") != 0 ? gain : nullptr, nullptr };
            Result result = run_test(backend, image, args);
            if (backend == BACKEND_WIN64 && result.status == 124 &&
                match_file(result.out, stdout_path) && match_file(result.err, stderr_path)) {
                path_format(path, "%s/%s.first-wine.stdout", work, fixture);
                put_blob(path, result.out);
                path_format(path, "%s/%s.first-wine.stderr", work, fixture);
                put_blob(path, result.err);
                free_result(result);
                fprintf(stderr, "INFO [M14b] Wine timed out after matching both streams for %s, retrying once\n",
                        fixture);
                result = run_test(backend, image, args);
            }
            path_format(path, "%s/%s.stdout", work, name);
            put_blob(path, result.out);
            path_format(path, "%s/%s.stderr", work, name);
            put_blob(path, result.err);
            if (result.status != status || !match_file(result.out, stdout_path) ||
                !match_file(result.err, stderr_path)) {
                fprintf(stderr, "FAIL [M14b] %s %s: exit %d (expected %d), logs in %s\n%s",
                        name, fixture, result.status, status, work, result.err.data);
                exit(1);
            }
            uint8_t digest[32];
            sc_sha256((const uint8_t *)result.out.data, result.out.size, digest);
            fprintf(log, "%s\t%s\t%d\t", name, fixture, status);
            for (size_t i = 0; i < sizeof digest; ++i) fprintf(log, "%02x", digest[i]);
            fputc('\n', log);
            ++counts[status != 0];
            free_result(result);
        }
        REQUIRE(feof(cases) && counts[0] == 8 && counts[1] == 21);
        printf("PASS [M14b] %s: %d WAV outputs and reports, %d rejected cases\n", name, counts[0], counts[1]);
    }
    REQUIRE(fclose(cases) == 0 && fclose(log) == 0);
    printf("M14b parity results and output SHA-256 checksums: %s/results.tsv\n", work);
}

static void wav_bench(const char *generator, const char *bench) {
    Path work, image, path;
    work_dir(work, "build/m14c", "bench");
    printf("sc_wav benchmark directory: %s\n", work);
    static const char *const native[] = { "sse2", "avx2", "neon" };
    for (TestBackend backend = BACKEND_SSE2; backend <= BACKEND_NEON; ++backend) {
        path_format(image, "%s/%s", work, native[backend - BACKEND_SSE2]);
        build_test(backend, image, wav_sources, nullptr);
    }

    FILE *cases = wav_cases(work, generator);
    for (size_t arm = 0; arm < 2; ++arm) {
        bool gcc = !arm || tool_available("aarch64-linux-gnu-gcc");
        const char *cc = !arm ? "gcc" : gcc ? "aarch64-linux-gnu-gcc" : "zig";
        const char *arch = arm ? "a64" : "x64";
        path_format(image, "%s/plain-%s", work, arch);
        Args compile = {};
        add_arg(&compile, cc);
        if (!gcc) append_args(&compile, (const char *const[]){ "cc", "-target", "aarch64-linux-musl", nullptr });
        add_arg(&compile, arm ? "-static" : "-march=x86-64");
        append_args(&compile, (const char *const[]){ "-std=c23", "-O3", "-ffp-contract=off", "-Wall", "-Wextra",
            "-Werror", "-o", image, "tests/bench/sc_wav_reference.c", nullptr });
        command_ok(compile.items);
        Blob version = command_output((const char *const[]){ cc, gcc ? "--version" : "version", nullptr });
        path_format(path, "%s/plain-%s-toolchain.txt", work, arch);
        put_blob(path, version);
        free(version.data);

        rewind(cases);
        char fixture[128], gain[24];
        int expected, checks = 0;
        while (fscanf(cases, "%127s %23s %d", fixture, gain, &expected) == 3) {
            Path input, stdout_path, stderr_path;
            path_format(input, "%s/%s.in", work, fixture);
            path_format(stdout_path, "%s/%s.stdout", work, fixture);
            path_format(stderr_path, "%s/%s.stderr", work, fixture);
            Result r = run_test(arm ? BACKEND_NEON : BACKEND_CC, image,
                (const char *const[]){ input, strcmp(gain, "default") != 0 ? gain : nullptr, nullptr });
            path_format(path, "%s/reference-check.stdout", work);
            put_blob(path, r.out);
            path_format(path, "%s/reference-check.stderr", work);
            put_blob(path, r.err);
            REQUIRE(r.status == expected && match_file(r.out, stdout_path) && match_file(r.err, stderr_path));
            free_result(r);
            ++checks;
        }
        REQUIRE(feof(cases) && checks == 29);
        printf("Plain C reference %s matched %d fixtures\n", arch, checks);
    }
    REQUIRE(fclose(cases) == 0);
    Blob summary = command_output((const char *const[]){ "timeout", "-k", "5", "600", "taskset",
        "-c", "1", bench, work, nullptr });
    path_format(path, "%s/summary.tsv", work);
    put_blob(path, summary);
    fputs(summary.data, stdout);
    free(summary.data);
    printf("Raw CPU 1 pairs, checksums, and stderr metrics: %s\n", work);
}

static void reject(const char *label, const char *diagnostic, const char *const sources[]) {
    Args args = {};
    append_args(&args, (const char *const[]){ compiler, "check", nullptr });
    append_args(&args, sources);
    require_result(label, run_command(args.items), 1, nullptr, diagnostic);
}

static void friction_pass(const char *work, const char *name, const char *const sources[]) {
    for (int i = 0; i < 2; ++i) {
        TestBackend backend = i == 0 ? BACKEND_CC : BACKEND_SSE2;
        Path image;
        path_format(image, "%s/%s-%s", work, name, backend_names[backend]);
        build_test(backend, image, sources, nullptr);
        command_ok((const char *const[]){ image, nullptr });
    }
}

static void friction(void) {
    Path work, repeated;
    work_dir(work, "build/m14b", "friction");
    const char *main_src = "tests/m14b/shared-main.sc";
    friction_pass(work, "shared", (const char *const[]){ main_src, "tests/m14b/shared-helper.sc", nullptr });
    reject("shared-incompatible", "error[SC0227]", (const char *const[]){
        main_src, "tests/m14b/shared-incompatible.sc", nullptr });
    path_format(repeated, "%s/repeated.sc", work);
    write_file(repeated, "struct Repeat { int x; };\nstruct Repeat { int x; };\n");
    reject("repeated", "error[SC0227]", (const char *const[]){ repeated, nullptr });
    friction_pass(work, "slice-io", (const char *const[]){ "tests/m14b/slice-io.sc", nullptr });
    friction_pass(work, "disjoint-fields", (const char *const[]){ "tests/m14b/disjoint-fields.sc", nullptr });
    static const struct { const char *name, *code; } cases[] = {
        { "slice-io-invalid", "error[SC0225]" }, { "overlapping-fields", "error[SC0401]" },
        { "tagged-fields", "error[SC0401]" }, { "nullable-fields", "error[SC0501]" },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Path path;
        path_format(path, "tests/m14b/%s.sc", cases[i].name);
        reject(cases[i].name, cases[i].code, (const char *const[]){ path, nullptr });
    }
    printf("PASS [M14b] shared tags, slice extents, disjoint fields and their rejection controls (%s)\n", work);
}

static void link_error(const char *target, const char *output, const char *expected, const char *const input[]) {
    Args args = {};
    append_args(&args, (const char *const[]){ compiler, "build", "--backend=native", target, "-o", output, nullptr });
    append_args(&args, input);
    require_result("native external symbol resolution", run_command(args.items), 1, nullptr, expected);
    printf("PASS [M6c] %s\n", expected);
}

static void native_coverage(const char *object_root, int count, char **names) {
    for (int i = 0; i < count; ++i) {
        const char *name = names[i];
        Path target, entry_opt, invalid_opt, alloc_opt, entry, allocator, rejected;
        path_format(target, "--target=%s", name);
        path_format(entry_opt, "--link-obj=%s/%s/entry.o", object_root, name);
        path_format(invalid_opt, "--link-obj=%s/%s/entry_data.o", object_root, name);
        path_format(alloc_opt, "--link-obj=%s/%s/alloc.o", object_root, name);
        path_format(entry, "%s/%s/m6c-entry.exe", object_root, name);
        path_format(allocator, "%s/%s/m6c-allocator.exe", object_root, name);
        path_format(rejected, "%s/%s/m6c-rejected.exe", object_root, name);
        TestBackend backend = BACKEND_SSE2;
        if (strcmp(name, "aarch64-linux-gnu") == 0) backend = BACKEND_NEON;
        else if (strcmp(name, "x86_64-windows-msvc") == 0) backend = BACKEND_WIN64;
        else REQUIRE(strcmp(name, "x86_64-linux-gnu") == 0);
        const char *fragment = "tests/native_coverage/fragment.sc";
        const char *use = "tests/native_coverage/alloc_user.sc";
        const char *bridge = "tests/native_coverage/alloc_bridge.sc";
        command_ok((const char *const[]){ compiler, "build", "--backend=native", target,
            "-o", entry, entry_opt, fragment, nullptr });
        require_result("external main with argc and argv", run_test(backend, entry,
            (const char *const[]){ "main", nullptr }), 42, nullptr, nullptr);
        link_error(target, rejected, "error[SC0805]: executable entry 'main' is defined in a non-executable section",
                   (const char *const[]){ invalid_opt, fragment, nullptr });
        link_error(target, rejected, "error[SC0805]: function 'm6c_data' is defined in a non-executable section",
                   (const char *const[]){ entry_opt, "tests/native_coverage/call_data.sc", nullptr });
        link_error(target, rejected, "error[SC0805]: undefined function 'malloc'",
                   (const char *const[]){ use, bridge, nullptr });
        command_ok((const char *const[]){ compiler, "build", "--backend=native", target, "-o",
            allocator, alloc_opt, use, bridge, nullptr });
        require_result("external malloc and free", run_test(backend, allocator, nullptr), 42, nullptr, nullptr);
        printf("PASS [M6c %s] external entry, allocator and relocation checks\n", name);
    }
}

static void cli_image(Path image, const char *work, TestBackend backend, const char *case_name) {
    Path input;
    path_format(image, "%s/%s-%s", work, case_name, backend_names[backend]);
    path_format(input, "tests/cli_io/%s.sc", case_name);
    build_test(backend, image, (const char *const[]){ input, nullptr }, nullptr);
}

static void cli_io(void) {
    Path work, data, missing, image;
    work_dir(work, "build", "cli-io");
    path_format(data, "%s/data", work);
    path_format(missing, "%s/missing-file", work);
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        if (b == BACKEND_AVX2) continue;
        cli_image(image, work, b, "round_trip");
        require_result("CLI I/O round trip", run_test(b, image, (const char *const[]){ data, missing, nullptr }),
                       0, "read X\n", nullptr);
        printf("PASS [M7 CLI I/O] %s write, read, EOF, close, and invalid descriptors\n", backend_names[b]);
    }
    static const struct { const char *source, *diagnostic; } rejected[] = {
        { "int probe(char **args) { return sc_strlen(args[0]); }", "SC0202" },
        { "int main(int count, char **args) { count += 1; return sc_strlen(args[1]); }", "unmodified" },
        { "int main(int count, char **args) { char **alias = args; return sc_strlen(args[0]); }", "only be subscripted" },
        { "int main(int count, char **args) { return sc_strlen(args[0]); } int again(char **args) { return main(1, args); }", "CRT entry point only" },
        { "int main(int count, char **args) { args[0] = \"other\"; return 0; }", "SC0229" },
        { "int main(int count, char **args) { args[0][0] = 'x'; return 0; }", "SC0229" },
        { "int main(int count, int *args[]) { return 0; }", "array-form argv requires char pointer elements" },
        { "int main(int count, char *args[]) { { size_t count = sc_strlen(args[0]); return (int)count; } }", "original argc and argv" },
        { "int main(int count, char **args) { const char *arg = args[0]; const char *path = arg; arg = \"changed\"; return sc_open_read(path); }", "SC0225" },
        { "int main(int count, char **args) { const char *arg = args[0]; const char *path = arg; (void)&arg; return sc_open_read(path); }", "SC0225" },
        { "int main(int count, char **args) { const char *path = args[0]; { const char *path = path; return sc_open_read(path); } }", "SC0225" },
        { "int main(int count, char **args) { const char *text = args[0]; const char *copy = text; (void)&text; return copy[0]; }", "SC0225" },
        { "int byte(const char *text) { return text[0]; }", "SC0202" },
    };
    Path path;
    path_format(path, "%s/rejected.sc", work);
    for (size_t i = 0; i < sizeof rejected / sizeof rejected[0]; ++i) {
        write_file(path, rejected[i].source);
        reject(rejected[i].source, rejected[i].diagnostic, (const char *const[]){ path, nullptr });
    }
    cli_image(image, work, BACKEND_SSE2, "argv_trap");
    const char *const traps[][3] = { { nullptr }, { "negative", nullptr }, { "string", "end", nullptr } };
    for (size_t i = 0; i < sizeof traps / sizeof traps[0]; ++i)
        require_result("signed argv bounds", run_test(BACKEND_SSE2, image, traps[i]), -SIGILL, nullptr, nullptr);

    const TestBackend common[] = { BACKEND_CC, BACKEND_SSE2 };
    for (size_t i = 0; i < sizeof common / sizeof common[0]; ++i) {
        TestBackend b = common[i];
        cli_image(image, work, b, "argv_array");
        if (b == BACKEND_CC) {
            path_format(path, "%s.c", image);
            Blob c = read_file(path);
            REQUIRE(strstr(c.data, "_sc_argi") == nullptr);
            free(c.data);
        }
        require_result("array-form argv", run_test(b, image, (const char *const[]){ "X", nullptr }), 0, "", nullptr);
        cli_image(image, work, b, "path_copy");
        require_result("stable path copy", run_test(b, image, (const char *const[]){ data, nullptr }), 0, "", nullptr);
        cli_image(image, work, b, "argument_byte");
        require_result("argument byte", run_test(b, image, (const char *const[]){ "X", nullptr }), 0, "", nullptr);
        require_result("argument terminator", run_test(b, image, (const char *const[]){ "", nullptr }), -SIGILL, nullptr, nullptr);
    }
    const TestBackend io[] = { BACKEND_CC, BACKEND_WIN64 };
    for (size_t i = 0; i < sizeof io / sizeof io[0]; ++i) {
        TestBackend b = io[i];
        path_format(path, "%s/mode-%zu", work, i);
        cli_image(image, work, b, "file_mode");
        require_result("wrong-mode descriptor", run_test(b, image, (const char *const[]){ path, nullptr }), 0, "", nullptr);
        path_format(path, "%s/capacity-%zu", work, i);
        write_file(path, "keep contents\n");
        cli_image(image, work, b, "fd_capacity");
        require_result("full descriptor table", run_test(b, image, (const char *const[]){ data, path, missing, nullptr }),
                       0, "", nullptr);
        Blob file = read_file(path);
        REQUIRE(strcmp(file.data, "keep contents\n") == 0);
        free(file.data);
    }
    puts("PASS [M7 CLI I/O] argv bounds, stable paths, file modes and descriptor capacity");
}

void io_workflow(const char *mode, int argc, char **argv) {
    if (strcmp(mode, "wav-parity") == 0 && argc == 1) wav_parity(argv[0]);
    else if (strcmp(mode, "wav-bench") == 0 && argc == 2) wav_bench(argv[0], argv[1]);
    else if (strcmp(mode, "wav-friction") == 0 && argc == 0) friction();
    else if (strcmp(mode, "cli-io") == 0 && argc == 0) cli_io();
    else if (strcmp(mode, "native-coverage") == 0 && argc >= 2)
        native_coverage(argv[0], argc - 1, argv + 1);
    else REQUIRE(false);
}

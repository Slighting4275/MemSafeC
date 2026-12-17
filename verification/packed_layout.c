#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <stdlib.h>
#include <string.h>

static const char source[] = "verification/packed.sc";
static const char expected[] = "9 1 18 12 13\n";

typedef struct Target {
    const char *file;
    const char *flag;
    const char *linkage;
    TestRunner runner;
} Target;

static const Target targets[] = {
    { "packed-linux-arm64", "--target=aarch64-linux-gnu", "--static-syscall", TEST_RUN_QEMU_A64 },
    { "packed-windows.exe", "--target=x86_64-windows-msvc", nullptr, TEST_RUN_WINE },
    { "packed-macos-intel", "--target=x86_64-macos", nullptr, TEST_RUN_DIRECT },
    { "packed-macos-arm64", "--target=aarch64-macos", nullptr, TEST_RUN_DIRECT },
};

static void require_build(const char *const args[]) {
    Result build = run_command_timeout(args, 45);
    if (build.status != 0) fprintf(stderr, "%s%s", build.out.data, build.err.data);
    REQUIRE(build.status == 0);
    free_result(build);
}

static void compare(const char *image, TestRunner runner) {
    Result run = run_target(runner, (const char *const[]){ image, nullptr },
                            (RunOptions){ .seconds = 30, .null_stdin = true });
    if (run.status != 0 || strcmp(run.out.data, expected) != 0 || run.err.size != 0) {
        fprintf(stderr, "%s returned %d\nstdout: %sstderr: %s", image, run.status, run.out.data, run.err.data);
        exit(EXIT_FAILURE);
    }
    free_result(run);
}

static void reject(const char *compiler, const char *path) {
    static const struct { const char *source; const char *diagnostic; } cases[] = {
        { "[[sc::packed]] struct S { unsigned char tag; unsigned long long value; };"
          "int main(void) { struct S st = {}; unsigned long long *p = &st.value; return (int)*p; }", "SC0246" },
        { "typedef int *Stock; [[sc::packed]] struct S { unsigned char tag; Stock value; };"
          "int main(void) { return 0; }", "SC0245" },
        { "[[sc::packed]] struct S { int items[2]; }; int main(void) {return 0;}", "SC0245" },
        { "struct Inner { int value; }; [[sc::packed]] struct S { struct Inner inner; };"
          "int main(void) {return 0;}", "SC0245" },
        { "[[sc::packed]] struct S { int value : 3; }; int main(void) {return 0;}", "SC0223" },
        { "struct S { [[sc::packed]] int value; }; int main(void) {return 0;}", "SC0245" },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        write_file(path, cases[i].source);
        Result checked = run_command_timeout((const char *const[]){ compiler, "check", path, nullptr }, 15);
        if (checked.status != 1 || strstr(checked.err.data, cases[i].diagnostic) == nullptr)
            fprintf(stderr, "packed rejection %zu expected %s, returned %d\n%s", i,
                    cases[i].diagnostic, checked.status, checked.err.data);
        REQUIRE(checked.status == 1 && strstr(checked.err.data, cases[i].diagnostic) != nullptr);
        free_result(checked);
    }
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2 || argc == 3);
    const bool prepare = argc == 3 && strcmp(argv[2], "--prepare") == 0;
    REQUIRE(argc == 2 || prepare || strcmp(argv[2], "--cross") == 0);
    char dir[] = "build/packed-layout.XXXXXX", image[160], input[160];
    REQUIRE(mkdtemp(dir) != nullptr);
    if (argc == 3) {
        const size_t count = prepare ? sizeof targets / sizeof targets[0] : 2;
        for (size_t i = 0; i < count; ++i) {
            const Target *target = &targets[i];
            snprintf(image, sizeof image, "%s/%s", dir, target->file);
            require_build((const char *const[]){ argv[1], "build", "--backend=native", "--no-review",
                          target->flag, "-o", image, source, target->linkage, nullptr });
            if (!prepare) compare(image, target->runner);
        }
        if (prepare) {
            snprintf(input, sizeof input, "%s/packed.sc", dir);
            Blob fixture = read_file(source);
            write_file(input, fixture.data);
            free(fixture.data);
            snprintf(input, sizeof input, "%s/packed.stdout", dir);
            write_file(input, expected);
        }
        printf("%s in %s\n", prepare ? "Prepared four packed-layout target binaries" :
              "PASS packed layout on QEMU AArch64 and Wine Win64", dir);
        return 0;
    }
    snprintf(image, sizeof image, "%s/image", dir);
    const char *const configurations[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < sizeof configurations / sizeof configurations[0]; ++i) {
        require_build((const char *const[]){ argv[1], "build", configurations[i], "--no-review",
                      "-o", image, source, nullptr });
        compare(image, i == 0 ? TEST_RUN_FILC : TEST_RUN_DIRECT);
    }
    snprintf(input, sizeof input, "%s/emitted.c", dir);
    require_build((const char *const[]){ argv[1], "emit-c", "--no-review", "-o", input, source, nullptr });
    require_build((const char *const[]){ "/opt/fil/bin/filcc", "-std=c23", "-O3", "-fwrapv",
                  "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib", "-o", image, input, nullptr });
    compare(image, TEST_RUN_FILC);
    snprintf(input, sizeof input, "%s/rejected.sc", dir);
    reject(argv[1], input);
    puts("PASS packed size 9, alignment 1, stride 9, nested size 12, containing size 13; six rejections");
}

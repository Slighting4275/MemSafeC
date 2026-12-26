#define _POSIX_C_SOURCE 200809L

#include "filcc_workflows.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct LifetimeCase {
    const char *name, *code;
    unsigned line, column, length;
    const char *source;
} LifetimeCase;

#include "lifetime_cases.inc"

static bool diagnostic_is(Result r, const LifetimeCase *fixture, const char *source) {
    if (fixture->code == nullptr) return r.status == 0 && r.err.size == 0;
    if (r.status != 1) return false;
    Path heading, location;
    path_format(heading, "error[%s]:", fixture->code);
    path_format(location, "\n  --> %s:%u:%u\n", source, fixture->line, fixture->column);
    const char *error = strstr(r.err.data, heading);
    const char *first = strncmp(r.err.data, "error[", 6) == 0 ? r.err.data : strstr(r.err.data, "\nerror[");
    if (first != nullptr && *first == '\n') ++first;
    if (error == nullptr || error != first || strstr(error + 1, "\nerror[") != nullptr) return false;
    const char *row = strchr(error, '\n');
    size_t loc_len = strlen(location);
    if (row == nullptr || strncmp(row, location, loc_len) != 0) return false;
    row += loc_len;
    if (strncmp(row, "   |\n", 5) != 0) return false;
    row += 5;
    const char *line_end = strchr(row, '\n');
    if (line_end == nullptr || strncmp(line_end + 1, "   |", 4) != 0) return false;
    row = line_end + 5;
    while (*row == ' ') ++row;
    size_t carets = strspn(row, "^");
    return carets == fixture->length && row[carets] == '\n';
}

static void check_lifetimes(const char *mode, const LifetimeCase *cases, size_t count) {
    Path work;
    work_dir(work, "build/tests", mode);
    size_t rejected = 0;
    for (size_t i = 0; i < count; ++i) {
        const LifetimeCase *c = &cases[i];
        Path source;
        path_format(source, "%s/%s.sc", work, c->name);
        write_file(source, c->source);
        const char *extra = strcmp(c->name, "multi_tu_return") == 0 ? "tests/m12c/multi-helper.sc" : nullptr;
        Result r = run_command((const char *const[]){ "timeout", "20", compiler, "check", source, extra, nullptr });
        if (!diagnostic_is(r, c, source)) {
            fprintf(stderr, "FAIL %s: expected %s at %u:%u, exit %d\n%s",
                    c->name, c->code != nullptr ? c->code : "compile success", c->line, c->column,
                    r.status, r.err.data);
            exit(1);
        }
        free_result(r);
        REQUIRE(unlink(source) == 0);
        rejected += c->code != nullptr;
    }
    REQUIRE(rmdir(work) == 0);
    printf("%s: %zu/%zu compile-fail cases and %zu/%zu compile-pass cases\n",
           mode, rejected, rejected, count - rejected, count - rejected);
}

static void arena_reuse(void) {
    Path work, source, image;
    work_dir(work, "build/tests", "m12b-runtime");
    path_format(source, "%s/arena_reuse.sc", work);
    write_file(source, reuse_source);
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        if (b == BACKEND_AVX2) continue;
        path_format(image, "%s/%s.exe", work, backend_names[b]);
        build_test(b, image, (const char *const[]){ source, nullptr }, nullptr);
        require_result("arena reuse", run_test(b, image, nullptr), 0, "", nullptr);
        printf("PASS [M12b arena reuse] %s\n", backend_names[b]);
    }
}

static void lifetime_runtime(void) {
    Path work, image;
    work_dir(work, "build/tests", "m12c-runtime");
    const char *const local[] = { "tests/m12c/local.sc", nullptr };
    const char *const multi[] = { "tests/m12c/multi-main.sc", "tests/m12c/multi-helper.sc", nullptr };
    for (TestBackend b = 0; b < BACKEND_COUNT; ++b) {
        REQUIRE(backend_available(b));
        path_format(image, "%s/%s-local.exe", work, backend_names[b]);
        build_test(b, image, local, nullptr);
        require_result("M12c local", run_test(b, image, nullptr), 0, "recursive 43\nfield 23\narena 42\n", nullptr);
        path_format(image, "%s/%s-multi.exe", work, backend_names[b]);
        build_test(b, image, multi, nullptr);
        require_result("M12c multi", run_test(b, image, nullptr), 0, "kept 34\nstored 8\nreturned 36\n", nullptr);
        printf("PASS [M12c runtime] %s: both outputs and exit status match\n", backend_names[b]);
    }
    puts("M12c runtime: 12/12 executions");
}

void lifetime_tests(const char *mode) {
    if (strcmp(mode, "lifetimes") == 0) {
        /* The verdicts alone, for hosts without the emulators the runtime parts need. */
        check_lifetimes("m12a", m12a, sizeof m12a / sizeof m12a[0]);
        check_lifetimes("m12b", m12b, sizeof m12b / sizeof m12b[0]);
        check_lifetimes("m12c", m12c, sizeof m12c / sizeof m12c[0]);
    } else if (strcmp(mode, "m12a") == 0) check_lifetimes(mode, m12a, sizeof m12a / sizeof m12a[0]);
    else if (strcmp(mode, "m12b") == 0) {
        check_lifetimes(mode, m12b, sizeof m12b / sizeof m12b[0]);
        arena_reuse();
    } else if (strcmp(mode, "m12c") == 0) {
        check_lifetimes(mode, m12c, sizeof m12c / sizeof m12c[0]);
        lifetime_runtime();
    } else REQUIRE(false);
}

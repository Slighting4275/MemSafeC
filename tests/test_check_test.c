/*
 * The test harness must fail when a program misbehaves, not only pass when it does not. Each wrong
 * expectation runs in a child, which has to exit with 1 and name what it found.
 */

#include "test_check.h"

#include <stdlib.h>
#include <string.h>

static constexpr char GOOD[] = "int main(void) { return 0; }\n";
static constexpr char TYPE_ERROR[] = "int main(void) { return missing; }\n";

static void wrong_code(void) { expect_fail("wrong code", TYPE_ERROR, "SC0401"); }
static void accepted(void) { expect_fail("accepted", GOOD, "SC0401"); }
static void refused(void) { expect_pass("refused", TYPE_ERROR); }
/* Only the last step of the front end, which `check` runs too, refuses this. */
static void static_slice(void) {
    expect_pass("static slice",
                "static const int a[2] = { 1, 2 };\nstatic const int s[_Slice] = a[0..2];\nint main(void) { return s[0]; }\n");
}
static void native_accepts(void) { expect_no_native("native accepts", GOOD, "SC0802"); }
static void wrong_order(void) { expect_in_order("wrong order", "a b", (const char *const[]){ "b", "a", nullptr }); }
static void present(void) { expect_absent("present", "a b", "b"); }
static void no_function(void) { free(c_function_body("\nvoid f(void);\n", "void", "f")); }

static const char *compiler;
static void wrong_output(void) {
    TestDir dir = make_test_dir("harness");
    write_file(test_path(&dir, "marker").text, dir.path);
    printf("%s", dir.path);
    fflush(stdout);
    expect_output(compiler, &dir, "wrong", GOOD, "text");
}
static void failed_build(void) {
    compile_program(compiler, "/dev/null", (const char *const[]){ "/dev/null/none.sc", nullptr });
}

static const struct {
    const char *name;
    void (*run)(void);
    const char *message;
} WRONG[] = {
    { "wrong-code", wrong_code, "wrong code: expected SC0401, refused" },
    { "accepted", accepted, "accepted: expected SC0401, accepted" },
    { "refused", refused, "refused: expected no error, refused" },
    { "static-slice", static_slice, "error[SC0214]" },
    { "native-accepts", native_accepts, "expected native code to refuse it with SC0802, it did not" },
    { "wrong-order", wrong_order, "missing, or not in this order: a" },
    { "present", present, "must not occur: b" },
    { "no-function", no_function, "f: no such function in the C23" },
    { "wrong-output", wrong_output, "wrong on filcc: exit 0, expected 0\nexpected: text\nprinted: \n" },
    { "failed-build", failed_build, "FAIL [test harness] exit 1: " },
};
static constexpr size_t WRONG_COUNT = sizeof WRONG / sizeof WRONG[0];

/* RunOptions: where each descriptor goes. The child is a shell that copies stdin to both streams. */
static void check_run_options(void) {
    TestDir dir = make_test_dir("harness");
    TestPath in = test_path(&dir, "in"), out = test_path(&dir, "out"), err = test_path(&dir, "err");
    write_file(in.text, "input");
    const char *const copy[] = { "sh", "-c", "cat; echo problem >&2", nullptr };
    Result r = run_command_options(copy, (RunOptions){ .stdin_path = in.text });
    REQUIRE(r.status == 0 && strcmp(r.out.data, "input") == 0 && strcmp(r.err.data, "problem\n") == 0);
    free_result(r);
    r = run_command_options(copy, (RunOptions){ .stdin_path = in.text, .stdout_path = out.text, .stderr_path = err.text });
    REQUIRE(r.status == 0 && r.out.size == 0 && r.err.size == 0);
    free_result(r);
    Blob written = read_file(out.text), problem = read_file(err.text);
    REQUIRE(strcmp(written.data, "input") == 0 && strcmp(problem.data, "problem\n") == 0);
    free(written.data);
    free(problem.data);
    r = run_command_options(copy, (RunOptions){ .stdin_path = in.text, .stdout_path = out.text, .file_limit = 3 });
    free_result(r);
    written = read_file(out.text);
    REQUIRE(strcmp(written.data, "inp") == 0);
    free(written.data);
    r = run_command_options((const char *const[]){ "sh", "-c", "for d in 0 1 2; do [ ! -e /proc/$$/fd/$d ] || exit 9; done",
                                                   nullptr }, (RunOptions){ .close_stdio = true });
    REQUIRE(r.status == 0);
    free_result(r);
    remove_test_dir(&dir);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2 || argc == 3);
    compiler = argv[1];
    if (argc == 3) {
        for (size_t i = 0; i < WRONG_COUNT; ++i) {
            if (strcmp(argv[2], WRONG[i].name) == 0) WRONG[i].run();
        }
        return 0;
    }
    expect_pass("good", GOOD);
    expect_fail("type error", TYPE_ERROR, "SC0212");
    check_run_options();
    for (size_t i = 0; i < WRONG_COUNT; ++i) {
        Result r = run_command((const char *const[]){ argv[0], compiler, WRONG[i].name, nullptr });
        if (r.status != 1 || strstr(r.err.data, WRONG[i].message) == nullptr) {
            fprintf(stderr, "FAIL [test_check] %s: exit %d\n%s\n", WRONG[i].name, r.status, r.err.data);
            return 1;
        }
        if (strcmp(WRONG[i].name, "wrong-output") == 0) {
            TestDir left = {};
            snprintf(left.path, sizeof left.path, "%s", r.out.data);
            remove_test_dir(&left);
        }
        free_result(r);
    }
    printf("PASS [test_check] the harness reports %zu kinds of wrong result\n", WRONG_COUNT);
    return 0;
}

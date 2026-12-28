#define _POSIX_C_SOURCE 200809L

#include "test_check.h"

#include "backend/lir.h"
#include "codegen/emit_c23.h"

#include <stdlib.h>
#include <string.h>

Checked check_program(CheckInput input) {
    ScFrontendSource source = { .path = input.name, .text = input.text };
    if (input.text != nullptr) source.length = strlen(input.text);
    FILE *messages = tmpfile();
    REQUIRE(messages != nullptr);
    ScTargetInfo target = sc_target_default();
    ScFrontend fe = {};
    sc_frontend_init(&fe, &(ScFrontendOptions){
        .sources = input.text != nullptr ? &source : input.sources,
        .source_count = input.text != nullptr ? 1 : input.source_count,
        .include_dirs = input.include_dirs, .include_dir_count = input.include_dir_count,
        .target = &target, .diagnostics = messages,
    });
    Checked checked = { .ok = sc_frontend_complete(&fe) };
    if (checked.ok && input.want_c) {
        FILE *c = tmpfile();
        REQUIRE(c != nullptr && sc_emit_c23(&fe.intern, &fe.sema, &fe.tu, &(ScEmitOptions){}, c));
        checked.c_source = read_stream(c);
        REQUIRE(fclose(c) == 0);
    }
    if (checked.ok && input.want_native) {
        ScLirProgram lir = {};
        checked.native_lowers = sc_lir_lower(&fe.arena, &fe.intern, &fe.diag, &target, &fe.sema, &fe.tu, &lir);
        sc_lir_destroy(&lir);
    }
    sc_frontend_destroy(&fe);
    checked.messages = read_stream(messages);
    REQUIRE(fclose(messages) == 0);
    return checked;
}

void free_checked(Checked checked) {
    free(checked.messages.data);
    free(checked.c_source.data);
}

bool reports_error(const Checked *checked, const char *code) {
    char error[32];
    int length = snprintf(error, sizeof error, "error[%s]", code);
    REQUIRE(length > 0 && (size_t)length < sizeof error);
    return strstr(checked->messages.data, error) != nullptr;
}

/* code is null if the program must be accepted. */
static void expect(const char *label, CheckInput input, const char *code) {
    input.name = "<test>";
    Checked checked = check_program(input);
    if (code == nullptr ? !checked.ok : checked.ok || !reports_error(&checked, code)) {
        fprintf(stderr, "FAIL [test check] %s: expected %s, %s:\n%s\n", label, code != nullptr ? code : "no error",
                checked.ok ? "accepted" : "refused", checked.messages.data);
        exit(1);
    }
    free_checked(checked);
}

void expect_pass(const char *label, const char *text) {
    expect(label, (CheckInput){ .text = text }, nullptr);
}

void expect_fail(const char *label, const char *text, const char *code) {
    expect(label, (CheckInput){ .text = text }, code);
}

void expect_sources_pass(const char *label, const ScFrontendSource *sources, size_t count) {
    expect(label, (CheckInput){ .sources = sources, .source_count = count }, nullptr);
}

void expect_sources_fail(const char *label, const ScFrontendSource *sources, size_t count, const char *code) {
    expect(label, (CheckInput){ .sources = sources, .source_count = count }, code);
}

void expect_no_native(const char *label, const char *text, const char *code) {
    Checked checked = check_program((CheckInput){ .name = "<test>", .text = text, .want_native = true });
    if (!checked.ok || checked.native_lowers || !reports_error(&checked, code)) {
        fprintf(stderr, "FAIL [test check] %s: expected native code to refuse it with %s, %s:\n%s\n", label, code,
                !checked.ok ? "the program was refused" : checked.native_lowers ? "it did not" : "it said",
                checked.messages.data);
        exit(1);
    }
    free_checked(checked);
}

[[noreturn]] static void fail_text(const char *label, const char *problem, const char *what) {
    fprintf(stderr, "FAIL [test check] %s: %s: %s\n", label, problem, what);
    exit(1);
}

char *c_function_body(const char *code, const char *type, const char *name) {
    char head[192];
    int length = snprintf(head, sizeof head, "\n%s %s(", type, name);
    REQUIRE(length > 0 && (size_t)length < sizeof head);
    for (const char *at = strstr(code, head); at != nullptr; at = strstr(at + 1, head)) {
        const char *open = strchr(at, ')');
        if (open == nullptr || strncmp(open, ")\n{", 3) != 0) continue; /* a prototype */
        const char *end = strstr(open, "\n}\n");
        if (end == nullptr) break;
        char *body = strndup(open + 2, (size_t)(end - open - 2));
        REQUIRE(body != nullptr);
        return body;
    }
    fail_text(name, "no such function in the C23", type);
}

void expect_in_order(const char *label, const char *text, const char *const want[]) {
    for (size_t i = 0; want[i] != nullptr; ++i) {
        const char *found = strstr(text, want[i]);
        if (found == nullptr) fail_text(label, "missing, or not in this order", want[i]);
        text = found + strlen(want[i]);
    }
}

void expect_absent(const char *label, const char *text, const char *unwanted) {
    if (strstr(text, unwanted) != nullptr) fail_text(label, "must not occur", unwanted);
}

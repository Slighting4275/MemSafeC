/*
 * Checks the table of diagnostic codes (common/diag_codes.c):
 *   1. Every code the compiler reports has a row, and every row is reported.
 *   2. docs/DIAGNOSTICS.md has the same rows.
 *   3. Every code is in a test. This file has a program or a command for each
 *      one that no other test names.
 *   4. Only the memory safety codes make `build` offer an edit.
 * Usage: diag_codes_test <path/to/safec23>, in the root of the repository.
 */

#define _GNU_SOURCE

#include "common/diag_codes.h"
#include "test_check.h"
#include "test_process.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define MAIN "int main(void) { return 0; }\n"
#define DROPPED "[[sc::drop(d)]] struct R { int v; };\nstatic void d(struct R *r) { r->v = 0; }\n"

static const struct { const char *code, *program; } PROGRAMS[] = {
    { "SC0111", "struct *p;\n" MAIN },
    { "SC0113", "struct P { int a; };\nint main(void) { struct P p = { . = 1 }; return p.a; }\n" },
    { "SC0115", "struct P { int a; };\nint main(void) { struct P p = { .a = 0 }; return p.1; }\n" },
    { "SC0116", "int main(void) { int = 3; return 0; }\n" },
    { "SC0117", "int main(void) { goto ; }\n" },
    { "SC0118", "[[sc::drop(d)]] struct P;\n" MAIN },
    { "SC0119", "struct P { int; };\n" MAIN },
    { "SC0121", "int = 3;\n" MAIN },
    { "SC0122", "int main(void) { arena A { int *p = arena_alloc(1, int); (void)p; } return 0; }\n" },
    { "SC0123", "int main(void) { arena { } return 0; }\n" },
    { "SC0127", "enum E { 1 };\n" MAIN },
    { "SC0201", "union U { int a; float b; };\n" MAIN },
    { "SC0208", "int f(int[_Slice] _Owned s) { s = s[1..2]; return 0; }\n" MAIN },
    { "SC0211", "enum Missing e;\n" MAIN },
    { "SC0213", "int main(void) { int a = 1; return *a; }\n" },
    { "SC0216", "struct P { int a; };\nint main(void) { struct P p = { .a = 0 }; return p.b; }\n" },
    { "SC0218", "int main(void) { int a = 1; return _Take(a); }\n" },
    { "SC0222", "int main(void) { goto end; return 0; }\n" },
    { "SC0235", DROPPED "int main(void) { struct R r = { .v = 1 }; { int r = 2; return r - 2; } }\n" },
    { "SC0236", "int main(void) { switch (1) { case 1: defer (void)0; break; default: break; } return 0; }\n" },
    { "SC0246", "[[sc::packed]] struct P { unsigned char a; int b; };\n"
                "int main(void) { struct P p = { .a = 1, .b = 2 }; int *q = &p.b; return *q; }\n" },
    { "SC0305", "enum T { A, B };\n"
                "[[sc::tagged_by(t)]] struct U {\n"
                "    enum T t;\n"
                "    union { [[sc::when(A)]] int *_Owned _Nullable p; [[sc::when(B)]] int n; };\n"
                "};\n"
                "static int f(struct U u) {\n"
                "    if (u.t == A) { int *_Owned _Nullable q = _Take(u.p); (void)q; }\n"
                "    return 0;\n"
                "}\n" MAIN },
};

/* Commands, in a directory with a package but no lockfile. */
static const struct { const char *code; const char *args[6]; } COMMANDS[] = {
    { "SC0005", { "check", "missing.sc" } },
    { "SC0007", { "check", "--target=nowhere", "missing.sc" } },
    { "SC0901", { "pkg", "init", "--name", "again" } },
    { "SC0902", { "pkg", "add" } },
    { "SC0904", { "pkg", "check", "--locked" } },
    { "SC0905", { "pkg", "add", "thing", "--registry", "nowhere" } },
};

/* No program is known to reach these: another check comes first. They stay in
 * case that check misses something. */
static const char *const GUARDS[] = {
    "SC0126", /* the parser looks for the name before it reads a definition */
    "SC0303", /* no name is in scope after its variable was dropped */
};

typedef struct Uses {
    bool *seen;  /* one for each row */
    bool quoted; /* count only "SC0401" and SC0401], and require a row */
} Uses;

static bool is_digits(const char *s, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

static void find_codes(const char *path, const char *text, const Uses *uses) {
    for (const char *p = text; (p = strstr(p, "SC")) != nullptr; p += 2) {
        if (!is_digits(p + 2, 4) || is_digits(p + 6, 1)) continue;
        if (uses->quoted && p[6] != '"' && p[6] != ']') continue;
        char code[7] = {};
        memcpy(code, p, 6);
        const ScDiagCode *row = sc_diag_code(code);
        if (row != nullptr) {
            uses->seen[row - SC_DIAG_CODES] = true;
        } else if (uses->quoted) {
            fprintf(stderr, "FAIL [diag_codes] %s reports %s, which has no row\n", path, code);
            ++failures;
        }
    }
}

static void read_tree(const char *directory, const Uses *uses) {
    DIR *dir = opendir(directory);
    REQUIRE(dir != nullptr);
    for (const struct dirent *entry; (entry = readdir(dir)) != nullptr;) {
        if (entry->d_name[0] == '.' || strncmp(entry->d_name, "diag_codes", 10) == 0) continue;
        char path[1024];
        int length = snprintf(path, sizeof path, "%s/%s", directory, entry->d_name);
        REQUIRE(length > 0 && (size_t)length < sizeof path);
        const char *dot = strrchr(entry->d_name, '.');
        if (dot == nullptr) {
            read_tree(path, uses);
        } else if (strcmp(dot, ".c") == 0 || strcmp(dot, ".h") == 0 || strcmp(dot, ".sc") == 0) {
            Blob text = read_file(path);
            find_codes(path, text.data, uses);
            free(text.data);
        }
    }
    closedir(dir);
}

static void expect_all(const bool *seen, const char *what) {
    for (size_t i = 0; i < SC_DIAG_CODE_COUNT; ++i) {
        if (seen[i] || SC_DIAG_CODES[i].retired) continue;
        fprintf(stderr, "FAIL [diag_codes] %s: %s\n", SC_DIAG_CODES[i].code, what);
        ++failures;
    }
}

static void check_docs(void) {
    Blob file = read_file("docs/DIAGNOSTICS.md");
    const char *docs = file.data;
    size_t rows = 0;
    for (const char *p = docs; (p = strstr(p, "\n| `SC")) != nullptr; ++p) {
        if (is_digits(p + 6, 4) && strncmp(p + 10, "` | ", 4) == 0) ++rows;
    }
    if (rows != SC_DIAG_CODE_COUNT) {
        fprintf(stderr, "FAIL [diag_codes] docs/DIAGNOSTICS.md has %zu codes in its table, not %zu\n", rows, SC_DIAG_CODE_COUNT);
        ++failures;
    }
    for (size_t i = 0; i < SC_DIAG_CODE_COUNT; ++i) {
        const ScDiagCode *row = &SC_DIAG_CODES[i];
        if (i > 0 && strcmp(SC_DIAG_CODES[i - 1].code, row->code) >= 0) {
            fprintf(stderr, "FAIL [diag_codes] %s is out of order\n", row->code);
            ++failures;
        }
        char line[256];
        int length = snprintf(line, sizeof line, "\n| `%s` |%s | %s |\n", row->code, row->memory_safety ? " **M**" : "", row->summary);
        REQUIRE(length > 0 && (size_t)length < sizeof line);
        if (strstr(docs, line) != nullptr) continue;
        fprintf(stderr, "FAIL [diag_codes] docs/DIAGNOSTICS.md needs this line:%s", line);
        ++failures;
    }
    free(file.data);
}

static void check_commands(const char *compiler) {
    TestDir dir = make_test_dir("diag_codes");
    write_file(test_path(&dir, "main.sc").text, MAIN);
    write_file(test_path(&dir, "safec23.toml").text,
               "schema = 1\n[package]\nname = \"p\"\nversion = \"0.1.0\"\nedition = \"2026\"\nlicense = \"MIT\"\nsafety = \"pure\"\n"
               "[[bin]]\nname = \"p\"\nentry = \"main.sc\"\n");
    char *binary = realpath(compiler, nullptr);
    REQUIRE(binary != nullptr);
    const RunOptions in_dir = { .cwd = dir.path, .seconds = 60 };
    for (size_t i = 0; i < sizeof COMMANDS / sizeof COMMANDS[0]; ++i) {
        const char *argv[8] = { binary };
        for (size_t a = 0; a < 6; ++a) argv[a + 1] = COMMANDS[i].args[a];
        Result r = run_command_options(argv, in_dir);
        const ScDiagCode *row = sc_diag_code(COMMANDS[i].code);
        char head[32], help[256];
        snprintf(head, sizeof head, "error[%s]: ", COMMANDS[i].code);
        snprintf(help, sizeof help, "\n   = help: %s\n", row->help != nullptr ? row->help : "");
        if (r.status == 0 || strstr(r.err.data, head) != r.err.data || (row->help != nullptr && strstr(r.err.data, help) == nullptr)) {
            fprintf(stderr, "FAIL [diag_codes] expected %swith its help, got status %d and:\n%s\n", head, r.status, r.err.data);
            ++failures;
        }
        free_result(r);
    }
    remove_test_dir(&dir);
    free(binary);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    bool *reported = calloc(SC_DIAG_CODE_COUNT, sizeof(bool)), *tested = calloc(SC_DIAG_CODE_COUNT, sizeof(bool));
    REQUIRE(reported != nullptr && tested != nullptr);
    read_tree("src", &(Uses){ .seen = reported, .quoted = true });
    expect_all(reported, "nothing in src reports it");
    read_tree("tests", &(Uses){ .seen = tested });
    for (size_t i = 0; i < sizeof PROGRAMS / sizeof PROGRAMS[0]; ++i) {
        tested[sc_diag_code(PROGRAMS[i].code) - SC_DIAG_CODES] = true;
        expect_fail(PROGRAMS[i].code, PROGRAMS[i].program, PROGRAMS[i].code);
    }
    for (size_t i = 0; i < sizeof COMMANDS / sizeof COMMANDS[0]; ++i) tested[sc_diag_code(COMMANDS[i].code) - SC_DIAG_CODES] = true;
    for (size_t i = 0; i < sizeof GUARDS / sizeof GUARDS[0]; ++i) tested[sc_diag_code(GUARDS[i]) - SC_DIAG_CODES] = true;
    expect_all(tested, "no test names it");
    check_docs();
    check_commands(argv[1]);
    free(reported);
    free(tested);
    if (failures != 0) return 1;
    printf("PASS [diag_codes] %zu codes are in the table, the sources, the docs and the tests\n", SC_DIAG_CODE_COUNT);
    return 0;
}

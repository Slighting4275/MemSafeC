#ifndef SC_TEST_CHECK_H
#define SC_TEST_CHECK_H

/* What the compiler says about a program held in memory. It runs the same front end as
 * `safec23 check`, so a program that is accepted here is one that either backend may lower. */

#include "driver/frontend.h"
#include "test_process.h"

typedef struct CheckInput {
    const char *name; /* The file name in messages. */
    const char *text; /* One source, or null to use sources. */
    const ScFrontendSource *sources;
    size_t source_count;
    const char *const *include_dirs;
    size_t include_dir_count;
    bool want_c;      /* Fill in Checked.c_source. */
    bool want_native; /* Fill in Checked.native_lowers. */
} CheckInput;

typedef struct Checked {
    bool ok;
    Blob messages;
    Blob c_source;      /* Backend A's C23, if wanted and ok. */
    bool native_lowers; /* If wanted and ok; native lowering's messages are in messages too. */
} Checked;

/* Release with free_checked. */
Checked check_program(CheckInput input);
void free_checked(Checked checked);

/* True if the messages hold error[code]. */
bool reports_error(const Checked *checked, const char *code);

/* Each fails the test with the program's messages if the answer is another one. */
void expect_pass(const char *label, const char *text);
void expect_fail(const char *label, const char *text, const char *code);
/* The program is accepted, but native code refuses it with code. */
void expect_no_native(const char *label, const char *text, const char *code);
void expect_sources_pass(const char *label, const ScFrontendSource *sources, size_t count);
void expect_sources_fail(const char *label, const ScFrontendSource *sources, size_t count, const char *code);

/* A copy of the body of the function that emitted C defines with this return type, such as
 * "static void", and name. The test fails if there is none. */
char *c_function_body(const char *code, const char *type, const char *name);
/* Every string of want occurs in text, each after the one before it; null-terminated. */
void expect_in_order(const char *label, const char *text, const char *const want[]);
void expect_absent(const char *label, const char *text, const char *unwanted);

#endif

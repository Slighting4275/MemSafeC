#ifndef SC_TESTS_NATIVE_HARNESS_H
#define SC_TESTS_NATIVE_HARNESS_H

/*
 * Shared support for the native test runners (run_m4, run_m5a-d): process
 * results in the runners' historical shape, tool detection, text buffers,
 * Mach-O code-signature verification, and the x86-64 / AArch64 / Fil-C
 * differential build-and-run.
 */

#include "test_process.h"

#include <stdint.h>
#include <stdio.h>

typedef struct ScProcResult {
    int exit_code;
    char *stdout_buf;
    char *stderr_buf;
} ScProcResult;

ScProcResult proc_result(Result r);
void sc_proc_free(ScProcResult *r);

/* True if `which tool` succeeds. Cached per tool name. */
bool has_tool(const char *tool);
bool file_exists(const char *path);
/* True if every CPU in /proc/cpuinfo lists the avx2 flag. */
bool host_has_avx2(void);
/* Writes text to path, or exits with a FAIL line. */
void write_text_file(const char *path, const char *text);

typedef struct Buf {
    char *p;
    size_t len, cap;
} Buf;

[[gnu::format(printf, 2, 3)]] void bp(Buf *b, const char *fmt, ...);
/* Writes the buffer to path, or exits with a FAIL line. */
void write_buf(const char *path, const Buf *b);

/* Verifies a Mach-O executable's ad-hoc LC_CODE_SIGNATURE: header and PIE
 * flag, load commands, SuperBlob, CodeDirectory metadata, one SHA-256 slot per
 * page of the signed range, and every page hash. Returns nullptr and the page
 * count when valid, else what is wrong. */
const char *macho_signature_error(const char *path, uint32_t page_size, uint32_t *pages_out);

/*
 * Builds src natively for x86-64 Linux and AArch64 Linux and through
 * verify-filc, runs each with args (AArch64 under qemu-aarch64 when installed),
 * and checks every exit status equals expected. out_stem names the outputs
 * (<stem>_x64, <stem>_a64, <stem>_filc). On a failure prints
 * "FAIL <name> <backend> ..." and returns false.
 */
bool nh_triple(const char *compiler, const char *name, const char *src, const char *out_stem,
               const char *const args[], int expected);

/*
 * One generated program against the C side of its ABI, on each target. The
 * compiler links no foreign objects, so for each retained object of the C side
 * (<dir>/c_x64.o, c_x64_gcc.o, c_a64.o and c_win.obj) this checks that linking
 * it is refused (SC0008), then builds <dir>/<name>_cases.sc alone and runs it:
 * x86-64, AArch64 under qemu-aarch64, Windows under wine, and verify-filc.
 * report gets the exit status of each run. Returns how many steps failed
 * before a run: an object that is missing, linked or a build that failed.
 */
typedef struct NhMatrix {
    const char *tag; /* "M5a ABI", for messages */
    const char *dir;
    const char *name;
    void (*report)(const char *label, int exit_code);
} NhMatrix;
int nh_checked_matrix(const char *compiler, const NhMatrix *matrix);

#endif /* SC_TESTS_NATIVE_HARNESS_H */

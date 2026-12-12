/*
 * M5c: v0.5.0 -> v4.7.0 drift and soundness audit gate (Fil-C C23 runner).
 *
 * 1. Static verdicts: every audited safe-mode misuse is rejected with its
 *    diagnostic (SC0225 raw built-ins, SC0226 unreviewed FFI, SC0207 mutable
 *    globals and static locals, SC0203/SC0214 function pointers, SC0240
 *    names in the compiler's reserved _sc_ prefix, SC0401 overlapping sc_memcpy, SC0402 dangling return, SC0502/SC0504 forged
 *    tagged-union tags) and every legitimate use of
 *    a Keep built-in is accepted.
 *
 * 2. Runtime traps: division, remainder, shift, bounds and --trap-overflow
 *    probes give the same exit status (value or trap) on Backend A (cc),
 *    native x86-64, native AArch64 (qemu-aarch64) and the --verify-filc oracle,
 *    with and without --trap-overflow.
 *
 * 3. Integer semantics differential: generated programs mixing every integer
 *    width and signedness through casts, promotions, the usual arithmetic
 *    conversions, compound assignment and ++/-- print identical output on all
 *    backends, and under --trap-overflow trap at the same statement.
 *
 * 4. Built-in edge differential: sc_parse_i64, bit built-ins, sc_abs_i64,
 *    sc_clamp_i64, sc_sqrt (bit-exact) and sc_print_f64 (nan / inf / ovf /
 *    rounding) print a fixed golden string on all backends.
 *
 * 5. Driver: a hostile -o path is never passed to a shell, and the runtime
 *    headers are found when the compiler runs outside the repository root.
 *
 * 6. ABI boundary: narrow integer returns from C (whose upper register bits
 *    the ABI leaves unspecified) and narrow arguments from C keep their values
 *    in native code on x86-64 and AArch64.
 *
 * 7. Drop glue: the drop glue probes and a value destructor run through an
 *    owned pointer print each destructor run in native code for SSE2, AVX2
 *    (under qemu-x86_64 when the host lacks it), AArch64 and Win64 (wine).
 *    A C ABI fixture supplies a nonempty owned slice on those four native
 *    configurations, Backend A and Fil-C.
 *
 * SC_M5C_SEED=<n> selects another set of generated programs for section 3.
 */
#define _POSIX_C_SOURCE 200809L

#include "native_harness.h"
#include "test_process.h"

#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static constexpr char SC_BIN[] = "./build/safec23";
#define WORK "build/m5c_gate"
static constexpr int TRAP = -1000;

/* Runs argv (in directory cwd when non-null), capturing stdout and stderr. */
static ScProcResult run_cmd_in(const char *cwd, const char *const argv[]) {
    Result r = run_command_options(argv, (RunOptions){ .cwd = cwd, .null_stdin = true });
    return (ScProcResult){ .exit_code = r.status, .stdout_buf = r.out.data, .stderr_buf = r.err.data };
}

static ScProcResult run_cmd(const char *const argv[]) { return run_cmd_in(nullptr, argv); }

/* A checker that never reaches its fixed point would hang the suite: the
 * static verdicts give the compiler a minute, then count it as failed. */
static ScProcResult run_check(const char *const argv[]) {
    Result r = run_command_options(argv, (RunOptions){ .seconds = 60, .null_stdin = true });
    return (ScProcResult){ .exit_code = r.status, .stdout_buf = r.out.data, .stderr_buf = r.err.data };
}

/* A signal, or the shell-style 128+signal status of a trapped child (SIGILL,
 * SIGTRAP, SIGABRT, SIGFPE), counts as a trap. */
static bool is_trap(int code) {
    return code < 0 || code == 132 || code == 133 || code == 134 || code == 136;
}


static int g_failures = 0;

static void fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("FAIL ", stdout);
    vprintf(fmt, ap);
    fputc('\n', stdout);
    va_end(ap);
    ++g_failures;
}

/* ------------------------------------------------------------------------ */
/* Backends                                                                  */
/* ------------------------------------------------------------------------ */

typedef enum BackendKind { BK_CC, BK_NATIVE_X64, BK_NATIVE_A64, BK_FILC } BackendKind;

typedef struct Backend {
    BackendKind kind;
    const char *name;
    bool available;
} Backend;

static Backend g_backends[] = {
    { BK_CC,         "Backend A (cc)",            true  },
    { BK_NATIVE_X64, "native x86-64",             true  },
    { BK_NATIVE_A64, "native AArch64 (qemu)",     false },
    { BK_FILC,       "--verify-filc oracle",      false },
};
static constexpr size_t N_BACKENDS = sizeof g_backends / sizeof g_backends[0];

/* Builds src_path for backend b into out_path. Returns the compiler's exit code. */
static int build_for(const Backend *b, const char *src_path, const char *out_path, bool trap_ovf, char **err) {
    const char *argv[12];
    size_t n = 0;
    argv[n++] = SC_BIN;
    if (b->kind == BK_FILC) {
        argv[n++] = "verify-filc";
    } else {
        argv[n++] = "build";
        argv[n++] = b->kind == BK_CC ? "--backend=cc" : "--backend=native";
        if (b->kind == BK_NATIVE_A64) argv[n++] = "--target=aarch64-linux-gnu";
    }
    if (trap_ovf) argv[n++] = "--trap-overflow";
    argv[n++] = "-o";
    argv[n++] = out_path;
    argv[n++] = src_path;
    argv[n] = nullptr;
    ScProcResult r = run_cmd(argv);
    int rc = r.exit_code;
    if (err != nullptr) {
        *err = r.stderr_buf;
        r.stderr_buf = nullptr;
    }
    sc_proc_free(&r);
    return rc;
}

static ScProcResult run_built(const Backend *b, const char *exe) {
    if (b->kind == BK_NATIVE_A64) {
        const char *argv[] = { "qemu-aarch64", exe, nullptr };
        return run_cmd(argv);
    }
    const char *argv[] = { exe, nullptr };
    return run_cmd(argv);
}

/* ------------------------------------------------------------------------ */
/* 1. Static verdicts                                                        */
/* ------------------------------------------------------------------------ */

#define HDR "#include <stdint.h>\n#include <stddef.h>\n"

typedef struct StaticCase {
    const char *name;
    const char *expect; /* diagnostic code, or nullptr: must be accepted */
    const char *src;
} StaticCase;

/* Tagged unions: safe code can't forge a tag (initializers, variant writes,
 * borrows of a variant or of the tag, stale tests). A shared prelude. */
#define TAGGED HDR \
    "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n" \
    "void tok_drop(struct Tok *t) { (void)t; }\n" \
    "enum Kind : uint8_t { K_NUM = 0, K_PTR = 1, K_TOK = 2 };\n" \
    "[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_PTR)]] int64_t *_Owned _Nullable p; [[sc::when(K_TOK)]] struct Tok t; }; };\n" \
    "enum Z : uint8_t { Z_PTR = 0, Z_NUM = 1 };\n" \
    "[[sc::tagged_by(tag)]] struct Zv { enum Z tag; union { [[sc::when(Z_PTR)]] int64_t *_Owned p; [[sc::when(Z_NUM)]] int64_t n; }; };\n" \
    "struct W { struct Val v; int64_t k; };\n" \
    "void takev(struct Val v) { (void)v.tag; }\n" \
    ""

static const StaticCase STATIC_CASES[] = {
    { "array ownership: move through array parameter", "SC0307", HDR
      "void sink(int64_t *_Owned _Nullable p) { (void)p; }\n"
      "void f(int64_t *_Owned _Nullable a[2]) { sink(a[0]); }\nint main(void) { return 0; }\n" },
    { "array ownership: move through slice", "SC0307", HDR
      "void sink(int64_t *_Owned _Nullable p) { (void)p; }\n"
      "void f(int64_t *_Owned _Nullable a[_Slice]) { sink(a[0]); }\nint main(void) { return 0; }\n" },
    { "array ownership: take with unset index", "SC0301", HDR
      "void sink(int64_t *_Owned _Nullable p) { (void)p; }\n"
      "void f(int64_t *_Owned _Nullable a[2]) { size_t i; sink(_Take(a[i])); }\nint main(void) { return 0; }\n" },
    { "array ownership: take from a const slot", "SC0229", HDR
      "void sink(int64_t *_Owned _Nullable p) { (void)p; }\n"
      "void f(int64_t * const _Owned _Nullable a[2]) { sink(_Take(a[0])); }\nint main(void) { return 0; }\n" },
    { "array ownership: overwrite after moving the root in the RHS", "SC0302", HDR
      "struct Box { int64_t * _Owned _Nullable rows[_Slice] _Owned; };\n"
      "int64_t *_Owned _Nullable replace(struct Box b) { (void)b; return nullptr; }\n"
      "void f(struct Box b) { b.rows[0] = replace(b); }\nint main(void) { return 0; }\n" },
    { "array ownership: owning array without initializer", "SC0301", HDR
      "int main(void) { int64_t *_Owned _Nullable a[2]; return 0; }\n" },
    { "array ownership: non-brace initializer", "SC0214", HDR
      "void f(int64_t *_Owned _Nullable a[2]) { int64_t *_Owned _Nullable b[2] = a; }\n"
      "int main(void) { return 0; }\n" },
    { "array ownership: compound literal", "SC0214", HDR
      "typedef int64_t *_Owned _Nullable Row[2]; int main(void) { (void)(Row){nullptr, nullptr}; return 0; }\n" },
    { "array ownership: array return", "SC0214", HDR
      "typedef int64_t *_Owned _Nullable Row[2]; Row f(void); int main(void) { return 0; }\n" },
    { "array ownership: static storage", "SC0207", HDR
      "int main(void) { static int64_t * const _Owned _Nullable a[2] = {}; return 0; }\n" },
    { "array ownership: global storage", "SC0207", HDR
      "int64_t * const _Owned _Nullable a[2] = {}; int main(void) { return 0; }\n" },
    { "array ownership: goto skips initialization", "SC0221", HDR
      "int main(void) { goto out; int64_t *_Owned _Nullable a[2] = {}; out: return 0; }\n" },
    { "array ownership: move a local element", "SC0306", HDR
      "void sink(int64_t *_Owned _Nullable p) { (void)p; }\n"
      "int main(void) { int64_t *_Owned _Nullable a[2] = {}; sink(a[0]); return 0; }\n" },
    { "array ownership: overwrite an unset nested field", "SC0301", HDR
      "struct Box { int64_t *_Owned _Nullable rows[2][2]; };\n"
      "int main(void) { struct Box b; b.rows[0][1] = nullptr; return 0; }\n" },
    { "array ownership: overwrite a nested field after its RHS moves the owner", "SC0302", HDR
      "struct Box { int64_t *_Owned _Nullable rows[2][2]; };\n"
      "int64_t *_Owned _Nullable replace(struct Box b) { (void)b; return nullptr; }\n"
      "int main(void) { struct Box b = {}; b.rows[0][1] = replace(b); return 0; }\n" },
    { "array ownership: omitted tagged element selects nonnullable payload", "SC0214", TAGGED
      "int main(void) { struct Zv a[2] = { { .tag = Z_NUM, .n = 1 } }; return 0; }\n" },
    { "array ownership: custom destructor array field", "SC0238", HDR
      "[[sc::drop(clean)]] struct Box { int64_t *_Owned _Nullable rows[2]; };\n"
      "void clean(struct Box *b) { (void)b; } int main(void) { return 0; }\n" },
    { "array ownership: const by-value elements cannot be dropped in place", "SC0229", TAGGED
      "int main(void) { const struct Tok a[2] = {}; return 0; }\n" },
    { "array ownership: take requires a nonnull borrowed container", "SC0501", HDR
      "struct Box { int64_t *_Owned _Nullable rows[2]; };\n"
      "void sink(int64_t *_Owned _Nullable p) { (void)p; }\n"
      "void f(struct Box *_Nullable b) { sink(_Take(b->rows[0])); }\nint main(void) { return 0; }\n" },
    /* (ptr, len) built-ins: Keep with a static extent proof, else __unsafe */
    { "memset past array",        "SC0225", HDR "int main(void) { uint8_t a[4] = {}; sc_memset(a, 1, 4096); return a[0]; }\n" },
    { "memset past &a[k]",        "SC0225", HDR "int main(void) { uint8_t a[16] = {}; sc_memset(&a[8], 0, 9); return 0; }\n" },
    { "memset runtime length",    "SC0225", HDR "int main(int argc, char **argv) { uint8_t a[16] = {}; size_t n = (size_t)argc; sc_memset(a, 0, n); return 0; }\n" },
    { "memcpy past dest",         "SC0225", HDR "int main(void) { uint8_t a[4] = {}; uint8_t b[64] = {}; sc_memcpy(a, b, 64); return a[0]; }\n" },
    { "memcmp past both",         "SC0225", HDR "int main(void) { uint8_t a[4] = {}; uint8_t b[4] = {}; return sc_memcmp(a, b, 100); }\n" },
    { "fnv1a64 past array",       "SC0225", HDR "int main(void) { uint8_t a[4] = {}; uint64_t h = sc_fnv1a64(a, 4096); return (int)h; }\n" },
    { "getrandom past array",     "SC0225", HDR "int main(void) { uint8_t a[4] = {}; int64_t n = sc_getrandom(a, 4096); return (int)n; }\n" },
    { "read_stdin past array",    "SC0225", HDR "int main(void) { uint8_t a[4] = {}; int64_t n = sc_read_stdin(a, 4096); return (int)n; }\n" },
    { "write_stdout past array",  "SC0225", HDR "int main(void) { char a[4] = {}; int64_t n = sc_write_stdout(a, 4096); return (int)n; }\n" },
    { "read_fd past array",       "SC0225", HDR "int main(void) { uint8_t a[4] = {}; int32_t fd = sc_open_read(\"/proc/version\"); int64_t n = sc_read_fd(fd, a, 4096); return (int)n; }\n" },
    { "write_fd past array",      "SC0225", HDR "int main(void) { uint8_t a[4] = {}; int64_t n = sc_write_fd(1, a, 4096); return (int)n; }\n" },
    /* NUL-string built-ins: literal provenance only */
    { "strlen of char array",     "SC0225", HDR "int main(void) { char a[4] = {(char)65, (char)65, (char)65, (char)65}; return (int)sc_strlen(a); }\n" },
    { "print of char array",      "SC0225", HDR "int main(void) { char a[2] = {(char)65, (char)65}; return (int)sc_print(a); }\n" },
    { "parse_i64 of char array",  "SC0225", HDR "int main(void) { char a[2] = {(char)49, (char)50}; return (int)sc_parse_i64(a); }\n" },
    { "str_eq of char array",     "SC0225", HDR "int main(void) { char a[2] = {(char)65, (char)65}; return sc_str_eq(a, \"AA\") ? 1 : 0; }\n" },
    { "string ptr reassigned",    "SC0225", HDR "int main(void) { char buf[2] = {(char)65, (char)66}; const char *m = \"ok\"; for (int i = 0; i < 2; i++) { sc_print(m); __unsafe { m = &buf[0]; } } return 0; }\n" },
    { "string ptr address-taken", "SC0225", HDR "int main(void) { const char *m = \"ok\"; const char **pm = &m; sc_print(m); return 0; }\n" },
    /* page built-ins: Gate */
    { "pages use-after-free",     "SC0225", HDR "int main(void) { uint8_t *p = sc_alloc_pages(4096); sc_free_pages(p, 4096); uint8_t v = *p; return v; }\n" },
    { "pages double free",        "SC0225", HDR "int main(void) { uint8_t *p = sc_alloc_pages(4096); sc_free_pages(p, 4096); sc_free_pages(p, 4096); return 0; }\n" },
    { "pages wrong length",       "SC0225", HDR "int main(void) { uint8_t *p = sc_alloc_pages(4096); sc_free_pages(p, 1 << 30); return 0; }\n" },
    { "pages foreign pointer",    "SC0225", HDR "int main(void) { uint8_t a[4] = {}; sc_free_pages(a, 4096); return 0; }\n" },
    /* FFI: unreviewed foreign functions need __unsafe or a reviewed contract */
    { "extern call",              "SC0226", HDR "extern int64_t c_func(int64_t x);\nint main(void) { return (int)c_func(1); }\n" },
    { "extern call with pointer", "SC0226", HDR "extern void c_fill(uint8_t *p);\nint main(void) { uint8_t a[1] = {}; c_fill(a); return a[0]; }\n" },
    { "draft contract",           "SC0226", HDR "[[sc::ffi_contract(\"draft_review_required\")]]\nextern int64_t c_func(int64_t x);\nint main(void) { return (int)c_func(1); }\n" },
    { "extern function address",  "SC0226", HDR "extern int64_t c_func(int64_t x);\nint main(void) { int64_t (*fp)(int64_t) = c_func; return 0; }\n" },
    /* globals, statics, function pointers, borrows (Keep: already enforced) */
    { "mutable global write",     "SC0207", HDR "int64_t counter = 0;\nint main(void) { counter = counter + 1; return (int)counter; }\n" },
    { "mutable global read",      "SC0207", HDR "int64_t counter = 0;\nint main(void) { return (int)counter; }\n" },
    { "mutable static local",     "SC0207", HDR "int main(void) { static int64_t n = 0; n = n + 1; return (int)n; }\n" },
    { "fn pointer in global",     "SC0207", HDR "int64_t f(int64_t x) { return x; }\nint64_t (*g)(int64_t) = f;\nint main(void) { return (int)g(1); }\n" },
    { "fn pointer forged cast",   "SC0203", HDR "int main(void) { int64_t (*fp)(int64_t) = (int64_t (*)(int64_t))(uint64_t)4096; return (int)fp(1); }\n" },
    { "fn pointer null call",     "SC0214", HDR "int64_t f(int64_t x) { return x; }\nint main(void) { int64_t (*fp)(int64_t) = nullptr; return (int)fp(1); }\n" },
    /* A static local with no initializer is zero-filled, so it counts as
     * initialized; one that would hold a zeroed non-nullable pointer stays
     * rejected, directly or in a field or element. */
    /* Call arguments are checked like initializers. Before, typeck checked
     * each argument on its own and never against its parameter: an integer
     * became a pointer (native segfault) and a borrow became an _Owned
     * parameter that the callee freed (cc: "double free or corruption"). */
    { "integer argument as pointer", "SC0214", HDR "static int64_t rd(int64_t *b) { return *b; }\nint main(int argc, char **argv) { (void)argv; return (int)rd((int64_t)argc + 4095); }\n" },
    { "borrow argument as owned", "SC0214", HDR "static void consume(int64_t *_Owned m) { (void)*m; }\nint main(void) { int64_t x = 5; consume(&x); return 0; }\n" },
    { "array argument as owned",  "SC0214", HDR "static void consume(int64_t *_Owned m) { (void)*m; }\nint main(void) { int64_t a[2] = { 1, 2 }; consume(a); return 0; }\n" },
    { "const array argument",     "SC0214", HDR "static void put(int64_t *p) { *p = 9; }\nint main(void) { const int64_t a[2] = { 1, 2 }; put(a); return (int)a[0]; }\n" },
    { "array of other elements",  "SC0214", HDR "static int64_t rd(int64_t *b) { return *b; }\nint main(void) { int32_t a[2] = { 1, 2 }; return (int)rd(a); }\n" },
    /* Was the "expanded_argument" case of tests/vrp/invalid_extent.sc, where
     * range analysis rejected the unmodeled call as an unproven extent. */
    { "slice as built-in fill byte", "SC0214", HDR "void f(const uint8_t[_Slice] s) { uint8_t a[8] = {}; sc_memset(a, s, 0); }\nint main(void) { return 0; }\n" },
    { "fn pointer call argument", "SC0214", HDR "static int64_t rd(int64_t *b) { return *b; }\nint main(int argc, char **argv) { (void)argv; int64_t (*f)(int64_t *) = rd; return (int)f((int64_t)argc + 4095); }\n" },
    { "narrowed borrow as owned argument", "SC0214", HDR "static void consume(int64_t *_Owned m) { (void)*m; }\nint main(void) { int64_t x = 1; int64_t *_Nullable b = &x; if (b != nullptr) consume(b); return 0; }\n" },
    /* Only nullability is left to the flow checker: a narrowed _Nullable value
     * must still match in every other way. */
    { "narrowed borrow as owned", "SC0214", HDR "int main(void) { int64_t x = 1; int64_t *_Nullable b = &x; if (b != nullptr) { int64_t *_Owned o = b; return (int)*o; } return 0; }\n" },
    { "narrowed const dropped",   "SC0214", HDR "int main(void) { const int64_t x = 1; const int64_t *_Nullable b = &x; if (b != nullptr) { int64_t *m = b; return (int)*m; } return 0; }\n" },
    { "ok: array arguments decay", nullptr, HDR "static int64_t rd(const int64_t *b) { return *b; }\nstatic void put(int64_t *p) { *p = 4; }\n"
      "int main(void) { int64_t a[2] = { 1, 2 }; const int64_t c[1] = { 3 }; put(a); return (int)(rd(a) + rd(c)) - 7; }\n" },
    { "ok: narrowed argument",    nullptr,  HDR "static int64_t rd(int64_t *b) { return *b; }\nint main(void) { int64_t x = 1; int64_t *_Nullable b = &x; if (b != nullptr) return (int)rd(b); return 0; }\n" },
    { "zeroed static pointer",    "SC0214", HDR "int main(void) { static int64_t *const p; return p == nullptr; }\n" },
    { "zeroed static field",      "SC0214", HDR "struct S { const int64_t *q; };\nint main(void) { static const struct S s; return s.q == nullptr; }\n" },
    { "zeroed static element",    "SC0214", HDR "int main(void) { static const int64_t *const a[2]; return a[1] == nullptr; }\n" },
    { "ok: zeroed static scalar", nullptr,  HDR "int main(void) { static const int64_t z; static const uint8_t a[3]; return (int)z + a[2]; }\n" },
    { "overlapping sc_memcpy",    "SC0401", HDR "int main(void) { uint8_t a[8] = {1, 2, 3, 4, 5, 6, 7, 8}; sc_memcpy(&a[1], &a[0], 7); return a[7]; }\n" },
    { "dangling return",          "SC0402", HDR "int64_t *bad(void) { int64_t x = 5; return &x; }\nint main(void) { return (int)*bad(); }\n" },
    /* legitimate uses (must be accepted) */
    { "ok: (ptr,len) proven",     nullptr,  HDR "int main(void) { uint8_t a[16] = {}; uint8_t b[16] = {}; sc_memset(&a[0], 7, 16); sc_memcpy(b, a, sizeof(b)); return sc_memcmp(&a[4], &b[4], 12); }\n" },
    { "ok: fd built-ins",         nullptr,  HDR "int main(void) { uint8_t buf[8] = {}; int32_t fd = sc_open_read(\"/proc/version\"); int64_t n = sc_read_fd(fd, &buf[2], 6); sc_close_fd(fd); return n >= 0 ? 0 : 1; }\n" },
    { "ok: getrandom array",      nullptr,  HDR "int main(void) { uint8_t seed[8] = {}; int64_t n = sc_getrandom(seed, 8); return n == 8 ? 0 : 1; }\n" },
    { "ok: literal strings",      nullptr,  HDR "int main(void) { const char *msg = \"hi\\n\"; sc_print(msg); sc_print(\"x\"); int64_t n = sc_write_stdout(\"abc\", 3); return (int)sc_strlen(msg) + (int)n - 6; }\n" },
    { "ok: reviewed contract",    nullptr,  HDR "[[sc::ffi_contract(\"reviewed: pure integer function\")]]\nextern int64_t c_func(int64_t x);\nint main(void) { return 0; }\n" },
    { "ok: pages in __unsafe",    nullptr,  HDR "int main(int argc, char **argv) { __unsafe { uint8_t *p = sc_alloc_pages(4096); p[0] = 1; sc_free_pages(p, 4096); } return 0; }\n" },
    { "ok: sc_exit skips defer",  nullptr,  HDR "int main(void) { defer sc_print(\"x\"); sc_exit(3); return 0; }\n" },
    { "tag: init mismatch", "SC0504", TAGGED "void f(void) { struct Val v = { .tag = K_PTR, .n = 4096 }; (void)v.tag; }\n" },
    { "tag: compound lit", "SC0504", TAGGED "void f(void) { struct Val v = (struct Val){ .tag = K_PTR, .n = 4096 }; (void)v.tag; }\n" },
    { "tag: compound arg", "SC0504", TAGGED "void f(void) { takev((struct Val){ .tag = K_PTR, .n = 4096 }); }\n" },
    { "tag: nested init", "SC0504", TAGGED "void f(void) { struct W w = { .v = { .tag = K_PTR, .n = 1 }, .k = 0 }; (void)w.k; }\n" },
    { "tag: positional", "SC0504", TAGGED "void f(void) { struct Val v = { K_PTR, 4096 }; (void)v.tag; }\n" },
    { "tag: nonconst tag", "SC0504", TAGGED "void f(enum Kind k) { struct Val v = { .tag = k, .n = 1 }; (void)v.tag; }\n" },
    { "tag: multi variant", "SC0504", TAGGED "void f(void) { struct Val v = { .tag = K_NUM, .n = 1, .p = nullptr }; (void)v.tag; }\n" },
    { "tag: omitted tag mm", "SC0504", TAGGED "void f(void) { struct Val v = { .t = { .v = 3 } }; (void)v.tag; }\n" },
    { "tag: empty nonnull", "SC0504", TAGGED "void f(void) { struct Zv z = {}; (void)z.tag; }\n" },
    { "tag: zero nonnull", "SC0504", TAGGED "void f(void) { struct Zv z = { 0 }; (void)z.tag; }\n" },
    { "tag: tag only nonnull", "SC0504", TAGGED "void f(void) { struct Zv z = { .tag = Z_PTR }; (void)z.tag; }\n" },
    { "tag: addr unproven", "SC0504", TAGGED "void f(struct Val v) { int64_t *q = &v.n; (void)q; }\n" },
    { "tag: addr arrow", "SC0504", TAGGED "void f(struct Val *p) { int64_t *q = &p->n; (void)q; }\n" },
    { "tag: write unproven", "SC0504", TAGGED "void f(struct Val v) { v.n = 4; }\n" },
    { "tag: write arrow", "SC0504", TAGGED "void f(struct Val *p) { p->n = 4; }\n" },
    { "tag: write sub", "SC0504", TAGGED "void f(struct Val *p) { p->t.v = 5; }\n" },
    { "tag: ok: init match", nullptr, TAGGED "void f(void) { struct Val v = { .tag = K_NUM, .n = 4096 }; (void)v.tag; }\n" },
    { "tag: ok: init omitted0", nullptr, TAGGED "void f(void) { struct Val v = { .n = 7 }; (void)v.tag; }\n" },
    { "tag: ok: init empty", nullptr, TAGGED "void f(void) { struct Val v = {}; (void)v.tag; }\n" },
    { "tag: ok: init tag only scalar", nullptr, TAGGED "void f(void) { struct Val v = { .tag = K_NUM }; (void)v.tag; }\n" },
    { "tag: ok: init nullable ptr", nullptr, TAGGED "void f(void) { struct Val v = { .tag = K_PTR, .p = nullptr }; (void)v.tag; }\n" },
    { "tag: ok: compound ok", nullptr, TAGGED "void f(void) { takev((struct Val){ .tag = K_TOK, .t = { .v = 1 } }); }\n" },
    { "tag: ok: nested ok", nullptr, TAGGED "void f(void) { struct W w = { .v = { .tag = K_NUM, .n = 1 }, .k = 0 }; (void)w.k; }\n" },
    { "tag: ok: positional ok", nullptr, TAGGED "void f(void) { struct Val v = { K_NUM, 4096 }; (void)v.tag; }\n" },
    { "tag: ok: write proven", nullptr, TAGGED "void f(struct Val v) { if (v.tag == K_NUM) { v.n = 4; } }\n" },
    { "tag: ok: write proven arrow", nullptr, TAGGED "void f(struct Val *p) { if (p->tag == K_NUM) { p->n = 4; } }\n" },
    { "tag: ok: addr proven", nullptr, TAGGED "void f(struct Val v) { if (v.tag == K_NUM) { int64_t *q = &v.n; (void)q; } }\n" },
    { "tag: ok: read proven", nullptr, TAGGED "int64_t f(struct Val v) { if (v.tag == K_NUM) { return v.n; } return 0; }\n" },
    { "tag: ok: unsafe mismatch", nullptr, TAGGED "void f(void) { __unsafe { struct Val v = { .tag = K_TOK, .n = 3 }; (void)v.tag; } }\n" },
    { "tag: ok: unsafe write", nullptr, TAGGED "void f(struct Val v) { __unsafe { v.n = 4; } }\n" },
    { "tag: ok: unsafe tag", nullptr, TAGGED "void f(struct Val v) { __unsafe { v.tag = K_TOK; } }\n" },
    { "tag: ok: unsafe addr", nullptr, TAGGED "void f(struct Val v) { __unsafe { int64_t *q = &v.n; (void)q; } }\n" },
    { "tag: ok: whole assign", nullptr, TAGGED "void f(struct Val v, struct Val w) { v = w; (void)v.tag; }\n" },
    { "tag: ok: tag compare", nullptr, TAGGED "bool f(struct Val v) { return v.tag == K_PTR; }\n" },
    { "tag: ok: arrow const switch", nullptr, TAGGED "int64_t f(const struct Val *p) { switch (p->tag) { case K_NUM: sc_print(\"x\"); return p->n; default: return 0; } }\n" },
    { "tag: ok: arrow const call", nullptr, TAGGED "int64_t f(const struct Val *p) { if (p->tag == K_NUM) { sc_print(\"x\"); return p->n; } return 0; }\n" },
    { "tag: ok: arrow mut fieldwrite", nullptr, TAGGED "int64_t f(struct Val *p) { if (p->tag == K_NUM) { p->n = 4; return p->n; } return 0; }\n" },
    { "tag: ok: field borrow keeps", nullptr, TAGGED "int64_t f(struct Val v) { if (v.tag == K_NUM) { int64_t *q = &v.n; *q = 5; return v.n; } return 0; }\n" },
    { "tag: ok: const borrow keeps", nullptr, TAGGED "int64_t f(struct Val v) { if (v.tag == K_NUM) { const struct Val *q = &v; (void)q->tag; return v.n; } return 0; }\n" },
    { "tag: arrow mut call", "SC0504", TAGGED "int64_t f(struct Val *p) { if (p->tag == K_NUM) { sc_print(\"x\"); return p->n; } return 0; }\n" },
    { "tag: arrow whole write", "SC0504", TAGGED "int64_t f(struct Val *p, struct Val w) { if (p->tag == K_NUM) { *p = w; return p->n; } return 0; }\n" },
    { "tag: alias whole write", "SC0504", TAGGED "int64_t f(struct Val *p, struct Val w) { if (p->tag == K_NUM) { struct Val *q = p; *q = w; return p->n; } return 0; }\n" },
    { "tag: stale mut borrow", "SC0504", TAGGED "int64_t f(struct Val v) { if (v.tag == K_NUM) { struct Val *q = &v; (void)q; return v.n; } return 0; }\n" },
    { "tag: nested base", "SC0504", TAGGED "int64_t f(struct W w) { if (w.v.tag == K_NUM) { return w.v.n; } return 0; }\n" },
    { "tag: tag addr arrow", "SC0502", TAGGED "void f(struct Val *p) { enum Kind *t = &p->tag; (void)t; }\n" },
    { "tag: tag addr dot", "SC0502", TAGGED "void f(struct Val v) { enum Kind *t = &v.tag; (void)t; }\n" },
    { "tag: ok: tag addr unsafe", nullptr, TAGGED "void f(struct Val v) { __unsafe { enum Kind *t = &v.tag; (void)t; } }\n" },
    /* SC0240: the _sc_ prefix belongs to the compiler's hidden names */
    { "reserved: local",          "SC0240", HDR "int main(void) { int64_t _sc_new = 1; return (int)_sc_new; }\n" },
    { "reserved: unsafe local",   "SC0240", HDR "int main(void) { __unsafe { int64_t _sc_old = 1; (void)_sc_old; } return 0; }\n" },
    { "reserved: parameter",      "SC0240", HDR "static int64_t f(int64_t _sc_x) { return _sc_x; }\nint main(void) { return (int)f(0); }\n" },
    { "reserved: function",       "SC0240", HDR "static int64_t _sc_f(void) { return 0; }\nint main(void) { return (int)_sc_f(); }\n" },
    { "reserved: global",         "SC0240", HDR "static const int64_t _sc_g = 0;\nint main(void) { return (int)_sc_g; }\n" },
    { "reserved: field",          "SC0240", HDR "struct S { int64_t _sc_a; };\nint main(void) { struct S s = {}; return (int)s._sc_a; }\n" },
    { "reserved: struct tag",     "SC0240", HDR "struct _sc_S { int64_t a; };\nint main(void) { struct _sc_S s = {}; return (int)s.a; }\n" },
    { "reserved: typedef",        "SC0240", HDR "typedef int64_t _sc_T;\nint main(void) { _sc_T x = 0; return (int)x; }\n" },
    { "reserved: enum constant",  "SC0240", HDR "enum E { _sc_K = 0 };\nint main(void) { return (int)_sc_K; }\n" },
    { "reserved: label",          "SC0240", HDR "int main(void) { goto _sc_l; _sc_l: return 0; }\n" },
    { "reserved: macro expansion", "SC0240", HDR "#define HIDDEN _sc_old\nint main(void) { int64_t HIDDEN = 0; return (int)HIDDEN; }\n" },
    { "reserved: ok: near names", nullptr, HDR "int main(void) { int64_t sc_new = 0; int64_t _scx = 0; int64_t __sc_y = 0; return (int)(sc_new + _scx + __sc_y); }\n" },
    /* The move checker's drop made INIT a DROPPED state but left MOVED as it
     * was, so the state a loop carried round its back edge could alternate
     * between two values forever: `check` never returned. */
    { "moves: a loop after a loop that moves", nullptr, HDR "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print_i64(t->v); }\nstatic void eat(struct Tok t) { (void)t.v; }\n"
      "int main(int argc, char **argv) { (void)argv;\n"
      "{ struct Tok o = { .v = 20 }; for (int32_t i = 0; i < 3; i++) { if (argc == 7) { eat(o); break; } } }\n"
      "for (int32_t j = 0; j < 3; j++) { if (j == 1) break; }\nreturn 0; }\n" },
    /* A fresh temporary took its nullability from the function's first local:
     * a string literal after a null first local was nullable, and a _Nullable
     * field read with a non-pointer first local was proven non-null. */
    { "flow: ok: string after a null first local", nullptr, HDR "int main(void) { int64_t *_Nullable p = nullptr; (void)p; sc_print(\"x\"); return 0; }\n" },
    { "flow: nullable field argument",  "SC0505", HDR "struct S { int64_t *_Nullable q; };\nstatic int64_t rd(int64_t *p) { return *p; }\n"
      "int main(int argc, char **argv) { (void)argv; struct S s = { .q = nullptr }; return (int)rd(s.q) + argc; }\n" },
    { "flow: nullable field initializer", "SC0505", HDR "struct S { int64_t *_Nullable q; };\n"
      "int main(int argc, char **argv) { (void)argv; struct S s = { .q = nullptr }; int64_t *p = s.q; return (int)*p + argc; }\n" },
};

static void run_static_cases(void) {
    size_t n = sizeof STATIC_CASES / sizeof STATIC_CASES[0];
    size_t pass = 0;
    for (size_t i = 0; i < n; ++i) {
        const StaticCase *c = &STATIC_CASES[i];
        char path[256];
        snprintf(path, sizeof path, "%s/static_%02zu.sc", WORK, i);
        write_text_file(path, c->src);
        const char *argv[] = { SC_BIN, "check", path, nullptr };
        ScProcResult r = run_check(argv);
        bool ok;
        if (c->expect == nullptr) {
            ok = (r.exit_code == 0);
            if (!ok) fail("[M5c static] '%s' must be accepted:\n%s", c->name, r.stderr_buf);
        } else {
            ok = (r.exit_code != 0 && strstr(r.stderr_buf, c->expect) != nullptr);
            if (!ok) fail("[M5c static] '%s' must be rejected with %s (exit=%d):\n%s", c->name, c->expect, r.exit_code, r.stderr_buf);
        }
        if (ok) ++pass;
        sc_proc_free(&r);
    }
    if (pass == n) printf("PASS [M5c static] all %zu verdict cases (SC0225/SC0226/SC0207/SC0203/SC0214/SC0240/SC0401/SC0402/SC0502/SC0504 + accepted uses)\n", n);
}

/* ------------------------------------------------------------------------ */
/* 2. Runtime trap matrix                                                    */
/* ------------------------------------------------------------------------ */

typedef struct TrapCase {
    const char *name;
    int plain;          /* expected exit without --trap-overflow (TRAP = any trap) */
    int ovf;            /* expected exit with --trap-overflow */
    const char *stdout_expect; /* nullptr: not checked */
    const char *src;
} TrapCase;

#define ARGS "int main(int argc, char **argv) { "

static const TrapCase TRAP_CASES[] = {
    { "glue: indexed take evaluates its slot once", 0, 0, "", HDR
      "#include \"../../tests/owned_arrays/take.sc\"\n" },
    { "glue: fixed arrays drop in reverse with live element and conditional owner overwrites", 0, 0, "",
      "#include \"../../tests/pass/20_owned_array_field.sc\"\n" },
    { "i64 / 0",              TRAP, TRAP, nullptr, HDR ARGS "int64_t d = (int64_t)argc - 1; return (int)(100 / d); }\n" },
    { "i64 /= 0",             TRAP, TRAP, nullptr, HDR ARGS "int64_t x = 100; int64_t d = (int64_t)argc - 1; x /= d; return (int)x; }\n" },
    { "i64 %= 0",             TRAP, TRAP, nullptr, HDR ARGS "int64_t x = 100; int64_t d = (int64_t)argc - 1; x %= d; return (int)x + 5; }\n" },
    { "i64 MIN / -1",         TRAP, TRAP, nullptr, HDR ARGS "int64_t x = -9223372036854775807 - 1; int64_t d = -(int64_t)argc; return (int)((x / d) & 1); }\n" },
    { "i64 MIN %% -1",        TRAP, TRAP, nullptr, HDR ARGS "int64_t x = -9223372036854775807 - 1; int64_t d = -(int64_t)argc; return (int)((x % d) & 1) + 7; }\n" },
    { "i64 MIN /= -1",        TRAP, TRAP, nullptr, HDR ARGS "int64_t x = -9223372036854775807 - 1; int64_t d = -(int64_t)argc; x /= d; return (int)(x & 1) + 5; }\n" },
    { "i32 MIN / -1",         TRAP, TRAP, nullptr, HDR ARGS "int32_t x = -2147483647 - 1; int32_t d = -(int32_t)argc; int32_t r = x / d; return (int)(r & 1) + 5; }\n" },
    { "u64 / max",            6,    6,    nullptr, HDR ARGS "uint64_t x = 18446744073709551615u; uint64_t d = 18446744073709551615u - (uint64_t)(argc - 1); return (int)(x / d) + 5; }\n" },
    { "i64 MIN / u32 max",    9,    9,    nullptr, HDR ARGS "int64_t x = -9223372036854775807 - 1; uint32_t d = 4294967295u - (uint32_t)(argc - 1); return x / d == -2147483648LL ? 9 : 3; }\n" },
    { "u8 / (int)-1",         7,    7,    nullptr, HDR ARGS "uint8_t u = 200; int32_t m = -(int32_t)argc; return (u / m == -200) ? 7 : 3; }\n" },
    { "u32 /= 256",           9,    9,    nullptr, HDR ARGS "uint32_t x = 4000000000u; x /= (uint32_t)(255 + argc); return x == 15625000u ? 9 : 3; }\n" },
    { "u8 /= 256 (no trap)",  9,    9,    nullptr, HDR ARGS "uint8_t x = 200; x /= (int32_t)(255 + argc); return x == 0 ? 9 : 3; }\n" },
    { "f64 / 0 (no trap)",    7,    7,    nullptr, HDR ARGS "double d = (double)(argc - 1); double x = 1.0 / d; return x > 1.0 ? 7 : 3; }\n" },
    { "u64 << 64",            TRAP, TRAP, nullptr, HDR ARGS "uint64_t x = 1; uint64_t n = (uint64_t)argc + 63; return (int)((x << n) & 255); }\n" },
    { "u64 <<= 64",           TRAP, TRAP, nullptr, HDR ARGS "uint64_t x = 1; uint64_t n = (uint64_t)argc + 63; x <<= n; return (int)(x & 255) + 5; }\n" },
    { "i32 << 40",            TRAP, TRAP, nullptr, HDR ARGS "int32_t x = 1; int32_t n = (int32_t)argc + 39; int64_t r = x << n; return (int)(r & 1) + 5; }\n" },
    { "i8 << 10 (promoted)",  9,    9,    nullptr, HDR ARGS "int8_t x = 1; int32_t r = x << (int32_t)(argc + 9); return (r == 1024) ? 9 : 3; }\n" },
    { "array index OOB",      TRAP, TRAP, nullptr, HDR ARGS "uint8_t a[4] = {}; size_t i = (size_t)argc + 10; return a[i]; }\n" },
    { "slice index OOB",      TRAP, TRAP, nullptr, HDR ARGS "uint8_t a[4] = {}; uint8_t[_Slice] s = a[0..4]; size_t i = (size_t)argc + 10; return s[i]; }\n" },
    { "i64 + overflow",       0,    TRAP, nullptr, HDR ARGS "int64_t x = 9223372036854775807; x = x + (int64_t)argc; return (int)(x & 1); }\n" },
    { "i64 += overflow",      0,    TRAP, nullptr, HDR ARGS "int64_t x = 9223372036854775807; x += (int64_t)argc; return (int)(x & 1); }\n" },
    { "i64 ++ overflow",      0,    TRAP, nullptr, HDR ARGS "int64_t x = 9223372036854775807; x++; return (int)(x & 1) + argc - 1; }\n" },
    { "i64 * overflow",       0,    TRAP, nullptr, HDR ARGS "int64_t x = 4611686018427387904; x = x * (int64_t)(argc + 1); return (int)(x & 1); }\n" },
    { "i64 neg overflow",     0,    TRAP, nullptr, HDR ARGS "int64_t x = -9223372036854775807 - (int64_t)argc; x = -x; return (int)(x & 1); }\n" },
    { "i32 + overflow",       5,    TRAP, nullptr, HDR ARGS "int32_t x = 2147483647; int32_t y = x + (int32_t)argc; return (int)(y & 1) + 5; }\n" },
    { "i32 ++ overflow",      5,    TRAP, nullptr, HDR ARGS "int32_t x = 2147483647; x++; return (int)(x & 1) + argc + 4; }\n" },
    { "i32 * overflow",       5,    TRAP, nullptr, HDR ARGS "int32_t x = 65536; int32_t y = x * (int32_t)(65535 + argc); return (int)(y & 1) + 5; }\n" },
    { "u16 * u16 (int) ovf",  5,    TRAP, nullptr, HDR ARGS "uint16_t a = 65535; uint16_t b = (uint16_t)(65534 + argc); int64_t r = a * b; return r < 0 ? 5 : 3; }\n" },
    { "i8 += wraps (no ovf)", 9,    9,    nullptr, HDR ARGS "int32_t x = 2147483646; x = x + (int32_t)argc; int8_t s = 127; s += (int8_t)argc; return (x == 2147483647 && s == -128) ? 9 : 3; }\n" },
    { "narrow compound place evaluated once", 9, 9, nullptr, HDR ARGS "uint8_t a[2] = { 255, 7 }; size_t i = (size_t)(argc - 1); uint8_t r = (a[i++] += 2); return r == 1 && a[0] == 1 && i == 1 && a[1] == 7 ? 9 : 3; }\n" },
    { "u32 + wraps (no ovf)", 9,    9,    nullptr, HDR ARGS "uint32_t w = 4294967295u; uint64_t v = w + (uint32_t)argc; return v == 0 ? 9 : 3; }\n" },
    { "sc_exit skips defer",  3,    3,    "",      HDR "int main(void) { defer sc_print(\"x\"); sc_exit(3); return 0; }\n" },
    /* __unsafe unlocks the Q8 ban list; it does not turn runtime checks off.
     * Backend A used to drop these four inside __unsafe while native kept them. */
    { "__unsafe array OOB",   TRAP, TRAP, nullptr, HDR ARGS "int r = 0; __unsafe { uint8_t a[4] = {}; size_t i = (size_t)argc + 10; r = a[i]; } return r; }\n" },
    { "__unsafe slice OOB",   TRAP, TRAP, nullptr, HDR ARGS "int r = 0; __unsafe { uint8_t a[4] = {}; uint8_t[_Slice] s = a[0..4]; size_t i = (size_t)argc + 10; r = s[i]; } return r; }\n" },
    { "__unsafe i32 / 0",     TRAP, TRAP, nullptr, HDR ARGS "int32_t r = 0; __unsafe { int32_t d = (int32_t)argc - 1; r = 100 / d; } return r; }\n" },
    { "__unsafe i32 << 40",   TRAP, TRAP, nullptr, HDR ARGS "int64_t r = 0; __unsafe { int32_t n = (int32_t)argc + 39; r = 1 << n; } return (int)(r & 1) + 5; }\n" },
    /* Lookahead proofs: after s.len - c >= k and a checked s[c], native code
     * drops the checks on s[c + j] for j < k. Each probe breaks one link of
     * that argument, so its out-of-bounds read must still trap. The first is
     * the in-bounds control. */
    { "lookahead: in bounds", 9, 9, nullptr, HDR ARGS "uint8_t a[4] = { 1, 2, 3, 4 }; uint8_t[_Slice] s = a[0..4];\n"
      "size_t c = (size_t)argc + 1; if (s.len - c < 2) return 1; int w = s[c] | (s[c + 1] << 4); return w == 67 ? 9 : 3; }\n" },
    { "lookahead: s[c + k] under s.len - c >= k", TRAP, TRAP, nullptr, HDR ARGS "uint8_t a[4] = {}; uint8_t[_Slice] s = a[0..4];\n"
      "size_t c = (size_t)argc + 1; if (s.len - c < 2) return 1; return s[c] | s[c + 2]; }\n" },
    { "lookahead: s[c + k] under s.len - c > k - 1", TRAP, TRAP, nullptr, HDR ARGS "uint8_t a[4] = {}; uint8_t[_Slice] s = a[0..4];\n"
      "size_t c = (size_t)argc + 1; while (s.len - c > 1) { return s[c] | s[c + 2]; } return 1; }\n" },
    { "lookahead: cursor moved after the guard", TRAP, TRAP, nullptr, HDR ARGS "uint8_t a[4] = {}; uint8_t[_Slice] s = a[0..4];\n"
      "size_t c = (size_t)argc; if (s.len - c < 2) return 1; c = c + 2; return s[c] | s[c + 1]; }\n" },
    { "lookahead: cursor moved after the first read", TRAP, TRAP, nullptr, HDR ARGS "uint8_t a[4] = {}; uint8_t[_Slice] s = a[0..4];\n"
      "size_t c = (size_t)argc; if (s.len - c < 2) return 1; uint8_t x = s[c]; c += 2; return x | s[c + 1]; }\n" },
    { "lookahead: s.len - c wraps when c > s.len", TRAP, TRAP, nullptr, HDR ARGS "uint8_t a[4] = {}; uint8_t[_Slice] s = a[0..4];\n"
      "size_t c = (size_t)argc + 9; if (s.len - c < 2) return 1; return s[c] | s[c + 1]; }\n" },
    { "lookahead: guard on one branch only", TRAP, TRAP, nullptr, HDR ARGS "uint8_t a[4] = {}; uint8_t[_Slice] s = a[0..4];\n"
      "size_t c = (size_t)argc + 2; if (argc > 5) { if (s.len - c < 2) return 1; } return s[c] | s[c + 1]; }\n" },
    /* A static function nothing calls is valid Safe C23. Fil-C's clang built
     * the emitted C with -Werror and rejected it (-Wunused-function). */
    { "unused static function", 7, 7, nullptr, HDR "static int64_t unused_helper(int64_t x) { return x; }\n"
      ARGS "(void)argv; return argc + 6; }\n" },
    /* A static local with no initializer starts zero-filled (C23 static
     * storage duration) and keeps its value across calls. The move checker
     * treated it as uninitialized (SC0301). A droppable static is never
     * dropped at scope exit. */
    { "static locals start zeroed", 5, 5, nullptr, HDR
      "static int64_t bump(int argc) { int64_t r = 0; __unsafe { static int64_t n; static int64_t *_Nullable p;\n"
      "  n += argc; r = n + (p == nullptr ? 0 : 100); } return r; }\n"
      "static int64_t ro(void) { static const int64_t z; static const uint8_t a[3]; return z + a[2]; }\n"
      ARGS "(void)argv; int64_t a = bump(argc); int64_t b = bump(argc); return (int)(a + 2 * b + ro()); }\n" },
    { "static droppable locals are not dropped", 0, 0, "3\nend\n", HDR
      "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "static int64_t f(int argc) { int64_t r = 0; __unsafe { static struct Tok t; static struct Tok *_Owned _Nullable o;\n"
      "  t.v += argc; r = t.v + (o == nullptr ? 0 : 50); } return r; }\n"
      ARGS "(void)argv; sc_print_i64(f(argc) + f(argc)); sc_print(\"\\nend\\n\"); return 0; }\n" },
    /* Backend A declared a droppable struct with no initializer, static or
     * not, as `= nullptr`, which is not valid C. */
    { "droppable local declared before its value", 0, 0, "1\ndrop 1\n", HDR
      "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      ARGS "(void)argv; { struct Tok t; t = (struct Tok){ .v = argc }; sc_print_i64(t.v); sc_print(\"\\n\"); } return 0; }\n" },
    { "lookahead: first read is conditional", TRAP, TRAP, nullptr, HDR ARGS "uint8_t a[4] = {}; uint8_t[_Slice] s = a[0..4];\n"
      "size_t c = (size_t)argc + 9; if (s.len - c < 2) return 1; return (argc > 5 ? s[c] : 0) | s[c + 1]; }\n" },
    /* A compound assignment's value wraps at its type, like the stored value.
     * Native lowering left the 64-bit sum in the register: (x += 1) on INT32_MAX
     * was 2147483648, and _BitInt(40), stored in 8 bytes, kept the carry. */
    { "i32 += value wraps",   9,    TRAP, nullptr, HDR ARGS "int32_t x = 2147483647; int64_t r = (x += argc); return r == -2147483648LL ? 9 : 3; }\n" },
    { "u32 *= value wraps",   9,    9,    nullptr, HDR ARGS "uint32_t u = 4294967295u; int64_t s = (u *= (uint32_t)(argc + 1)); return s == 4294967294LL ? 9 : 3; }\n" },
    { "ubi40 += wraps",       9,    9,    nullptr, HDR ARGS "unsigned _BitInt(40) v = 4161535; int32_t m = -argc; v += m; return v == 4161534 ? 9 : 3; }\n" },
    { "ubi40 *= wraps",       9,    9,    nullptr, HDR ARGS "unsigned _BitInt(40) v = 4161535; v *= (unsigned _BitInt(40))(299999 + argc); return v == 148948872224 ? 9 : 3; }\n" },
    /* _BitInt division and shift checks: Backend A's divisor check used ckd_sub,
     * which C23 rejects for bit-precise types, and its shift check used the
     * storage size (32 for _BitInt(17)) instead of the width. */
    { "bi40 / 3",             9,    9,    nullptr, HDR ARGS "_BitInt(40) a = (_BitInt(40))(100 * argc); _BitInt(40) b = 3; return a / b == 33 ? 9 : 3; }\n" },
    { "bi17 MIN / -1",        TRAP, TRAP, nullptr, HDR ARGS "_BitInt(17) a = (_BitInt(17))(-65536 * argc); _BitInt(17) d = -(_BitInt(17))argc; return (int)((a / d) & 1) + 5; }\n" },
    { "bi17 << 20",           TRAP, TRAP, nullptr, HDR ARGS "_BitInt(17) x = 1; int32_t n = argc + 19; return (int)((x << n) & 1) + 5; }\n" },
    { "ubi17 >>= 17",         TRAP, TRAP, nullptr, HDR ARGS "unsigned _BitInt(17) x = 1; int32_t n = argc + 16; x >>= n; return (int)x + 5; }\n" },
    /* --trap-overflow with a _BitInt operand inside an expression whose recorded
     * type is standard: Backend A passed it to ckd_*, which C23 rejects, and
     * GCC trapped where the common type is bit-precise (excluded, as natively). */
    { "u64 * (u32 / ubi40)",  9,    9,    nullptr, HDR ARGS "uint64_t x = (uint64_t)argc; unsigned _BitInt(40) y = 4; uint64_t r = x * ((uint32_t)8 / y); return r == 2 ? 9 : 3; }\n" },
    { "(i32 * bi40) + i32 wraps", 9, 9,   nullptr, HDR ARGS "int32_t one = argc; _BitInt(40) mx = 549755813887; _BitInt(40) s = (one * mx) + one; return s == -549755813888 ? 9 : 3; }\n" },
    /* The common type, not a _BitInt operand, decides --trap-overflow: u17 * u16
     * is int and u40 * i64 is int64_t. Backend A skipped both checks. */
    { "ubi17 * u16 is int",   6,    TRAP, nullptr, HDR ARGS "unsigned _BitInt(17) a = (unsigned _BitInt(17))(131070 + argc); uint16_t b = 65535; int64_t r = a * b; return (int)(r & 1) + 5; }\n" },
    { "ubi40 * i64 is i64",   5,    TRAP, nullptr, HDR ARGS "unsigned _BitInt(40) a = (unsigned _BitInt(40))(1095216660479 + argc); int64_t b = 2147483647; int64_t r = a * b; return (int)(r & 1) + 5; }\n" },
    /* Plain mode wraps, so a wrapping constant expression is valid; Clang's
     * -Winteger-overflow and GCC's -Woverflow failed strict Backend A builds. */
    { "i32 constant wraps",   9,    TRAP, nullptr, HDR ARGS "int32_t r = ((int32_t)2147483647) + ((int32_t)argc - (int32_t)argc + (int32_t)1); int32_t k = ((int32_t)2147483647) + ((int32_t)1); return (r == -2147483648 && k == r) ? 9 : 3; }\n" },
    /* ++/-- on a bitfield as wide as int is int arithmetic. Native lowering took
     * a bitfield fast path with no overflow check; Backend A trapped. */
    { "bitfield i32:32 ++",   9,    TRAP, nullptr, HDR "struct S { int32_t x : 32; };\n" ARGS "struct S s = {}; s.x = 2147483647 + (argc - 1); s.x++; return s.x == -2147483648 ? 9 : 3; }\n" },
    { "bitfield i32:32 --x",  9,    TRAP, nullptr, HDR "struct S { int32_t x : 32; };\n" ARGS "struct S s = {}; s.x = -2147483647 - argc; int32_t r = --s.x; return r == 2147483647 ? 9 : 3; }\n" },
    { "bitfield i32:7 ++ wraps", 9, 9,   nullptr, HDR "struct S { int32_t x : 7; };\n" ARGS "struct S s = {}; s.x = 62 + argc; s.x++; return s.x == -64 ? 9 : 3; }\n" },
    /* ++ and -- on a float add 1.0. Native lowering added integer 1 to the
     * value's bit pattern, so 2.5 became 2.5000000000000004. */
    { "double ++ and --",     9,    9,    nullptr, HDR ARGS "double x = 2.5 + (double)(argc - 1); x++; double y = x--; ++x; return (x == 3.5 && y == 3.5) ? 9 : 3; }\n" },
    { "float ++ and --",      9,    9,    nullptr, HDR ARGS "float x = 1.5f + (float)(argc - 1); float y = ++x; x--; --x; return (x == 0.5f && y == 2.5f) ? 9 : 3; }\n" },
    /* Pointer arithmetic counts elements (C23 6.5.6). Native lowering added and
     * subtracted bytes: p + 1 on an int32_t * moved one byte, p - q counted bytes. */
    { "__unsafe ptr +- int",  9,    9,    nullptr, HDR ARGS "int32_t a[4] = {}; a[1] = 7; a[3] = 9; int32_t r = 0; __unsafe { int32_t *p = &a[0]; p++; r = *p; p += argc + 1; r += *p; int32_t *q = p - 2; r += *q; r += *(1 + q); } return r == 23 ? 9 : 3; }\n" },
    { "__unsafe ptr - ptr",   9,    9,    nullptr, HDR ARGS "int64_t a[4] = {}; int64_t r = 0; __unsafe { int64_t *p = &a[0]; int64_t *q = &a[argc + 2]; r = q - p; q -= 2; r += q - p; --q; r += q - p; } return r == 4 ? 9 : 3; }\n" },
    { "u64 (ull) is unsigned", 9,   9,    nullptr, HDR ARGS "unsigned long long a = 18446744073709551615ULL; unsigned long long b = (unsigned long long)(argc + 1); return (a / b == 9223372036854775807ULL && a > b) ? 9 : 3; }\n" },
    { "bitfield promotion",   0,    0,    "-1 -4 4294967295 -1 -1 4294967295 1 -5\n",
      HDR "struct S { uint32_t a : 5; int32_t b : 7; uint32_t c : 32; uint64_t d : 5; uint64_t e : 40; uint16_t f : 3; };\n"
      ARGS "struct S s = {}; s.a = 0; s.b = -3; s.c = 0; s.d = 0; s.e = 0; s.f = 5;\n"
      "sc_print_i64((int64_t)(s.a - 1)); sc_print(\" \"); sc_print_i64((int64_t)(s.b - 1)); sc_print(\" \");\n"
      "sc_print_i64((int64_t)(s.c - 1)); sc_print(\" \"); sc_print_i64((int64_t)(s.d - 1)); sc_print(\" \");\n"
      "sc_print_i64((int64_t)(s.e - 1)); sc_print(\" \"); sc_print_i64((int64_t)(s.a - (uint32_t)argc)); sc_print(\" \");\n"
      "sc_print_i64(s.a - 1 < 0 ? 1 : 0); sc_print(\" \"); s.f /= -1; sc_print_i64((int64_t)(s.f - 8)); sc_print(\"\\n\"); return 0; }\n" },
    /* Leaving a scope by break, continue or goto runs its defers, innermost
     * first: both backends skipped a plain block's defers on every jump. */
    { "defer on break/continue/goto", 9, 9, nullptr, HDR ARGS "(void)argv; int32_t n = 0;\n"
      "for (int32_t i = 0; i < 3; i++) { { defer { n += 10; } if (i == argc) break; } }\n"
      "for (int32_t i = 0; i < 3; i++) { { defer { n += 100; } if (i == argc) continue; n += 1; } }\n"
      "{ defer { n += 1000; } { defer { n += 5000; } goto out; } }\n"
      "out: return n == 6322 ? 9 : 3; }\n" },
    /* Backend A wrote a void return's cleanup unbraced, so `if (c) return;`
     * returned unconditionally after the first cleanup statement. */
    { "void return under if", 9, 9, nullptr,
      HDR "static void g(int32_t *n, int32_t c) { defer { *n += 100; } if (c == 1) return; *n += 1000; }\n"
      ARGS "(void)argv; int32_t n = 0; g(&n, argc + 1); g(&n, argc); return n == 1200 ? 9 : 3; }\n" },
    { "defer order on break", 9, 9, nullptr, HDR ARGS "(void)argv; int32_t n = argc;\n"
      "while (true) { defer { n = n * 10; } { defer { n = n + 2; } break; } }\n"
      "return n == 30 ? 9 : 3; }\n" },
    /* Drops follow the move checker: a break drops the live value, a moved-from
     * value is not dropped again, and a by-value parameter is the callee's. */
    { "drop on break, move, param", 0, 0, "drop 11\nmoved 8\neat\nparam 5\nend\n",
      HDR "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { if (t->v == 5) sc_print(\"param \"); else if (t->v == 8) sc_print(\"moved \"); else sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "static void eat(struct Tok t) { sc_print(\"eat\\n\"); (void)t.v; }\n"
      ARGS "(void)argv; for (int32_t i = 1; i < 3; i++) { struct Tok t = { .v = 10 + i }; if (i == argc) break; }\n"
      "{ struct Tok p = { .v = 7 }; struct Tok q = p; q.v = 8; }\n"
      "struct Tok e = { .v = 5 }; eat(e); sc_print(\"end\\n\"); return 0; }\n" },
    /* Drop glue (ADR 0001): a struct without a destructor drops its owned
     * fields, last declared first. No backend dropped them at all. */
    { "glue drops fields in reverse", 0, 0, "drop 2\ndrop 1\nend\n",
      HDR "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "struct Pair { struct Tok a; struct Tok b; };\n"
      ARGS "(void)argv; { struct Pair p = { .a = { .v = argc }, .b = { .v = argc + 1 } }; (void)p.a.v; }\n"
      "sc_print(\"end\\n\"); return 0; }\n" },
    /* Glue follows owned pointers into handle destructors, skips a slot _Take
     * emptied, and runs for a by-value parameter at the end of its callee. */
    { "glue: handles, _Take, param", 0, 0, "close 1\nclose 2\nkeep\nclose 3\nend\n",
      HDR "[[sc::drop_ptr(res_close)]] struct Res { int64_t id; };\n"
      "static void res_close(struct Res *r) { sc_print(\"close \"); sc_print_i64(r->id); sc_print(\"\\n\"); }\n"
      "struct Holder { struct Res *_Owned _Nullable r1; struct Res *_Owned _Nullable r2; };\n"
      "static void keep(struct Holder h) { sc_print(\"keep\\n\"); (void)h.r2; }\n"
      ARGS "(void)argv; struct Res a = { .id = argc }; struct Res b = { .id = argc + 1 }; struct Res c = { .id = argc + 2 };\n"
      "__unsafe { struct Holder h = { .r1 = (struct Res *_Owned _Nullable)&a, .r2 = (struct Res *_Owned _Nullable)&b };\n"
      "  struct Res *_Owned _Nullable t = _Take(h.r1); (void)t; }\n"
      "__unsafe { struct Holder k = { .r1 = (struct Res *_Owned _Nullable)&c, .r2 = nullptr }; keep(k); }\n"
      "sc_print(\"end\\n\"); return 0; }\n" },
    /* A tagged union's glue drops only its active variant. */
    { "glue: tagged union variant", 0, 0, "drop 4\ndrop 7\nend\n",
      HDR "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "enum Kind : uint8_t { K_NUM = 0, K_TOK = 1 };\n"
      "[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_TOK)]] struct Tok t; }; };\n"
      ARGS "(void)argv; { struct Val a = { .tag = K_NUM, .n = 9 }; struct Val b = { .tag = K_TOK, .t = { .v = argc + 3 } }; (void)a.tag; (void)b.tag; }\n"
      "{ struct Val c = { .tag = K_TOK, .t = { .v = argc + 6 } }; (void)c.tag; }\n"
      "sc_print(\"end\\n\"); return 0; }\n" },
    /* Drop on overwrite (ADR 0002): assigning to a variable that owns a value
     * drops that value after the store. No backend dropped it at all. A
     * variable the right-hand side moved from owns nothing when it is written. */
    { "glue: overwrite a local, in a loop, by a call", 0, 0,
      "drop 1\na\ndrop 2\ndrop 10\ndrop 11\nb\ndrop 12\nc\ndrop 20\nend\n",
      HDR "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "static struct Tok same(struct Tok t) { return t; }\n"
      ARGS "(void)argv; { struct Tok t = { .v = argc }; t = (struct Tok){ .v = argc + 1 }; sc_print(\"a\\n\"); }\n"
      "{ struct Tok u = { .v = 10 }; for (int32_t i = 0; i < 2; i++) { u = (struct Tok){ .v = 11 + i }; } sc_print(\"b\\n\"); }\n"
      "{ struct Tok s = { .v = 19 + argc }; s = same(s); sc_print(\"c\\n\"); }\n"
      "sc_print(\"end\\n\"); return 0; }\n" },
    /* An owned field, a whole struct, a by-value parameter and a tagged union:
     * the old value's drop runs its glue, a union's only for the old variant. */
    { "glue: overwrite fields, structs, a param, a tagged union", 0, 0,
      "drop 1\nf\ndrop 2\ndrop 3\nw\ndrop 5\ndrop 4\ndrop 29\nr\ndrop 30\ndrop 40\nu\ndrop 41\ndrop 42\nend\n",
      HDR "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "struct Pair { struct Tok a; struct Tok b; };\n"
      "enum Kind : uint8_t { K_NUM = 0, K_TOK = 1 };\n"
      "[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_TOK)]] struct Tok t; }; };\n"
      "static void reset(struct Tok t) { t = (struct Tok){ .v = 30 }; sc_print(\"r\\n\"); }\n"
      ARGS "(void)argv; { struct Pair p = { .a = { .v = argc }, .b = { .v = argc + 1 } };\n"
      "  p.a = (struct Tok){ .v = 3 }; sc_print(\"f\\n\"); p = (struct Pair){ .a = { .v = 4 }, .b = { .v = 5 } }; sc_print(\"w\\n\"); }\n"
      "struct Tok z = { .v = argc + 28 }; reset(z);\n"
      "{ struct Val v = { .tag = K_TOK, .t = { .v = 40 } }; v = (struct Val){ .tag = K_NUM, .n = 1 }; sc_print(\"u\\n\");\n"
      "  v = (struct Val){ .tag = K_TOK, .t = { .v = 41 } }; if (v.tag == K_TOK) { v.t = (struct Tok){ .v = 42 }; } }\n"
      "sc_print(\"end\\n\"); return 0; }\n" },
    /* A safe store through a pointer drops the old value; an __unsafe one is a
     * raw store and drops nothing. `p = _Take(p->next)` drops the old head
     * after its successor is taken out; `q = q` and `q = pass(q)` drop nothing. */
    { "glue: overwrite through pointers, raw store, _Take", 0, 0,
      "drop 50\np\nq\ndrop 52\ndrop 60\nx\ndrop 61\nclose 1\nt\nclose 2\ns\nclose 3\nend\n",
      HDR "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "[[sc::drop_ptr(node_close)]] struct Node { int64_t id; struct Node *_Owned _Nullable next; };\n"
      "static void node_close(struct Node *n) { sc_print(\"close \"); sc_print_i64(n->id); sc_print(\"\\n\"); }\n"
      "struct Box { struct Tok t; };\n"
      "static struct Node *_Owned _Nullable pass(struct Node *_Owned _Nullable n) { return n; }\n"
      "static void put(struct Tok *p, int64_t v) { *p = (struct Tok){ .v = v }; }\n"
      "static void put_raw(struct Tok *p, int64_t v) { __unsafe { *p = (struct Tok){ .v = v }; } }\n"
      "static void put_field(struct Box *b, int64_t v) { b->t = (struct Tok){ .v = v }; }\n"
      ARGS "(void)argv; { struct Tok t = { .v = 49 + argc }; put(&t, 51); sc_print(\"p\\n\"); put_raw(&t, 52); sc_print(\"q\\n\"); }\n"
      "{ struct Box b = { .t = { .v = 60 } }; put_field(&b, 61); sc_print(\"x\\n\"); }\n"
      "struct Node n2 = { .id = 2, .next = nullptr }; struct Node n1 = { .id = 1, .next = nullptr };\n"
      "__unsafe { n1.next = (struct Node *_Owned _Nullable)&n2; }\n"
      "{ struct Node *_Owned _Nullable p = nullptr; __unsafe { p = (struct Node *_Owned _Nullable)&n1; }\n"
      "  if (p != nullptr) { p = _Take(p->next); } sc_print(\"t\\n\"); }\n"
      "struct Node n3 = { .id = 3, .next = nullptr };\n"
      "{ struct Node *_Owned _Nullable q = nullptr; __unsafe { q = (struct Node *_Owned _Nullable)&n3; }\n"
      "  q = q; q = pass(q); sc_print(\"s\\n\"); }\n"
      "sc_print(\"end\\n\"); return 0; }\n" },
    /* A variable assigned to itself: an owned struct moves into itself and
     * drops nothing at the store, once at scope exit. Backend A wrote `s = s`
     * for a struct, a pointer, a slice or a float, which Fil-C's clang rejects
     * (-Wself-assign); only integers were written `x = +x`. */
    { "glue: a variable assigned to itself", 0, 0, "c\ndrop 20\n9\nend\n",
      HDR "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "struct P { int64_t a; };\n"
      ARGS "(void)argv; { struct Tok s = { .v = 19 + argc }; s = s; sc_print(\"c\\n\"); }\n"
      "struct P p = { .a = argc + 4 }; p = p; const struct P *bp = &p; bp = bp;\n"
      "int32_t arr[3] = { 1, 2, 3 }; const int32_t[_Slice] sl = arr[0..3]; sl = sl;\n"
      "double f = (double)argc; f = f;\n"
      "sc_print_i64(bp->a + (int64_t)sl.len + (int64_t)f); sc_print(\"\\n\");\n"
      "sc_print(\"end\\n\"); return 0; }\n" },
    /* Drop flags (ADR 0004): a value moved on some paths only is dropped at
     * scope exit where it was not moved. Structs and tagged unions leaked on
     * every backend, and native code skipped such a pointer too. */
    { "glue: flags: moved on one branch (struct, union, pointer)", 0, 0, "e\ndrop 1\na\nb\ndrop 2\nu\ndrop 3\ne\ndrop 4\nw\np\nclose 5\ne\nclose 6\nq\nend\n",
      HDR
      "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "[[sc::drop_ptr(res_close)]] struct Res { int64_t id; };\n"
      "static void res_close(struct Res *r) { sc_print(\"close \"); sc_print_i64(r->id); sc_print(\"\\n\"); }\n"
      "enum Kind : uint8_t { K_NUM = 0, K_TOK = 1 };\n"
      "[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_TOK)]] struct Tok t; }; };\n"
      "static void eat(struct Tok t) { sc_print(\"e\\n\"); (void)t.v; }\n"
      "static void eatv(struct Val v) { sc_print(\"e\\n\"); (void)v.tag; }\n"
      "static void give(struct Res *_Owned _Nullable p) { sc_print(\"e\\n\"); (void)p; }\n"
      "int main(int argc, char **argv) {\n"
      "(void)argv;\n"
      "struct Res r5 = { .id = 5 }; struct Res r6 = { .id = 6 };\n"
      "{ struct Tok a = { .v = 1 }; if (argc == 1) eat(a); sc_print(\"a\\n\"); }\n"
      "{ struct Tok b = { .v = 2 }; if (argc != 1) eat(b); sc_print(\"b\\n\"); }\n"
      "{ struct Val u = { .tag = K_TOK, .t = { .v = 3 } }; if (argc != 1) eatv(u); sc_print(\"u\\n\"); }\n"
      "{ struct Val w = { .tag = K_TOK, .t = { .v = 4 } }; if (argc == 1) eatv(w); sc_print(\"w\\n\"); }\n"
      "{ struct Res *_Owned _Nullable p = nullptr; __unsafe { p = (struct Res *_Owned _Nullable)&r5; }\n"
      "if (argc != 1) give(p); sc_print(\"p\\n\"); }\n"
      "{ struct Res *_Owned _Nullable q = nullptr; __unsafe { q = (struct Res *_Owned _Nullable)&r6; }\n"
      "if (argc == 1) give(q); sc_print(\"q\\n\"); }\n"
      "sc_print(\"end\\n\");\n"
      "return 0;\n"
      "}\n" },
    /* A variable set on one branch only is dropped where it was set. */
    { "glue: flags: set on one branch only", 0, 0, "s\ndrop 7\nn\nend\n",
      HDR
      "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "static struct Tok mk(int64_t v) { return (struct Tok){ .v = v }; }\n"
      "int main(int argc, char **argv) {\n"
      "(void)argv;\n"
      "{ struct Tok t; if (argc == 1) t = mk(7); sc_print(\"s\\n\"); }\n"
      "{ struct Tok u; if (argc != 1) u = mk(8); sc_print(\"n\\n\"); }\n"
      "sc_print(\"end\\n\");\n"
      "return 0;\n"
      "}\n" },
    /* A flag starts afresh on each iteration for a variable declared in the
     * loop, survives back edges for one declared outside it, and is honoured
     * by break, continue and return. */
    { "glue: flags: loops, break, continue, return", 0, 0, "e\ndrop 10\ndrop 11\ne\ndrop 12\ndrop 13\ni\ne\ndrop 20\no\ndrop 31\ne\ndrop 41\nr\ndrop 42\ndrop 43\ne\ndrop 50\ndrop 51\ne\ndrop 60\ndrop 61\nend\n",
      HDR
      "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "static void eat(struct Tok t) { sc_print(\"e\\n\"); (void)t.v; }\n"
      "static void early(struct Tok t, int32_t c) {\n"
      "if (c == 1) eat(t);\n"
      "if (c >= 2) return;\n"
      "sc_print(\"r\\n\");\n"
      "}\n"
      "int main(int argc, char **argv) {\n"
      "(void)argv;\n"
      "for (int32_t i = 0; i < 4; i++) { struct Tok t = { .v = 10 + i }; if (i % 2 == argc - 1) eat(t); }\n"
      "sc_print(\"i\\n\");\n"
      "{ struct Tok o = { .v = 20 };\n"
      "for (int32_t i = 0; i < 3; i++) {\n"
      "if (i == argc) { eat(o); o = (struct Tok){ .v = 30 + i }; }\n"
      "if (i == 2 && argc == 7) { eat(o); break; }\n"
      "}\n"
      "sc_print(\"o\\n\"); }\n"
      "early((struct Tok){ .v = 41 }, argc); early((struct Tok){ .v = 42 }, argc + 1); early((struct Tok){ .v = 43 }, argc + 2);\n"
      "for (int32_t i = 0; i < 2; i++) { struct Tok k = { .v = 50 + i }; if (i == argc - 1) eat(k); if (i < 5) continue; sc_print(\"x\\n\"); }\n"
      "for (int32_t i = 0; i < 3; i++) { struct Tok b = { .v = 60 + i }; if (i == 0 && argc == 1) eat(b); if (i == 1) break; }\n"
      "sc_print(\"end\\n\");\n"
      "return 0;\n"
      "}\n" },
    /* _Take leaves a flagged pointer holding nullptr: its drop finds nothing,
     * and only the recipient closes and frees the allocated handle. */
    { "glue: flags: _Take on a flagged pointer", 0, 0, "k\nclose 7\nend\n",
      HDR
      "[[sc::drop_ptr(res_close)]] struct Res { int64_t id; };\n"
      "static void res_close(struct Res *r) { sc_print(\"close \"); sc_print_i64(r->id); sc_print(\"\\n\"); __unsafe { (void)sc_free_pages((uint8_t *)r, 4096); } }\n"
      "static void give(struct Res *_Owned _Nullable p) { sc_print(\"e\\n\"); (void)p; }\n"
      "int main(int argc, char **argv) {\n"
      "(void)argv;\n"
      "{ struct Res *_Owned _Nullable p = nullptr;\n"
      "__unsafe { p = (struct Res *_Owned _Nullable)sc_alloc_pages(4096); }\n"
      "if (p == nullptr) return 1;\n"
      "p->id = 7;\n"
      "struct Res *_Owned _Nullable t = _Take(p);\n"
      "if (argc != 1) give(p);\n"
      "sc_print(\"k\\n\"); }\n"
      "sc_print(\"end\\n\");\n"
      "return 0;\n"
      "}\n" },
    /* A nested move must clear only the inner flag. A sibling that uses the
     * same name starts with its own flag, and the outer value still drops. */
    { "glue: flags: shadowed locals have separate lifetimes", 0, 0, "drop 1\ne\ndrop 2\ns\ndrop 3\ndrop 4\nend\n",
      HDR
      "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "static void eat(struct Tok t) { (void)t.v; sc_print(\"e\\n\"); }\n"
      ARGS "(void)argv; { struct Tok t = { .v = 1 };\n"
      "if (argc != 1) eat(t); else { t = t; t = (struct Tok){ .v = 4 }; }\n"
      "{ struct Tok t = { .v = 2 }; if (argc == 1) { struct Tok sink = t; (void)sink.v; sc_print(\"e\\n\"); } }\n"
      "{ struct Tok t = { .v = 3 }; if (argc != 1) eat(t); sc_print(\"s\\n\"); }\n"
      "} sc_print(\"end\\n\"); return 0; }\n" },
    { "glue: conditional overwrite of a struct, union and pointer", 0, 0,
      "rhs\ndrop 1\nstored\ndrop 2\ndrop 3\nstored\ndrop 4\nclose 5\nstored\nclose 6\nclose 7\nstored\nclose 8\n"
      "drop 11\nmoved\nrhs\nstored\ndrop 12\ndrop 13\nmoved\nstored\ndrop 14\n"
      "close 15\nmoved\nstored\nclose 16\nstored\nclose 17\n",
      HDR
      "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "static struct Tok fresh(int64_t v) { sc_print(\"rhs\\n\"); return (struct Tok){ .v = v }; }\n"
      "static void eat(struct Tok t) { (void)t.v; }\n"
      "enum Kind : uint8_t { K_NUM = 0, K_TOK = 1 };\n"
      "[[sc::tagged_by(tag)]] struct Val { enum Kind tag; union { [[sc::when(K_NUM)]] int64_t n; [[sc::when(K_TOK)]] struct Tok t; }; };\n"
      "static struct Val val(int64_t v) { return (struct Val){ .tag = K_TOK, .t = { .v = v } }; }\n"
      "static void eat_val(struct Val v) { (void)v.tag; }\n"
      "[[sc::drop_ptr(close_res)]] struct Res { int64_t id; };\n"
      "static void close_res(struct Res *r) {\n"
      "  sc_print(\"close \"); sc_print_i64(r->id); sc_print(\"\\n\");\n"
      "  __unsafe { (void)sc_free_pages((uint8_t *)r, 4096); } }\n"
      "static struct Res *_Owned _Nullable res(int64_t id) {\n"
      "  __unsafe { struct Res *_Owned _Nullable r = (struct Res *_Owned _Nullable)sc_alloc_pages(4096);\n"
      "    if (r != nullptr) r->id = id; else sc_exit(1); return r; } }\n"
      "static void eat_res(struct Res *_Owned _Nullable p) { (void)p; }\n"
      "static struct Res *_Owned _Nullable keep(struct Res *_Owned _Nullable p) { return p; }\n"
      "static void probe(bool move, int64_t base) {\n"
      "  { struct Tok t = { .v = base + 1 }; if (move) { eat(t); sc_print(\"moved\\n\"); }\n"
      "    t = fresh(base + 2); sc_print(\"stored\\n\"); }\n"
      "  { struct Val v = val(base + 3); if (move) { eat_val(v); sc_print(\"moved\\n\"); }\n"
      "    v = val(base + 4); sc_print(\"stored\\n\"); }\n"
      "  { struct Res *_Owned _Nullable p = res(base + 5); if (move) { eat_res(p); sc_print(\"moved\\n\"); }\n"
      "    p = res(base + 6); sc_print(\"stored\\n\"); }\n"
      "  { struct Res *_Owned _Nullable p = res(base + 7);\n"
      "    p = move ? keep(p) : res(base + 8); sc_print(\"stored\\n\"); }\n"
      "}\n"
      ARGS "(void)argv; probe(argc != 1, 0); probe(argc == 1, 10); return 0; }\n" },
    { "glue: conditional overwrite of an unset local and a loop-carried local", 0, 0,
      "stored\ndrop 21\ndrop 30\nstored\ndrop 31\n"
      "drop 40\nmoved\nstored\ndrop 41\nstored\ndrop 42\nmoved\nstored\ndrop 43\nstored\ndrop 44\n"
      "drop 50\nstatic\ndrop 51\nmoved\nstatic\n",
      HDR
      "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
      "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
      "static struct Tok mk(int64_t v) { return (struct Tok){ .v = v }; }\n"
      "static void eat(struct Tok t) { (void)t.v; }\n"
      "static void probe(bool set, int64_t base) {\n"
      "  struct Tok t; if (set) t = mk(base); t = mk(base + 1); sc_print(\"stored\\n\"); }\n"
      "static void static_probe(bool move) { __unsafe { static struct Tok t = { .v = 50 };\n"
      "  if (move) { eat(t); sc_print(\"moved\\n\"); } t = mk(51); sc_print(\"static\\n\"); } }\n"
      ARGS "(void)argv; probe(argc != 1, 20); probe(argc == 1, 30);\n"
      "{ struct Tok t = mk(40); for (int32_t i = 0; i < 4; ++i) {\n"
      "  if (i % 2 == argc - 1) { eat(t); sc_print(\"moved\\n\"); }\n"
      "  t = mk(41 + i); sc_print(\"stored\\n\"); } }\n"
      "static_probe(argc != 1); static_probe(argc == 1); return 0; }\n" },
};

static bool exit_matches(int got, int want) {
    return want == TRAP ? is_trap(got) : got == want;
}

static void run_trap_matrix(void) {
    size_t n = sizeof TRAP_CASES / sizeof TRAP_CASES[0];
    size_t checks = 0, pass = 0;
    for (size_t i = 0; i < n; ++i) {
        const TrapCase *c = &TRAP_CASES[i];
        char src[256];
        snprintf(src, sizeof src, "%s/trap_%02zu.sc", WORK, i);
        write_text_file(src, c->src);
        for (size_t bi = 0; bi < N_BACKENDS; ++bi) {
            const Backend *b = &g_backends[bi];
            if (!b->available) continue;
            /* Every probe runs in both modes: --trap-overflow changes the code
             * generated for any arithmetic, not only where the exits differ. */
            for (int mode = 0; mode < 2; ++mode) {
                char exe[256];
                snprintf(exe, sizeof exe, "%s/trap_%02zu_%d_%d", WORK, i, (int)bi, mode);
                char *err = nullptr;
                int rc = build_for(b, src, exe, mode == 1, &err);
                ++checks;
                if (rc != 0) {
                    fail("[M5c trap] '%s' %s%s: build failed (%d):\n%s", c->name, b->name, mode ? " --trap-overflow" : "", rc, err);
                    free(err);
                    continue;
                }
                free(err);
                ScProcResult r = run_built(b, exe);
                int want = mode ? c->ovf : c->plain;
                bool ok = exit_matches(r.exit_code, want);
                if (ok && c->stdout_expect != nullptr && strcmp(r.stdout_buf, c->stdout_expect) != 0) ok = false;
                if (ok) {
                    ++pass;
                } else {
                    fail("[M5c trap] '%s' on %s%s: exit %d (want %s%d), stdout '%s'", c->name, b->name,
                         mode ? " --trap-overflow" : "", r.exit_code, want == TRAP ? "trap " : "",
                         want == TRAP ? 0 : want, r.stdout_buf);
                }
                sc_proc_free(&r);
            }
        }
    }
    if (pass == checks) printf("PASS [M5c trap] all %zu probes agree on every backend, with and without --trap-overflow (%zu runs)\n", n, checks);
}

/* ------------------------------------------------------------------------ */
/* 3. Generated integer-semantics differential                               */
/* ------------------------------------------------------------------------ */

static uint64_t g_rng = 0x5AFEC23D15EA5E5ULL;

static uint64_t rng(void) {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return g_rng;
}

static uint32_t rn(uint32_t n) { return (uint32_t)(rng() % n); }

/* bool stays last: literals and compound assignments skip it. Bit-precise
 * types are at least 16 bits wide because shift counts are masked to 15. */
static const char *const INT_TYPES[] = { "int8_t", "uint8_t", "int16_t", "uint16_t", "int32_t", "uint32_t", "int64_t", "uint64_t",
                                         "_BitInt(17)", "unsigned _BitInt(17)", "_BitInt(40)", "unsigned _BitInt(40)", "bool" };
static constexpr uint32_t N_INT_TYPES = 13;
static constexpr uint32_t VARS_PER_TYPE = 2;

static void gen_var(Buf *b) {
    uint32_t t = rn(N_INT_TYPES), k = rn(VARS_PER_TYPE);
    bp(b, "v%u_%u", t, k);
}

static void gen_expr(Buf *b, int depth) {
    uint32_t pick = depth <= 0 ? rn(3) : rn(16);
    switch (pick) {
        case 0: case 1:
            gen_var(b);
            return;
        case 2: {
            static const char *const LITS[] = { "0", "1", "7", "-1", "127", "128", "255", "256", "32767", "65535",
                                                "2147483647", "4294967295u", "9223372036854775807", "18446744073709551615u" };
            bp(b, "((%s)%s)", INT_TYPES[rn(N_INT_TYPES - 1)], LITS[rn(sizeof LITS / sizeof LITS[0])]);
            return;
        }
        case 3:
            bp(b, "((%s)(", INT_TYPES[rn(N_INT_TYPES)]);
            gen_expr(b, depth - 1);
            bp(b, "))");
            return;
        case 4:
            bp(b, "(-");
            gen_expr(b, depth - 1);
            bp(b, ")");
            return;
        case 5:
            bp(b, "(~");
            gen_expr(b, depth - 1);
            bp(b, ")");
            return;
        case 6: case 7: {
            /* divisor in [1, 8]: never zero, never -1 */
            bp(b, "(");
            gen_expr(b, depth - 1);
            bp(b, " %s ((", rn(2) ? "/" : "%");
            gen_expr(b, depth - 1);
            bp(b, " & 7) + 1))");
            return;
        }
        case 8: {
            /* shift count in [0, 15] */
            bp(b, "(");
            gen_expr(b, depth - 1);
            bp(b, " %s (", rn(2) ? "<<" : ">>");
            gen_expr(b, depth - 1);
            bp(b, " & 15))");
            return;
        }
        default: {
            static const char *const OPS[] = { "+", "-", "*", "&", "|", "^", "==", "!=", "<", "<=", ">", ">=", "+", "-", "*" };
            bp(b, "(");
            gen_expr(b, depth - 1);
            bp(b, " %s ", OPS[rn(sizeof OPS / sizeof OPS[0])]);
            gen_expr(b, depth - 1);
            bp(b, ")");
            return;
        }
    }
}

static char *gen_program(uint32_t stmts) {
    Buf b = {};
    bp(&b, HDR "int main(int argc, char **argv) {\n");
    static const char *const INITS[] = { "0", "1", "-1", "100", "-100", "200", "-129", "40000", "-40000", "3000000000",
                                         "-3000000000", "123456789012345", "-9223372036854775807", "65535", "4294967295" };
    for (uint32_t t = 0; t < N_INT_TYPES; ++t) {
        for (uint32_t k = 0; k < VARS_PER_TYPE; ++k) {
            /* half the variables depend on argc so the optimizers cannot fold them */
            const char *init = INITS[rn(sizeof INITS / sizeof INITS[0])];
            if (rn(2)) {
                bp(&b, "    %s v%u_%u = (%s)((int64_t)%s * (int64_t)argc);\n", INT_TYPES[t], t, k, INT_TYPES[t], init);
            } else {
                bp(&b, "    %s v%u_%u = (%s)((int64_t)%s);\n", INT_TYPES[t], t, k, INT_TYPES[t], init);
            }
        }
    }
    for (uint32_t s = 0; s < stmts; ++s) {
        uint32_t kind = rn(10);
        if (kind < 6) {
            bp(&b, "    sc_print_i64((int64_t)(");
            gen_expr(&b, 3);
            bp(&b, "));\n");
        } else {
            /* compound assignment / ++ / -- on a non-bool variable, then print it */
            uint32_t t = rn(N_INT_TYPES - 1), k = rn(VARS_PER_TYPE);
            uint32_t op = rn(12);
            if (op < 7) {
                static const char *const COPS[] = { "+=", "-=", "*=", "&=", "|=", "^=", "+=" };
                bp(&b, "    v%u_%u %s ", t, k, COPS[op]);
                gen_expr(&b, 2);
                bp(&b, ";\n");
            } else if (op < 9) {
                bp(&b, "    v%u_%u %s ((", t, k, op == 7 ? "/=" : "%=");
                gen_expr(&b, 2);
                bp(&b, " & 7) + 1);\n");
            } else if (op == 9) {
                bp(&b, "    v%u_%u %s (", t, k, rn(2) ? "<<=" : ">>=");
                gen_expr(&b, 2);
                bp(&b, " & 15);\n");
            } else {
                bp(&b, "    %sv%u_%u%s;\n", op == 10 ? "++" : "", t, k, op == 11 ? "--" : "");
            }
            bp(&b, "    sc_print_i64((int64_t)v%u_%u);\n", t, k);
        }
        bp(&b, "    sc_print(\"%s\");\n", (s % 8 == 7) ? "\\n" : " ");
    }
    bp(&b, "    sc_print(\"\\nend\\n\");\n    return 0;\n}\n");
    return b.p;
}

static void run_int_differential(void) {
    static constexpr uint32_t PROGRAMS = 8;
    static constexpr uint32_t STMTS = 120;
    size_t runs = 0, pass = 0, trapped_programs = 0;
    for (uint32_t p = 0; p < PROGRAMS; ++p) {
        char *src_text = gen_program(STMTS);
        char src[256];
        snprintf(src, sizeof src, "%s/intdiff_%u.sc", WORK, p);
        write_text_file(src, src_text);
        free(src_text);
        for (int mode = 0; mode < 2; ++mode) {
            char *ref_out = nullptr;
            int ref_code = 0;
            for (size_t bi = 0; bi < N_BACKENDS; ++bi) {
                const Backend *b = &g_backends[bi];
                if (!b->available) continue;
                char exe[256];
                snprintf(exe, sizeof exe, "%s/intdiff_%u_%d_%d", WORK, p, (int)bi, mode);
                char *err = nullptr;
                int rc = build_for(b, src, exe, mode == 1, &err);
                ++runs;
                if (rc != 0) {
                    fail("[M5c intdiff] %s program %u%s: build failed (%d):\n%s", b->name, p, mode ? " --trap-overflow" : "", rc, err);
                    free(err);
                    continue;
                }
                free(err);
                ScProcResult r = run_built(b, exe);
                bool trapped = is_trap(r.exit_code);
                if (ref_out == nullptr) {
                    ref_out = r.stdout_buf;
                    r.stdout_buf = nullptr;
                    ref_code = r.exit_code;
                    if (mode == 0 && r.exit_code != 0) {
                        fail("[M5c intdiff] reference program %u exited %d without --trap-overflow", p, r.exit_code);
                    } else {
                        ++pass;
                    }
                    if (mode == 1 && trapped) ++trapped_programs;
                } else if (strcmp(ref_out, r.stdout_buf) != 0 || trapped != is_trap(ref_code) ||
                           (!trapped && r.exit_code != ref_code)) {
                    size_t at = 0;
                    while (ref_out[at] != '\0' && ref_out[at] == r.stdout_buf[at]) ++at;
                    fail("[M5c intdiff] program %u%s: %s differs from %s at byte %zu (exit %d vs %d)\n  ref: %.80s\n  got: %.80s",
                         p, mode ? " --trap-overflow" : "", b->name, g_backends[0].name, at, r.exit_code, ref_code,
                         ref_out + (at > 20 ? at - 20 : 0), r.stdout_buf + (at > 20 ? at - 20 : 0));
                } else {
                    ++pass;
                }
                sc_proc_free(&r);
            }
            free(ref_out);
        }
    }
    if (pass == runs) {
        printf("PASS [M5c intdiff] %u generated programs x %u statements identical on every backend, plain and --trap-overflow "
               "(%zu of %u trap-overflow programs trap at the same statement)\n", PROGRAMS, STMTS, trapped_programs, PROGRAMS);
    }
}

/* ------------------------------------------------------------------------ */
/* 4. Built-in edge differential                                             */
/* ------------------------------------------------------------------------ */

static const char EDGE_SRC[] = HDR
    "int main(int argc, char **argv) {\n"
    "    sc_print_i64(sc_parse_i64(\"99999999999999999999\")); sc_print(\" \");\n"
    "    sc_print_i64(sc_parse_i64(\"-9223372036854775809\")); sc_print(\" \");\n"
    "    sc_print_i64(sc_parse_i64(\"12abc\")); sc_print(\" \");\n"
    "    sc_print_i64(sc_parse_i64(\"\")); sc_print(\" \");\n"
    "    sc_print_i64(sc_parse_i64(\"+7\")); sc_print(\" \");\n"
    "    sc_print_i64(sc_parse_i64(\" 5\")); sc_print(\"\\n\");\n"
    "    sc_print_u64(sc_clz64(0)); sc_print(\" \");\n"
    "    sc_print_u64(sc_ctz64(0)); sc_print(\" \");\n"
    "    sc_print_u64(sc_rotl64(1, 64)); sc_print(\" \");\n"
    "    sc_print_u64(sc_rotl64(1, 65)); sc_print(\" \");\n"
    "    sc_print_u64(sc_rotr64(1, 200)); sc_print(\" \");\n"
    "    sc_print_i64(sc_abs_i64(-9223372036854775807 - 1)); sc_print(\" \");\n"
    "    sc_print_i64(sc_clamp_i64(5, 10, 1)); sc_print(\" \");\n"
    "    sc_print_hex64(0); sc_print(\"\\n\");\n"
    "    double z = (double)(argc - 1);\n"
    "    sc_print_f64(sc_sqrt(-1.0)); sc_print(\" \");\n"
    "    sc_print_f64(1.0 / z); sc_print(\" \");\n"
    "    sc_print_f64(-1.0 / z); sc_print(\" \");\n"
    "    sc_print_f64(1.0e300); sc_print(\" \");\n"
    "    sc_print_f64(-1.0e13); sc_print(\" \");\n"
    "    sc_print_f64(9223372036854.0); sc_print(\" \");\n"
    "    sc_print_f64(-0.0); sc_print(\" \");\n"
    "    sc_print_f64(0.0000005); sc_print(\" \");\n"
    "    sc_print_f64(-0.0000004); sc_print(\" \");\n"
    "    sc_print_f64(2.0000005); sc_print(\" \");\n"
    "    sc_print_f64(3.14159265); sc_print(\" \");\n"
    "    sc_print_f64(-123456.75); sc_print(\" \");\n"
    "    int64_t n = sc_print_f64(-1.5); sc_print(\" \");\n"
    "    sc_print_i64(n); sc_print(\"\\n\");\n"
    "    double xs[12] = { 2.0, 3.0, 0.1, 1.0e-310, 4.9e-324, 1.7976931348623157e308, 1.0e300, 0.5, 1.0e-20, 12345.678, -0.0, 0.0 };\n"
    "    for (size_t i = 0; i < 12; i++) { sc_print_hex64(sc_bit_cast(uint64_t, sc_sqrt(xs[i]))); sc_print(\" \"); }\n"
    "    sc_print_hex64(sc_bit_cast(uint64_t, sc_sqrt(1.0 / z))); sc_print(\"\\n\");\n"
    "    return 0;\n"
    "}\n";

static const char EDGE_GOLDEN[] =
    "7766279631452241919 9223372036854775807 12 0 7 0\n"
    "64 64 1 2 72057594037927936 -9223372036854775808 1 0x0000000000000000\n"
    "nan inf -inf ovf -ovf 9223372036853.999616 0.000000 0.000001 -0.000000 2.000001 3.141593 -123456.750000 -1.500000 9\n"
    /* sqrt bit patterns: glibc libm sqrt() reference (correctly rounded) */
    "0x3ff6a09e667f3bcd 0x3ffbb67ae8584caa 0x3fd43d136248490f 0x1fc1297872d9cbae 0x1e60000000000000 0x5fefffffffffffff "
    "0x5f138d352e5096af 0x3fe6a09e667f3bcd 0x3ddb7cdfd9d7bdbb 0x405bc71c5eab9ed8 0x8000000000000000 0x0000000000000000 "
    "0x7ff0000000000000\n";

static void run_edge_differential(void) {
    char src[256];
    snprintf(src, sizeof src, "%s/edge.sc", WORK);
    write_text_file(src, EDGE_SRC);
    size_t runs = 0, pass = 0;
    for (size_t bi = 0; bi < N_BACKENDS; ++bi) {
        const Backend *b = &g_backends[bi];
        if (!b->available) continue;
        char exe[256];
        snprintf(exe, sizeof exe, "%s/edge_%d", WORK, (int)bi);
        char *err = nullptr;
        int rc = build_for(b, src, exe, false, &err);
        ++runs;
        if (rc != 0) {
            fail("[M5c edge] %s: build failed (%d):\n%s", b->name, rc, err);
            free(err);
            continue;
        }
        free(err);
        ScProcResult r = run_built(b, exe);
        if (r.exit_code == 0 && strcmp(r.stdout_buf, EDGE_GOLDEN) == 0) {
            ++pass;
        } else {
            fail("[M5c edge] %s (exit %d):\n  got:  %s  want: %s", b->name, r.exit_code, r.stdout_buf, EDGE_GOLDEN);
        }
        sc_proc_free(&r);
    }
    if (pass == runs) printf("PASS [M5c edge] built-in edge cases (parse, bits, abs/clamp, sqrt bit-exact, print_f64) match golden on %zu backends\n", runs);
}

/* ------------------------------------------------------------------------ */
/* 5. Driver hardening                                                       */
/* ------------------------------------------------------------------------ */

static void run_driver_checks(void) {
    char src[256];
    snprintf(src, sizeof src, "%s/drv.sc", WORK);
    write_text_file(src, HDR "int main(void) { return 42; }\n");

    /* hostile output path: must be one argv element, never shell text (v5.1.0
     * ran `touch PWNED_M5C` in the working directory through system()) */
    const char *pwned = "PWNED_M5C";
    char hostile[512];
    unlink(pwned);
    snprintf(hostile, sizeof hostile, "%s/o;touch %s;x", WORK, pwned);
    const char *argv_h[] = { SC_BIN, "build", "-o", hostile, src, nullptr };
    ScProcResult r = run_cmd(argv_h);
    if (file_exists(pwned)) {
        fail("[M5c driver] hostile -o path executed a shell command");
    } else if (r.exit_code != 0 || !file_exists(hostile)) {
        fail("[M5c driver] hostile -o path build failed (exit %d):\n%s", r.exit_code, r.stderr_buf);
    } else {
        sc_proc_free(&r);
        const char *argv_run[] = { hostile, nullptr };
        r = run_cmd(argv_run);
        if (r.exit_code == 42) printf("PASS [M5c driver] hostile -o path stays one argument (no shell), binary exits 42\n");
        else fail("[M5c driver] hostile -o binary exited %d", r.exit_code);
    }
    sc_proc_free(&r);

    /* runtime headers found from outside the repository root */
    char cwd[4096], abs_bin[4300], sub[300];
    if (getcwd(cwd, sizeof cwd) == nullptr) abort();
    snprintf(abs_bin, sizeof abs_bin, "%s/%s", cwd, SC_BIN + 2);
    snprintf(sub, sizeof sub, "%s/elsewhere", WORK);
    mkdir(sub, 0755);
    char sub_src[400];
    snprintf(sub_src, sizeof sub_src, "%s/prog.sc", sub);
    write_text_file(sub_src, HDR "int main(void) { sc_print(\"ok\\n\"); return 42; }\n");
    const char *modes[][2] = { { "build", nullptr }, { "verify-filc", nullptr } };
    for (size_t m = 0; m < 2; ++m) {
        if (m == 1 && !g_backends[BK_FILC].available) continue;
        const char *argv_b[] = { abs_bin, modes[m][0], "-o", "prog_out", "prog.sc", nullptr };
        unlink("build/m5c_gate/elsewhere/prog_out");
        ScProcResult rb = run_cmd_in(sub, argv_b);
        if (rb.exit_code != 0) {
            fail("[M5c driver] '%s' from outside the repo root failed (exit %d):\n%s", modes[m][0], rb.exit_code, rb.stderr_buf);
            sc_proc_free(&rb);
            continue;
        }
        sc_proc_free(&rb);
        const char *argv_r[] = { "./prog_out", nullptr };
        ScProcResult rr = run_cmd_in(sub, argv_r);
        if (rr.exit_code == 42 && strcmp(rr.stdout_buf, "ok\n") == 0) {
            printf("PASS [M5c driver] '%s' works outside the repo root (runtime root from /proc/self/exe)\n", modes[m][0]);
        } else {
            fail("[M5c driver] '%s' binary built outside the root exited %d", modes[m][0], rr.exit_code);
        }
        sc_proc_free(&rr);
    }
}

/* ------------------------------------------------------------------------ */
/* 6. Narrow integer values across the C ABI boundary                        */
/* ------------------------------------------------------------------------ */

static const char FFI_C_SRC[] =
    "#include <stdint.h>\n"
    "int32_t c_neg32(void) { return -5; }\n"
    "int16_t c_neg16(void) { return -7; }\n"
    "uint32_t c_big32(void) { return 4000000000u; }\n"
    "__attribute__((visibility(\"hidden\"))) int64_t sc_take(int32_t a, int8_t b, uint16_t c);\n"
    "int64_t c_call_back(void) {\n"
    "    int64_t (*volatile f)(int32_t, int8_t, uint16_t) = sc_take;\n"
    "    return f(-3, -2, 65535);\n"
    "}\n";

static const char FFI_SC_SRC[] = HDR
    "[[sc::ffi_contract(\"reviewed: M5c ABI extension test\")]] extern int32_t c_neg32(void);\n"
    "[[sc::ffi_contract(\"reviewed: M5c ABI extension test\")]] extern int16_t c_neg16(void);\n"
    "[[sc::ffi_contract(\"reviewed: M5c ABI extension test\")]] extern uint32_t c_big32(void);\n"
    "[[sc::ffi_contract(\"reviewed: M5c ABI extension test\")]] extern int64_t c_call_back(void);\n"
    "int64_t sc_take(int32_t a, int8_t b, uint16_t c) { int64_t r = a; r = r * 1000 + b; r = r * 100000 + c; return r; }\n"
    "int main(void) {\n"
    "    int64_t a = c_neg32(); int64_t b = c_neg16(); int64_t c = c_big32();\n"
    "    sc_print_i64(a); sc_print(\" \"); sc_print_i64(b); sc_print(\" \"); sc_print_i64(c); sc_print(\" \");\n"
    "    sc_print_i64(c_neg32() < 0 ? 1 : 0); sc_print(\" \"); sc_print_i64(c_call_back()); sc_print(\"\\n\");\n"
    "    return 0;\n"
    "}\n";

static void run_ffi_extension(void) {
    static const char WANT[] = "-5 -7 4000000000 1 -300134465\n";
    char c_src[256], sc_src[256];
    snprintf(c_src, sizeof c_src, "%s/ffi_c.c", WORK);
    snprintf(sc_src, sizeof sc_src, "%s/ffi.sc", WORK);
    write_text_file(c_src, FFI_C_SRC);
    write_text_file(sc_src, FFI_SC_SRC);
    bool have_clang = has_tool("clang");
    size_t runs = 0, pass = 0;
    for (size_t bi = 0; bi < N_BACKENDS; ++bi) {
        const Backend *b = &g_backends[bi];
        if (!b->available || b->kind == BK_FILC) continue;
        if (b->kind != BK_CC && !have_clang) continue;
        char obj[300], link[340], exe[256];
        if (b->kind == BK_CC) {
            snprintf(link, sizeof link, "--link-obj=%s", c_src);
        } else {
            snprintf(obj, sizeof obj, "%s/ffi_c_%d.o", WORK, (int)bi);
            const char *target = b->kind == BK_NATIVE_A64 ? "--target=aarch64-linux-gnu" : "--target=x86_64-linux-gnu";
            const char *argv_c[] = { "clang", target, "-O2", "-fPIE", "-fvisibility=hidden", "-c", c_src, "-o", obj, nullptr };
            ScProcResult rc = run_cmd(argv_c);
            if (rc.exit_code != 0) {
                fail("[M5c ffi] clang %s failed:\n%s", target, rc.stderr_buf);
                sc_proc_free(&rc);
                continue;
            }
            sc_proc_free(&rc);
            snprintf(link, sizeof link, "--link-obj=%s", obj);
        }
        snprintf(exe, sizeof exe, "%s/ffi_%d", WORK, (int)bi);
        const char *argv_b[10];
        size_t n = 0;
        argv_b[n++] = SC_BIN;
        argv_b[n++] = "build";
        if (b->kind != BK_CC) argv_b[n++] = "--backend=native";
        if (b->kind == BK_NATIVE_A64) argv_b[n++] = "--target=aarch64-linux-gnu";
        argv_b[n++] = link;
        argv_b[n++] = "-o";
        argv_b[n++] = exe;
        argv_b[n++] = sc_src;
        argv_b[n] = nullptr;
        ++runs;
        ScProcResult rb = run_cmd(argv_b);
        if (rb.exit_code != 0) {
            fail("[M5c ffi] %s build failed (%d):\n%s", b->name, rb.exit_code, rb.stderr_buf);
            sc_proc_free(&rb);
            continue;
        }
        sc_proc_free(&rb);
        ScProcResult r = run_built(b, exe);
        if (r.exit_code == 0 && strcmp(r.stdout_buf, WANT) == 0) {
            ++pass;
        } else {
            fail("[M5c ffi] %s: exit %d, got '%s', want '%s'", b->name, r.exit_code, r.stdout_buf, WANT);
        }
        sc_proc_free(&r);
    }
    if (runs > 0 && pass == runs) {
        printf("PASS [M5c ffi] narrow int32/int16/uint32 returns from C and narrow args from C agree on %zu backends\n", runs);
    }
}

/* Plain char signedness follows the target's C ABI: signed on x86-64, unsigned
 * on AArch64 Linux. A freestanding Clang object computes the same expressions
 * for the same target and is linked into the native image (--link-obj); the
 * program prints its own values, then the C reference's. */
static void run_target_char(void) {
    static const char C_REF[] =
        "#include <stdint.h>\n"
        "int64_t c_char_ref(int32_t argc, int32_t which) {\n"
        "    char c = (char)(199 + argc); char d = (char)(argc - 2);\n"
        "    if (which == 0) { int64_t x = c; return x; }\n"
        "    if (which == 1) return d < 0 ? 1 : 0;\n"
        "    return (int64_t)(c + 0);\n"
        "}\n";
    static const char SC_PROG[] = HDR
        "[[sc::ffi_contract(\"reviewed: M5c char reference, pure\")]] extern int64_t c_char_ref(int32_t argc, int32_t which);\n"
        "int main(int argc, char **argv) { char c = (char)(199 + argc); int64_t x = c; char d = (char)(argc - 2);\n"
        "    sc_print_i64(x); sc_print(\" \"); sc_print_i64(d < 0 ? 1 : 0); sc_print(\" \"); sc_print_i64((int64_t)(c + 0)); sc_print(\" | \");\n"
        "    sc_print_i64(c_char_ref(argc, 0)); sc_print(\" \"); sc_print_i64(c_char_ref(argc, 1)); sc_print(\" \");\n"
        "    sc_print_i64(c_char_ref(argc, 2)); sc_print(\"\\n\"); return 0; }\n";
    if (!has_tool("clang")) return;
    char sc_src[256], c_src[256];
    snprintf(sc_src, sizeof sc_src, "%s/chr.sc", WORK);
    snprintf(c_src, sizeof c_src, "%s/chr_ref.c", WORK);
    write_text_file(sc_src, SC_PROG);
    write_text_file(c_src, C_REF);
    size_t runs = 0, pass = 0;
    for (size_t bi = 0; bi < N_BACKENDS; ++bi) {
        const Backend *b = &g_backends[bi];
        if (!b->available || (b->kind != BK_NATIVE_X64 && b->kind != BK_NATIVE_A64)) continue;
        bool a64 = b->kind == BK_NATIVE_A64;
        char obj[256], link[300], exe[256];
        snprintf(obj, sizeof obj, "%s/chr_ref_%d.o", WORK, (int)bi);
        snprintf(link, sizeof link, "--link-obj=%s", obj);
        snprintf(exe, sizeof exe, "%s/chr_%d", WORK, (int)bi);
        const char *argv_c[] = { "clang", a64 ? "--target=aarch64-linux-gnu" : "--target=x86_64-linux-gnu",
                                 "-O1", "-fPIE", "-fvisibility=hidden", "-c", c_src, "-o", obj, nullptr };
        ScProcResult rc = run_cmd(argv_c);
        ++runs;
        if (rc.exit_code != 0) {
            fail("[M5c char] clang reference for %s failed:\n%s", b->name, rc.stderr_buf);
            sc_proc_free(&rc);
            continue;
        }
        sc_proc_free(&rc);
        const char *argv_b[] = { SC_BIN, "build", "--backend=native",
                                 a64 ? "--target=aarch64-linux-gnu" : "--target=x86_64-linux-gnu",
                                 link, "-o", exe, sc_src, nullptr };
        ScProcResult rb = run_cmd(argv_b);
        if (rb.exit_code != 0) {
            fail("[M5c char] %s build failed:\n%s", b->name, rb.stderr_buf);
            sc_proc_free(&rb);
            continue;
        }
        sc_proc_free(&rb);
        ScProcResult got = run_built(b, exe);
        const char *bar = strstr(got.stdout_buf, " | ");
        const char *want = a64 ? "200 0 200 | " : "-56 1 -56 | ";
        bool halves = bar != nullptr && strncmp(got.stdout_buf, bar + 3, (size_t)(bar - got.stdout_buf)) == 0;
        if (got.exit_code == 0 && halves && strncmp(got.stdout_buf, want, strlen(want)) == 0) {
            ++pass;
        } else {
            fail("[M5c char] %s: native | C reference = '%s' (want native = '%s')", b->name, got.stdout_buf, want);
        }
        sc_proc_free(&got);
    }
    if (runs > 0 && pass == runs) {
        printf("PASS [M5c char] plain char is signed on x86-64 and unsigned on AArch64, matching Clang on %zu targets\n", runs);
    }
}

/* ------------------------------------------------------------------------ */
/* 7. Drop glue in every native configuration                                */
/* ------------------------------------------------------------------------ */

/* ADR 0001 decision 7: native code runs a value destructor through an owned
 * pointer and frees nothing, so the pointee here is stack storage, which
 * Backend A and Fil-C would free. The commit before drop glue printed only
 * "end". */
static const char VALUE_DESTRUCTOR_SRC[] = HDR
    "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
    "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
    "static void hold(struct Tok *_Owned _Nullable p) { (void)p; }\n"
    ARGS "(void)argv; int64_t store[1] = { argc + 6 };\n"
    "__unsafe { hold((struct Tok *_Owned _Nullable)&store[0]); }\n"
    "sc_print(\"end\\n\"); return 0; }\n";

/* Writing an owned field of a struct with a custom destructor drops the
 * field's old value at the store; at scope exit only the destructor runs,
 * and it releases the field it empties with _Take (ADR 0002 decision 3).
 * Native only, for the reason the value destructor probe is. */
static const char CUSTOM_FIELD_SRC[] = HDR
    "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
    "static void tok_drop(struct Tok *t) { sc_print(\"drop \"); sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
    "[[sc::drop(cd_drop)]] struct Cd { int64_t id; struct Tok *_Owned _Nullable a; };\n"
    "static void cd_drop(struct Cd *c) { sc_print(\"cd \"); sc_print_i64(c->id); sc_print(\"\\n\");\n"
    "  struct Tok *_Owned _Nullable a = _Take(c->a); (void)a; }\n"
    ARGS "(void)argv; int64_t s1[1] = { argc + 7 }; int64_t s2[1] = { argc + 8 };\n"
    "{ struct Cd c = { .id = 7, .a = nullptr };\n"
    "  __unsafe { c.a = (struct Tok *_Owned _Nullable)&s1[0]; }\n"
    "  __unsafe { struct Tok *_Owned _Nullable n = (struct Tok *_Owned _Nullable)&s2[0]; c.a = n; }\n"
    "  sc_print(\"f\\n\"); }\n"
    "sc_print(\"end\\n\"); return 0; }\n";

typedef enum NativeRunner { RUN_DIRECT, RUN_QEMU_A64, RUN_QEMU_X64_MAX, RUN_WINE } NativeRunner;

typedef struct NativeConfig {
    const char *name;
    const char *target;
    const char *cpu; /* nullptr: the target's baseline */
    NativeRunner runner;
} NativeConfig;

static ScProcResult run_native_config(const NativeConfig *c, const char *exe) {
    const char *argv[10];
    size_t n = 0;
    if (c->runner == RUN_QEMU_A64) {
        argv[n++] = "qemu-aarch64";
    } else if (c->runner == RUN_QEMU_X64_MAX) {
        argv[n++] = "qemu-x86_64";
        argv[n++] = "-cpu";
        argv[n++] = "max";
    } else if (c->runner == RUN_WINE) {
        argv[n++] = "env";
        argv[n++] = "WINEDEBUG=-all";
        argv[n++] = "WINEDLLOVERRIDES=winedbg.exe=d";
        argv[n++] = "firejail";
        argv[n++] = "--quiet";
        argv[n++] = "--deterministic-exit-code";
        argv[n++] = "/usr/bin/wine";
    }
    argv[n++] = exe;
    argv[n] = nullptr;
    return run_cmd(argv);
}

/* Safe C23 cannot construct a nonempty owned slice. The C fixture fills the
 * ABI descriptor from a heap buffer the program already allocated. */
static constexpr char SLICE_FFI_C[] = WORK "/owned_slice.c";
static constexpr char SLICE_FFI_SC[] = WORK "/owned_slice.sc";

static void write_owned_slice_probe(void) {
    write_text_file(SLICE_FFI_C,
        "struct Tok;\n"
        "struct sc_slice_struct_Tok { struct Tok *ptr; __SIZE_TYPE__ len; };\n"
        "struct sc_slice_struct_Tok make_owned_slice(struct Tok *p, __SIZE_TYPE__ len) {\n"
        "    return (struct sc_slice_struct_Tok){ p, len };\n"
        "}\n");
    write_text_file(SLICE_FFI_SC, HDR
        "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
        "static void tok_drop(struct Tok *t) { sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
        "struct Tok[_Slice] _Owned make_owned_slice(struct Tok *p, size_t len);\n"
        "static void consume(struct Tok[_Slice] _Owned s) { (void)s.len; sc_print(\"move\\n\"); }\n"
        "static struct Tok[_Slice] _Owned fresh(int64_t v) {\n"
        "    __unsafe {\n"
        "        struct Tok *p = (struct Tok *)sc_alloc_pages(4096);\n"
        "        if (p == nullptr) sc_exit(1);\n"
        "        p[0].v = v; p[1].v = v + 1;\n"
        "        return make_owned_slice(p, 2);\n"
        "    }\n"
        "}\n"
        "static void probe(bool move) {\n"
        "    struct Tok[_Slice] _Owned s = fresh(1);\n"
        "    if (move) consume(s);\n"
        "    sc_print(\"end\\n\");\n"
        "}\n"
        "static void overwrite(bool move) {\n"
        "    struct Tok[_Slice] _Owned s = fresh(3);\n"
        "    if (move) consume(s);\n"
        "    s = fresh(5);\n"
        "    sc_print(\"stored\\n\");\n"
        "}\n"
        "static void slice_array(void) {\n"
        "    struct Tok rows[2][_Slice] _Owned = { fresh(70), fresh(72) };\n"
        "    rows[0] = fresh(74);\n"
        "    sc_print(\"array\\n\");\n"
        "}\n"
        ARGS "(void)argv; probe(argc != 1); probe(argc == 1); overwrite(argc != 1); overwrite(argc == 1); slice_array(); return 0; }\n");
}

static bool build_slice_probe_part(const char *name, const char *const argv[]) {
    ScProcResult build = run_cmd(argv);
    bool ok = build.exit_code == 0;
    if (!ok) fail("[M5c owned slice] %s: build failed (%d):\n%s", name, build.exit_code, build.stderr_buf);
    sc_proc_free(&build);
    return ok;
}

static void run_owned_slice_probe(const Backend *host, const NativeConfig *native, size_t index) {
    const char *name = host != nullptr ? host->name : native->name;
    char exe[256], link[256];
    const char *args[12] = { SC_BIN };
    size_t n = 1;
    snprintf(exe, sizeof exe, "%s/owned_slice_%zu%s", WORK, index,
             native != nullptr && native->runner == RUN_WINE ? ".exe" : "");
    if (host != nullptr) {
        args[n++] = host->kind == BK_FILC ? "verify-filc" : "build";
        if (host->kind == BK_CC) args[n++] = "--backend=cc";
        snprintf(link, sizeof link, "--link-obj=%s", SLICE_FFI_C);
    } else {
        char object[128];
        snprintf(object, sizeof object, "%s/owned_slice_%zu.o", WORK, index);
        const char *clang[] = { "clang", native->target,
                                native->runner == RUN_WINE ? "-fno-stack-protector" : "-fPIE",
                                "-O2", "-ffreestanding", "-c", SLICE_FFI_C, "-o", object, nullptr };
        if (!build_slice_probe_part(name, clang)) return;
        args[n++] = "build";
        args[n++] = "--backend=native";
        args[n++] = native->target;
        if (native->cpu != nullptr) args[n++] = native->cpu;
        snprintf(link, sizeof link, "--link-obj=%s", object);
    }
    args[n++] = link;
    args[n++] = "-o";
    args[n++] = exe;
    args[n++] = SLICE_FFI_SC;
    args[n] = nullptr;
    if (!build_slice_probe_part(name, args)) return;
    ScProcResult got = host != nullptr ? run_built(host, exe) : run_native_config(native, exe);
    const char *want = "end\n2\n1\nmove\n2\n1\nend\n4\n3\nstored\n6\n5\nmove\n4\n3\nstored\n6\n5\n"
                       "71\n70\narray\n73\n72\n75\n74\n";
    if (got.exit_code == 0 && strcmp(got.stdout_buf, want) == 0) {
        printf("PASS [M5c owned slice] %s: reverse drops on both paths at scope exit and overwrite\n", name);
    } else {
        fail("[M5c owned slice] %s: exit %d, stdout '%s'\n%s", name, got.exit_code, got.stdout_buf, got.stderr_buf);
    }
    sc_proc_free(&got);
}

/* The drop glue probes of the trap matrix, and the value destructor probe,
 * on SSE2, AVX2, AArch64 and Win64: the trap matrix covers only the first and
 * third, and the value destructor probe cannot run on Backend A or Fil-C. */
static void run_native_drop_glue(void) {
    write_owned_slice_probe();
    for (size_t bi = 0; bi < N_BACKENDS; ++bi) {
        const Backend *b = &g_backends[bi];
        if (b->available && (b->kind == BK_CC || b->kind == BK_FILC)) run_owned_slice_probe(b, nullptr, bi);
    }

    static constexpr size_t capacity = sizeof TRAP_CASES / sizeof TRAP_CASES[0] + 2;
    const char *glue_src[capacity];
    const char *glue_name[capacity];
    const char *glue_want[capacity];
    size_t programs = 0;
    for (size_t i = 0; i < sizeof TRAP_CASES / sizeof TRAP_CASES[0]; ++i) {
        if (strncmp(TRAP_CASES[i].name, "glue", 4) != 0) continue;
        glue_src[programs] = TRAP_CASES[i].src;
        glue_name[programs] = TRAP_CASES[i].name;
        glue_want[programs++] = TRAP_CASES[i].stdout_expect;
    }
    glue_src[programs] = VALUE_DESTRUCTOR_SRC;
    glue_name[programs] = "glue: value destructor through an owned pointer";
    glue_want[programs++] = "drop 7\nend\n";
    glue_src[programs] = CUSTOM_FIELD_SRC;
    glue_name[programs] = "glue: overwrite a field of a struct with a custom destructor";
    glue_want[programs++] = "drop 8\nf\ncd 7\ndrop 9\nend\n";

    bool avx2_direct = host_has_avx2();
    const NativeConfig configs[] = {
        { "native x86-64 SSE2", "--target=x86_64-linux-gnu", "--cpu-features=sse2", RUN_DIRECT },
        { "native x86-64 AVX2", "--target=x86_64-linux-gnu", "--cpu-features=avx2",
          avx2_direct ? RUN_DIRECT : RUN_QEMU_X64_MAX },
        { "native AArch64 (qemu)", "--target=aarch64-linux-gnu", nullptr, RUN_QEMU_A64 },
        { "native Win64 (wine)", "--target=x86_64-windows-msvc", nullptr, RUN_WINE },
    };
    size_t runs = 0, pass = 0;
    for (size_t ci = 0; ci < sizeof configs / sizeof configs[0]; ++ci) {
        const NativeConfig *c = &configs[ci];
        const char *tool = c->runner == RUN_QEMU_A64     ? "qemu-aarch64"
                           : c->runner == RUN_QEMU_X64_MAX ? "qemu-x86_64"
                           : c->runner == RUN_WINE         ? "wine"
                                                           : nullptr;
        if ((tool != nullptr && !has_tool(tool)) || (c->runner == RUN_WINE && !has_tool("firejail"))) {
            printf("SKIP [M5c glue] %s: %s not installed\n", c->name, tool);
            continue;
        }
        run_owned_slice_probe(nullptr, c, N_BACKENDS + ci);
        for (size_t p = 0; p < programs; ++p) {
            char src[256], exe[256];
            snprintf(src, sizeof src, "%s/glue_%zu.sc", WORK, p);
            snprintf(exe, sizeof exe, "%s/glue_%zu_%zu%s", WORK, p, ci, c->runner == RUN_WINE ? ".exe" : "");
            write_text_file(src, glue_src[p]);
            const char *argv[10] = { SC_BIN, "build", "--backend=native", c->target };
            size_t n = 4;
            if (c->cpu != nullptr) argv[n++] = c->cpu;
            argv[n++] = "-o";
            argv[n++] = exe;
            argv[n++] = src;
            argv[n] = nullptr;
            ScProcResult rb = run_cmd(argv);
            ++runs;
            if (rb.exit_code != 0) {
                fail("[M5c glue] '%s' on %s: build failed (%d):\n%s", glue_name[p], c->name, rb.exit_code, rb.stderr_buf);
                sc_proc_free(&rb);
                continue;
            }
            sc_proc_free(&rb);
            ScProcResult r = run_native_config(c, exe);
            if (r.exit_code == 0 && strcmp(r.stdout_buf, glue_want[p]) == 0) {
                ++pass;
            } else {
                fail("[M5c glue] '%s' on %s: exit %d, stdout '%s' (want '%s')", glue_name[p], c->name, r.exit_code,
                     r.stdout_buf, glue_want[p]);
            }
            sc_proc_free(&r);
        }
    }
    if (runs > 0 && pass == runs) {
        printf("PASS [M5c glue] %zu drop glue probes print their destructor runs in %zu native runs\n", programs, runs);
    }
}

int main(void) {
    if (!file_exists(SC_BIN)) {
        fprintf(stderr, "FAIL: %s not built\n", SC_BIN);
        return 1;
    }
    mkdir("build", 0755);
    mkdir(WORK, 0755);
    /* SC_M5C_SEED=<n> re-runs the generated differential with another program set */
    const char *seed = getenv("SC_M5C_SEED");
    if (seed != nullptr && *seed != '\0') {
        g_rng ^= strtoull(seed, nullptr, 0) * 0x9E3779B97F4A7C15ULL;
        if (g_rng == 0) g_rng = 1;
        printf("INFO [M5c] generated differential seed override: %s\n", seed);
    }
    g_backends[BK_NATIVE_A64].available = has_tool("qemu-aarch64");
    g_backends[BK_FILC].available = file_exists("/opt/fil/bin/filcc");
    for (size_t bi = 0; bi < N_BACKENDS; ++bi) {
        if (!g_backends[bi].available) printf("SKIP [M5c] %s: tool not installed\n", g_backends[bi].name);
    }

    run_static_cases();
    run_trap_matrix();
    run_int_differential();
    run_edge_differential();
    run_driver_checks();
    run_ffi_extension();
    run_target_char();
    run_native_drop_glue();

    if (g_failures != 0) {
        printf("M5c AUDIT GATE FAILED: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("ALL M5c DRIFT & SOUNDNESS AUDIT TESTS PASSED (Fil-C C23 runner)!\n");
    return 0;
}

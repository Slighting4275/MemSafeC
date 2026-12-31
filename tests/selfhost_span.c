/* See selfhost_span.h. */

#define _XOPEN_SOURCE 700

#include "selfhost_span.h"
#include "common/span.h"
#include "span_sc.h"
#include "test_process.h"

#include <inttypes.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define sc_srcmgr_init stage0_srcmgr_init
#define sc_srcmgr_destroy stage0_srcmgr_destroy
#define sc_srcmgr_add_buffer stage0_srcmgr_add_buffer
#define sc_srcmgr_load_file stage0_srcmgr_load_file
#define sc_srcmgr_get stage0_srcmgr_get
#define sc_srcmgr_line_col stage0_srcmgr_line_col
#define sc_srcmgr_line_slice stage0_srcmgr_line_slice
#include "common/span.c"
#undef sc_srcmgr_init
#undef sc_srcmgr_destroy
#undef sc_srcmgr_add_buffer
#undef sc_srcmgr_load_file
#undef sc_srcmgr_get
#undef sc_srcmgr_line_col
#undef sc_srcmgr_line_slice

typedef struct SpanApi {
    void (*init)(ScSourceManager *sm);
    void (*destroy)(ScSourceManager *sm);
    ScFileId (*add_buffer)(ScSourceManager *sm, const char *path, const char *content, size_t len);
    ScFileId (*load_file)(ScSourceManager *sm, const char *path);
    const ScSourceFile *(*get)(const ScSourceManager *sm, ScFileId id);
    ScLineCol (*line_col)(const ScSourceManager *sm, ScSpan span);
    const char *(*line_slice)(const ScSourceManager *sm, ScFileId id, uint32_t line, size_t *out_len);
} SpanApi;

static const SpanApi STAGE0 = {
    stage0_srcmgr_init,
    stage0_srcmgr_destroy,
    stage0_srcmgr_add_buffer,
    stage0_srcmgr_load_file,
    stage0_srcmgr_get,
    stage0_srcmgr_line_col,
    stage0_srcmgr_line_slice,
};

static const SpanApi SHIPPED = {
    sc_srcmgr_init,
    sc_srcmgr_destroy,
    sc_srcmgr_add_buffer,
    sc_srcmgr_load_file,
    sc_srcmgr_get,
    sc_srcmgr_line_col,
    sc_srcmgr_line_slice,
};

typedef struct Sample {
    const char *path;
    const char *data;
    size_t len;
} Sample;

/* Explicit-length samples covering empty files, LF/CRLF/CRCRNL/mid-line CR,
 * trailing vs non-trailing newlines, multi-line files, and binary/embedded-NUL
 * buffers (#embed compatibility). */
static const char BIN_NUL_1[] = { 'a', '\0', 'b', '\n', '\0', '\r', '\n', '\0', 'z' };
static const char BIN_NUL_2[] = { '\0', '\0', '\n', '\0' };
static const char BIN_NUL_3[] = { '\r', '\0', '\r', '\r', '\n', '\0', '\r' };

static const Sample SAMPLES[] = {
    /* Family 1: Empty file */
    { "empty.sc", "", 0 },
    /* Family 2: Line endings (\n, \r\n, trailing \r\r\n, bare mid-line \r) */
    { "just_lf.sc", "\n", 1 },
    { "just_crlf.sc", "\r\n", 2 },
    { "lf_multi.sc", "alpha\nbeta\ngamma\n", 17 },
    { "crlf_multi.sc", "alpha\r\nbeta\r\ngamma\r\n", 20 },
    { "crcrnl.sc", "lead\r\r\ntail\r\r\r\n", 15 },
    { "mid_cr_nl.sc", "a\rb\nc\rd\re\r\n", 11 },
    { "mid_cr_eof.sc", "a\rb", 3 },
    { "only_cr.sc", "\r\r", 2 },
    { "blank_lines.sc", "\n\n\r\n\n", 5 },
    /* Family 3: Trailing newline vs no trailing newline */
    { "trail_nl.sc", "a\n", 2 },
    { "no_trail_nl.sc", "a", 1 },
    { "two_no_trail.sc", "first\nsecond", 12 },
    { "two_trail.sc", "first\nsecond\n", 13 },
    /* Family 7: Binary / embedded-NUL buffers */
    { "bin1.dat", BIN_NUL_1, sizeof BIN_NUL_1 },
    { "bin2.dat", BIN_NUL_2, sizeof BIN_NUL_2 },
    { "bin3.dat", BIN_NUL_3, sizeof BIN_NUL_3 },
};
static constexpr size_t SAMPLE_COUNT = sizeof SAMPLES / sizeof *SAMPLES;

static bool same_file(const ScSourceFile *a, const ScSourceFile *b) {
    if ((a == nullptr) != (b == nullptr)) return false;
    if (a == nullptr) return true;
    if (strcmp(a->path, b->path) != 0) return false;
    if (a->len != b->len) return false;
    if (a->content[a->len] != '\0' || b->content[b->len] != '\0') return false;
    if (a->len > 0 && memcmp(a->content, b->content, a->len) != 0) return false;
    if (a->line_count != b->line_count) return false;
    if (a->line_count > 0 && memcmp(a->line_starts, b->line_starts, a->line_count * sizeof(uint32_t)) != 0) return false;
    return true;
}

static bool same_lc(ScLineCol a, ScLineCol b) {
    return a.line == b.line && a.col == b.col;
}

static bool same_slice(const char *sa, size_t la, const char *sb, size_t lb) {
    if (la != lb) return false;
    if (la == 0) return sa != nullptr && sb != nullptr && *sa == '\0' && *sb == '\0' ? true : sa != nullptr && sb != nullptr;
    return memcmp(sa, sb, la) == 0;
}

static void write_raw_file(const char *path, const char *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    REQUIRE(fp != nullptr);
    if (len > 0) REQUIRE(fwrite(data, 1, len, fp) == len);
    REQUIRE(fclose(fp) == 0);
}

/* Compares two APIs across all 9 edge-case families and returns failed count. */
static size_t compare_apis(const char *work_dir, const SpanApi *a, const SpanApi *b, size_t *total) {
    size_t failed = 0;
    ScSourceManager ma = {}, mb = {};
    a->init(&ma);
    b->init(&mb);

    failed += (ma.builtin_file != mb.builtin_file || ma.count != mb.count || ma.cap != mb.cap);
    ++*total;

    /* Families 1, 2, 3, 4, 5, 7: add every sample buffer and check every offset & line. */
    for (size_t i = 0; i < SAMPLE_COUNT; ++i) {
        ScFileId ida = a->add_buffer(&ma, SAMPLES[i].path, SAMPLES[i].data, SAMPLES[i].len);
        ScFileId idb = b->add_buffer(&mb, SAMPLES[i].path, SAMPLES[i].data, SAMPLES[i].len);
        failed += (ida != idb || ma.count != mb.count || ma.cap != mb.cap);
        ++*total;
        const ScSourceFile *fa = a->get(&ma, ida);
        const ScSourceFile *fb = b->get(&mb, idb);
        failed += !same_file(fa, fb);
        ++*total;
        if (fa == nullptr || fb == nullptr) continue;

        /* Offsets: 0..len, len+1, len+100, UINT32_MAX (clamping & EOF). */
        for (size_t off = 0; off <= SAMPLES[i].len + 2; ++off) {
            ScLineCol lca = a->line_col(&ma, sc_span_make(ida, (uint32_t)off, 0));
            ScLineCol lcb = b->line_col(&mb, sc_span_make(idb, (uint32_t)off, 0));
            failed += !same_lc(lca, lcb);
            ++*total;
        }
        const uint32_t big_offsets[] = { (uint32_t)SAMPLES[i].len + 100U, UINT32_MAX - 1U, UINT32_MAX };
        for (size_t k = 0; k < sizeof big_offsets / sizeof *big_offsets; ++k) {
            ScLineCol lca = a->line_col(&ma, sc_span_make(ida, big_offsets[k], 1));
            ScLineCol lcb = b->line_col(&mb, sc_span_make(idb, big_offsets[k], 1));
            failed += !same_lc(lca, lcb);
            ++*total;
        }

        /* Lines: 0 (invalid), 1..line_count, line_count+1, UINT32_MAX (invalid). */
        const uint32_t max_ln = fa->line_count + 2;
        for (uint32_t ln = 0; ln <= max_ln; ++ln) {
            size_t la = 0x55AAU, lb = 0x55AAU;
            const char *sa = a->line_slice(&ma, ida, ln, &la);
            const char *sb = b->line_slice(&mb, idb, ln, &lb);
            failed += !same_slice(sa, la, sb, lb);
            if (ln == 0 || ln > fa->line_count) {
                failed += !(la == 0 && sa[0] == '\0' && lb == 0 && sb[0] == '\0');
            }
            ++*total;
        }
        {
            size_t la = 99, lb = 99;
            const char *sa = a->line_slice(&ma, ida, UINT32_MAX, &la);
            const char *sb = b->line_slice(&mb, idb, UINT32_MAX, &lb);
            failed += !(la == 0 && lb == 0 && sa[0] == '\0' && sb[0] == '\0');
            ++*total;
        }
    }

    /* Family 5: Invalid ScFileId (0, count+1, UINT32_MAX). */
    const ScFileId bad_ids[] = { SC_FILE_NONE, ma.count + 1, UINT32_MAX };
    for (size_t k = 0; k < sizeof bad_ids / sizeof *bad_ids; ++k) {
        failed += (a->get(&ma, bad_ids[k]) != b->get(&mb, bad_ids[k]));
        failed += !same_lc(a->line_col(&ma, sc_span_make(bad_ids[k], 0, 0)),
                           b->line_col(&mb, sc_span_make(bad_ids[k], 0, 0)));
        size_t la = 77, lb = 77;
        const char *sa = a->line_slice(&ma, bad_ids[k], 1, &la);
        const char *sb = b->line_slice(&mb, bad_ids[k], 1, &lb);
        failed += !(la == 0 && lb == 0 && sa[0] == '\0' && sb[0] == '\0');
        *total += 3;
    }

    /* Family 6 & 9: add_buffer non-aliasing on duplicate path + capacity growth (8->16->32->64). */
    ScFileId dup_a1 = a->add_buffer(&ma, "dup.sc", "same\n", 5);
    ScFileId dup_b1 = b->add_buffer(&mb, "dup.sc", "same\n", 5);
    ScFileId dup_a2 = a->add_buffer(&ma, "dup.sc", "same\n", 5);
    ScFileId dup_b2 = b->add_buffer(&mb, "dup.sc", "same\n", 5);
    failed += !(dup_a1 == dup_b1 && dup_a2 == dup_b2 && dup_a2 == dup_a1 + 1);
    ++*total;

    for (uint32_t i = 0; i < 40; ++i) {
        char name[32];
        snprintf(name, sizeof name, "grow_%u.sc", i);
        ScFileId ga = a->add_buffer(&ma, name, "x\ny\n", 4);
        ScFileId gb = b->add_buffer(&mb, name, "x\ny\n", 4);
        failed += !(ga == gb && ma.count == mb.count && ma.cap == mb.cap);
        ++*total;
    }

    /* Family 7 & 9: load_file directory guard, missing file, dedup, same-path/different-content,
     * different-path/same-content, and embedded-NUL binary files. */
    uint32_t count_a_before = ma.count, count_b_before = mb.count;
    ScFileId dir_a = a->load_file(&ma, work_dir);
    ScFileId dir_b = b->load_file(&mb, work_dir);
    failed += !(dir_a == SC_FILE_NONE && dir_b == SC_FILE_NONE &&
                ma.count == count_a_before && mb.count == count_b_before);
    ++*total;

    char missing[512], path1[512], path2[512], bin_path[512];
    snprintf(missing, sizeof missing, "%s/does-not-exist.sc", work_dir);
    snprintf(path1, sizeof path1, "%s/file_one.sc", work_dir);
    snprintf(path2, sizeof path2, "%s/file_two.sc", work_dir);
    snprintf(bin_path, sizeof bin_path, "%s/file_bin.dat", work_dir);

    ScFileId miss_a = a->load_file(&ma, missing);
    ScFileId miss_b = b->load_file(&mb, missing);
    failed += !(miss_a == SC_FILE_NONE && miss_b == SC_FILE_NONE &&
                ma.count == count_a_before && mb.count == count_b_before);
    ++*total;

    write_raw_file(path1, "line1\nline2\r\n", 13);
    write_raw_file(path2, "line1\nline2\r\n", 13);
    ScFileId f1a = a->load_file(&ma, path1);
    ScFileId f1b = b->load_file(&mb, path1);
    ScFileId f1a_again = a->load_file(&ma, path1);
    ScFileId f1b_again = b->load_file(&mb, path1);
    failed += !(f1a != SC_FILE_NONE && f1a == f1b && f1a_again == f1a && f1b_again == f1b && ma.count == mb.count);
    ++*total;

    /* Different path, same content -> must NOT deduplicate. */
    ScFileId f2a = a->load_file(&ma, path2);
    ScFileId f2b = b->load_file(&mb, path2);
    failed += !(f2a == f2b && f2a != f1a && ma.count == mb.count);
    ++*total;

    /* Same path, different content -> must NOT deduplicate; old ID keeps old bytes. */
    write_raw_file(path1, "changed\ncontent\n", 16);
    ScFileId f1a_mod = a->load_file(&ma, path1);
    ScFileId f1b_mod = b->load_file(&mb, path1);
    failed += !(f1a_mod == f1b_mod && f1a_mod != f1a && ma.count == mb.count);
    failed += !same_file(a->get(&ma, f1a), b->get(&mb, f1b));
    failed += !same_file(a->get(&ma, f1a_mod), b->get(&mb, f1b_mod));
    *total += 3;

    /* Binary / embedded-NUL file dedup vs differing byte after NUL. */
    static const char bin_a[6] = { 'k', '\0', '1', '\n', '\0', 'x' };
    static const char bin_b[6] = { 'k', '\0', '2', '\n', '\0', 'x' };
    write_raw_file(bin_path, bin_a, sizeof bin_a);
    ScFileId ba1 = a->load_file(&ma, bin_path);
    ScFileId bb1 = b->load_file(&mb, bin_path);
    ScFileId ba2 = a->load_file(&ma, bin_path);
    ScFileId bb2 = b->load_file(&mb, bin_path);
    failed += !(ba1 == bb1 && ba2 == ba1 && bb2 == bb1);
    ++*total;

    write_raw_file(bin_path, bin_b, sizeof bin_b);
    ScFileId ba3 = a->load_file(&ma, bin_path);
    ScFileId bb3 = b->load_file(&mb, bin_path);
    failed += !(ba3 == bb3 && ba3 != ba1 && ma.count == mb.count);
    failed += !same_file(a->get(&ma, ba1), b->get(&mb, bb1));
    failed += !same_file(a->get(&ma, ba3), b->get(&mb, bb3));
    *total += 3;

    REQUIRE(unlink(path1) == 0);
    REQUIRE(unlink(path2) == 0);
    REQUIRE(unlink(bin_path) == 0);

    a->destroy(&ma);
    b->destroy(&mb);
    failed += !(ma.files == nullptr && mb.files == nullptr && ma.count == 0 && mb.count == 0 && ma.cap == 0 && mb.cap == 0);
    ++*total;
    return failed;
}

/* Explicit assertions on every named expectation in the 9 families. */
static void check_explicit_expectations(void) {
    ScSourceManager sm = {};
    sc_srcmgr_init(&sm);

    /* Family 1: Empty file */
    ScFileId empty = sc_srcmgr_add_buffer(&sm, "e.sc", "", 0);
    const ScSourceFile *ef = sc_srcmgr_get(&sm, empty);
    REQUIRE(ef != nullptr && ef->len == 0 && ef->line_count == 1 && ef->line_starts[0] == 0);
    REQUIRE(same_lc(sc_srcmgr_line_col(&sm, sc_span_make(empty, 0, 0)), (ScLineCol){ 1, 1 }));
    REQUIRE(same_lc(sc_srcmgr_line_col(&sm, sc_span_make(empty, 50, 0)), (ScLineCol){ 1, 1 }));
    size_t len = 99;
    const char *sl = sc_srcmgr_line_slice(&sm, empty, 1, &len);
    REQUIRE(len == 0 && sl[0] == '\0');

    /* Family 2: Line endings (\n, \r\n, \r\r\n, bare mid-line \r) */
    ScFileId le = sc_srcmgr_add_buffer(&sm, "le.sc", "x\ny\r\nz\r\r\na\rb\n", 13);
    sl = sc_srcmgr_line_slice(&sm, le, 1, &len);
    REQUIRE(len == 1 && memcmp(sl, "x", 1) == 0);
    sl = sc_srcmgr_line_slice(&sm, le, 2, &len);
    REQUIRE(len == 1 && memcmp(sl, "y", 1) == 0);
    sl = sc_srcmgr_line_slice(&sm, le, 3, &len);
    REQUIRE(len == 1 && memcmp(sl, "z", 1) == 0);
    sl = sc_srcmgr_line_slice(&sm, le, 4, &len);
    REQUIRE(len == 3 && memcmp(sl, "a\rb", 3) == 0);
    sl = sc_srcmgr_line_slice(&sm, le, 5, &len);
    REQUIRE(len == 0 && sl[0] == '\0');

    /* Family 3: Trailing newline vs no trailing newline */
    ScFileId tn = sc_srcmgr_add_buffer(&sm, "tn.sc", "a\n", 2);
    const ScSourceFile *tnf = sc_srcmgr_get(&sm, tn);
    REQUIRE(tnf != nullptr && tnf->line_count == 2 && tnf->line_starts[0] == 0 && tnf->line_starts[1] == 2);
    REQUIRE(same_lc(sc_srcmgr_line_col(&sm, sc_span_make(tn, 2, 0)), (ScLineCol){ 2, 1 }));
    sl = sc_srcmgr_line_slice(&sm, tn, 2, &len);
    REQUIRE(len == 0 && sl[0] == '\0');

    ScFileId ntn = sc_srcmgr_add_buffer(&sm, "ntn.sc", "a", 1);
    const ScSourceFile *ntnf = sc_srcmgr_get(&sm, ntn);
    REQUIRE(ntnf != nullptr && ntnf->line_count == 1 && ntnf->line_starts[0] == 0);
    REQUIRE(same_lc(sc_srcmgr_line_col(&sm, sc_span_make(ntn, 1, 0)), (ScLineCol){ 1, 2 }));
    sl = sc_srcmgr_line_slice(&sm, ntn, 1, &len);
    REQUIRE(len == 1 && sl[0] == 'a');

    /* Family 4 & 5: span.sc direct guards (empty line_starts, content.len >= UINT32_MAX). */
    const uint32_t dummy_starts[1] = { 0 };
    const uint8_t dummy_byte[1] = { 'a' };
    struct SpanLineCol empty_lc = span_line_col((sc_slice_c_uint32_t){ dummy_starts, 0 }, 10, 3);
    REQUIRE(empty_lc.line == 0 && empty_lc.col == 0);
    REQUIRE(span_count_lines((sc_slice_c_uint8_t){ dummy_byte, (size_t)UINT32_MAX }) == 0);
    REQUIRE(span_count_lines((sc_slice_c_uint8_t){ dummy_byte, (size_t)UINT32_MAX + 1U }) == 0);
    uint32_t out_starts[1] = { 99 };
    REQUIRE(span_fill_line_starts((sc_slice_c_uint8_t){ dummy_byte, (size_t)UINT32_MAX },
                                  (sc_slice_uint32_t){ out_starts, 1 }) == 0);
    struct SpanLineRange bad_r = span_line_range((sc_slice_c_uint8_t){ dummy_byte, (size_t)UINT32_MAX },
                                                 (sc_slice_c_uint32_t){ dummy_starts, 1 }, 1);
    REQUIRE(!bad_r.valid && bad_r.start == 0 && bad_r.len == 0);

    /* Family 6: Checked capacity growth & overflow guards. */
    REQUIRE(span_grow_files_cap(0, 8) == 8);
    REQUIRE(span_grow_files_cap(6, 8) == 8);
    REQUIRE(span_grow_files_cap(7, 8) == 16);
    REQUIRE(span_grow_files_cap(15, 16) == 32);
    REQUIRE(span_grow_files_cap(0x3FFFFFFFU, 0x40000000U) == 0x80000000U);
    REQUIRE(span_grow_files_cap(0x7FFFFFFEU, 0x80000000U) == 0x80000000U);
    REQUIRE(span_grow_files_cap(0x7FFFFFFFU, 0x80000000U) == 0);
    REQUIRE(span_grow_files_cap(UINT32_MAX, 8) == 0);
    REQUIRE(span_grow_files_cap(UINT32_MAX, UINT32_MAX) == 0);
    REQUIRE(span_grow_files_cap(0, 0) == 0);
    REQUIRE(span_grow_files_cap(0x80000000U, 8) == 0);

    sc_srcmgr_destroy(&sm);
}

/* Forked child checks that fatal overflow guards abort cleanly via sc_span_oom. */
static void expect_span_oom(void (*fn)(void)) {
    fflush(stdout);
    fflush(stderr);
    int pipefd[2] = { -1, -1 };
    REQUIRE(pipe(pipefd) == 0);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        fn();
        _exit(0);
    }
    close(pipefd[1]);
    char errbuf[512] = {};
    size_t total = 0;
    for (;;) {
        char tmp[128];
        ssize_t n = read(pipefd[0], tmp, sizeof tmp);
        if (n <= 0) break;
        size_t copy = (size_t)n;
        if (total < sizeof errbuf - 1) {
            size_t room = sizeof errbuf - 1 - total;
            if (copy > room) copy = room;
            memcpy(errbuf + total, tmp, copy);
            total += copy;
        }
    }
    close(pipefd[0]);
    errbuf[total] = '\0';
    int status = 0;
    REQUIRE(waitpid(pid, &status, 0) == pid);
    bool aborted = WIFSIGNALED(status) &&
                   (WTERMSIG(status) == SIGABRT || WTERMSIG(status) == SIGILL ||
                    WTERMSIG(status) == SIGTRAP || WTERMSIG(status) == SIGKILL);
    REQUIRE(aborted && strstr(errbuf, "safec23: fatal: out of memory in source manager\n") != nullptr);
}

static void oom_huge_content(void) {
    ScSourceManager sm = {};
    sc_srcmgr_init(&sm);
    (void)sc_srcmgr_add_buffer(&sm, "huge.sc", "", (size_t)UINT32_MAX);
}

static void oom_cap_overflow(void) {
    ScSourceManager sm = {};
    sc_srcmgr_init(&sm);
    sm.count = 0x7FFFFFFFU;
    sm.cap = 0x80000000U;
    (void)sc_srcmgr_add_buffer(&sm, "cap.sc", "x", 1);
}

/* Family 8: sc_span_merge vs span_merge (normal + overflow-safe cases). */
typedef struct MergeCase {
    ScSpan a, b;
    struct SpanCore expected;
    bool overflows_u32;
} MergeCase;

static const MergeCase MERGE_CASES[] = {
    /* SC_FILE_NONE handling */
    { { 0, 5, 3, 1 }, { 2, 10, 4, 7 }, { 2, 10, 4, 7 }, false },
    { { 2, 10, 4, 7 }, { 0, 5, 3, 1 }, { 2, 10, 4, 7 }, false },
    { { 0, 0, 0, 0 }, { 0, 1, 2, 3 }, { 0, 1, 2, 3 }, false },
    /* Mismatched file_id */
    { { 1, 10, 5, 2 }, { 2, 1, 20, 9 }, { 1, 10, 5, 2 }, false },
    /* Overlapping, nested, reversed, disjoint, adjacent, zero-length */
    { { 1, 10, 10, 4 }, { 1, 15, 10, 8 }, { 1, 10, 15, 4 }, false },
    { { 1, 15, 10, 8 }, { 1, 10, 10, 4 }, { 1, 10, 15, 8 }, false },
    { { 1, 10, 30, 0 }, { 1, 15, 5, 3 }, { 1, 10, 30, 0 }, false },
    { { 1, 10, 5, 0 }, { 1, 25, 5, 0 }, { 1, 10, 20, 0 }, false },
    { { 1, 10, 5, 0 }, { 1, 15, 5, 0 }, { 1, 10, 10, 0 }, false },
    { { 1, 10, 0, 5 }, { 1, 10, 0, 9 }, { 1, 10, 0, 5 }, false },
    { { 1, 10, 0, 5 }, { 1, 20, 0, 9 }, { 1, 10, 10, 5 }, false },
    { { 1, 20, 0, 5 }, { 1, 10, 0, 9 }, { 1, 10, 10, 5 }, false },
    /* Exact UINT32_MAX endpoint without overflow */
    { { 1, 100, UINT32_MAX - 100U, 1 }, { 1, 200, 10, 2 }, { 1, 100, UINT32_MAX - 100U, 1 }, false },
    /* Overflow-safe endpoint saturation (raw uint32_t addition would wrap) */
    { { 1, UINT32_MAX - 10U, 20, 3 }, { 1, UINT32_MAX - 10U, 5, 9 }, { 1, UINT32_MAX - 10U, 10, 3 }, true },
    { { 1, 10, 5, 0 }, { 1, UINT32_MAX - 4U, 100, 0 }, { 1, 10, UINT32_MAX - 10U, 0 }, true },
    { { 1, UINT32_MAX, UINT32_MAX, 2 }, { 1, UINT32_MAX, 0, 5 }, { 1, UINT32_MAX, 0, 2 }, true },
};
static constexpr size_t MERGE_COUNT = sizeof MERGE_CASES / sizeof *MERGE_CASES;

static bool same_core(struct SpanCore a, struct SpanCore b) {
    return a.file_id == b.file_id && a.offset == b.offset && a.len == b.len && a.macro_origin == b.macro_origin;
}

static size_t check_merges(void) {
    for (size_t i = 0; i < MERGE_COUNT; ++i) {
        const MergeCase *c = &MERGE_CASES[i];
        struct SpanCore ca = { c->a.file_id, c->a.offset, c->a.len, c->a.macro_origin };
        struct SpanCore cb = { c->b.file_id, c->b.offset, c->b.len, c->b.macro_origin };
        struct SpanCore got = span_merge(ca, cb);
        REQUIRE(same_core(got, c->expected));
        if (!c->overflows_u32) {
            ScSpan h = sc_span_merge(c->a, c->b);
            struct SpanCore hc = { h.file_id, h.offset, h.len, h.macro_origin };
            REQUIRE(same_core(got, hc));
        }
    }
    return MERGE_COUNT;
}

/* ==== Planted faults: confirm compare_apis detects every broken contract ==== */

static ScFileId fault_dedup_add_buffer(ScSourceManager *sm, const char *path, const char *content, size_t len) {
    for (ScFileId id = 1; id <= sm->count; ++id) {
        if (strcmp(sm->files[id].path, path) == 0) return id;
    }
    return sc_srcmgr_add_buffer(sm, path, content, len);
}

static ScFileId fault_no_dedup_load(ScSourceManager *sm, const char *path) {
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) return SC_FILE_NONE;
    if (fgetc(fp) == EOF && ferror(fp)) { fclose(fp); return SC_FILE_NONE; }
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return SC_FILE_NONE; }
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return SC_FILE_NONE; }
    rewind(fp);
    size_t len = (size_t)sz;
    char *buf = malloc(len + 1);
    REQUIRE(buf != nullptr);
    size_t nread = len > 0 ? fread(buf, 1, len, fp) : 0;
    fclose(fp);
    buf[nread] = '\0';
    ScFileId id = sc_srcmgr_add_buffer(sm, path, buf, nread);
    free(buf);
    return id;
}

static ScFileId fault_path_only_dedup(ScSourceManager *sm, const char *path) {
    for (ScFileId id = 1; id <= sm->count; ++id) {
        if (strcmp(sm->files[id].path, path) == 0) return id;
    }
    return sc_srcmgr_load_file(sm, path);
}

static ScFileId fault_cstr_content_dedup(ScSourceManager *sm, const char *path) {
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) return SC_FILE_NONE;
    if (fgetc(fp) == EOF && ferror(fp)) { fclose(fp); return SC_FILE_NONE; }
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return SC_FILE_NONE; }
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return SC_FILE_NONE; }
    rewind(fp);
    size_t len = (size_t)sz;
    char *buf = malloc(len + 1);
    REQUIRE(buf != nullptr);
    size_t nread = len > 0 ? fread(buf, 1, len, fp) : 0;
    fclose(fp);
    buf[nread] = '\0';
    for (ScFileId id = 1; id <= sm->count; ++id) {
        if (sm->files[id].len == nread && strcmp(sm->files[id].path, path) == 0 &&
            strcmp(sm->files[id].content, buf) == 0) {
            free(buf);
            return id;
        }
    }
    ScFileId id = sc_srcmgr_add_buffer(sm, path, buf, nread);
    free(buf);
    return id;
}

static ScFileId fault_dir_bumps_count(ScSourceManager *sm, const char *path) {
    ScFileId id = sc_srcmgr_load_file(sm, path);
    if (id == SC_FILE_NONE) {
        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
            return sc_srcmgr_add_buffer(sm, path, "", 0);
        }
    }
    return id;
}

static ScLineCol fault_unclamped_col(const ScSourceManager *sm, ScSpan span) {
    const ScSourceFile *f = sc_srcmgr_get(sm, span.file_id);
    if (f == nullptr || f->line_count == 0) return (ScLineCol){ 0, 0 };
    if (span.offset > f->len) return (ScLineCol){ f->line_count, 1 };
    return sc_srcmgr_line_col(sm, span);
}

static const char *fault_keep_cr(const ScSourceManager *sm, ScFileId id, uint32_t line, size_t *out_len) {
    const ScSourceFile *f = sc_srcmgr_get(sm, id);
    if (f == nullptr || line == 0 || line > f->line_count) {
        *out_len = 0;
        return "";
    }
    uint32_t start = f->line_starts[line - 1];
    uint32_t end = line < f->line_count ? f->line_starts[line] : (uint32_t)f->len;
    if (end > start && f->content[end - 1] == '\n') --end;
    *out_len = end - start;
    return f->content + start;
}

static const ScSourceFile *fault_allow_zero_id(const ScSourceManager *sm, ScFileId id) {
    if (id > sm->count) return nullptr;
    return &sm->files[id];
}

static size_t find_faults(const char *work_dir) {
    SpanApi faults[8];
    for (size_t i = 0; i < sizeof faults / sizeof *faults; ++i) faults[i] = SHIPPED;
    faults[0].add_buffer = fault_dedup_add_buffer;
    faults[1].load_file = fault_no_dedup_load;
    faults[2].load_file = fault_path_only_dedup;
    faults[3].load_file = fault_cstr_content_dedup;
    faults[4].load_file = fault_dir_bumps_count;
    faults[5].line_col = fault_unclamped_col;
    faults[6].line_slice = fault_keep_cr;
    faults[7].get = fault_allow_zero_id;
    for (size_t i = 0; i < sizeof faults / sizeof *faults; ++i) {
        size_t total = 0;
        size_t found = compare_apis(work_dir, &STAGE0, &faults[i], &total);
        if (found == 0) fprintf(stderr, "span fault %zu was not detected\n", i);
        REQUIRE(found > 0 && found < total);
    }
    return sizeof faults / sizeof *faults;
}

/* ==== Harness query and expected-answer generation (from Stage 0 / exact spec) ==== */

static void write_hex(FILE *out, const char *data, size_t len) {
    for (size_t i = 0; i < len; ++i) fprintf(out, "%02x", (unsigned)(unsigned char)data[i]);
}

static size_t emit_harness_cases(FILE *queries, FILE *answers) {
    size_t count = 0;
    ScSourceManager ref = {};
    stage0_srcmgr_init(&ref);

    for (size_t i = 0; i < SAMPLE_COUNT; ++i) {
        const Sample *s = &SAMPLES[i];
        ScFileId id = stage0_srcmgr_add_buffer(&ref, s->path, s->data, s->len);
        const ScSourceFile *f = stage0_srcmgr_get(&ref, id);
        REQUIRE(f != nullptr);

        fprintf(queries, "F %zu\n", s->len);
        if (s->len > 0) REQUIRE(fwrite(s->data, 1, s->len, queries) == s->len);

        fprintf(answers, "F %" PRIu32 " %" PRIu32, f->line_count, f->line_count);
        for (uint32_t k = 0; k < f->line_count; ++k) fprintf(answers, " %" PRIu32, f->line_starts[k]);
        fputc('\n', answers);

        size_t off_count = s->len + 4;
        fprintf(queries, "%zu\n", off_count);
        for (size_t off = 0; off <= s->len + 2; ++off) {
            fprintf(queries, "%zu ", off);
            ScLineCol lc = stage0_srcmgr_line_col(&ref, sc_span_make(id, (uint32_t)off, 0));
            fprintf(answers, "C %zu %" PRIu32 " %" PRIu32 "\n", off, lc.line, lc.col);
        }
        fprintf(queries, "%" PRIu32 "\n", UINT32_MAX);
        {
            ScLineCol lc = stage0_srcmgr_line_col(&ref, sc_span_make(id, UINT32_MAX, 0));
            fprintf(answers, "C %" PRIu32 " %" PRIu32 " %" PRIu32 "\n", UINT32_MAX, lc.line, lc.col);
        }

        size_t line_q = (size_t)f->line_count + 3;
        fprintf(queries, "%zu\n", line_q);
        for (uint32_t ln = 0; ln <= f->line_count + 1; ++ln) {
            fprintf(queries, "%" PRIu32 " ", ln);
            size_t sl_len = 0;
            const char *sl = stage0_srcmgr_line_slice(&ref, id, ln, &sl_len);
            if (ln == 0 || ln > f->line_count) {
                fprintf(answers, "R %" PRIu32 " 0 0 0 -\n", ln);
            } else {
                uint32_t start = f->line_starts[ln - 1];
                fprintf(answers, "R %" PRIu32 " 1 %" PRIu32 " %zu ", ln, start, sl_len);
                write_hex(answers, sl, sl_len);
                fputc('\n', answers);
            }
        }
        fprintf(queries, "%" PRIu32 "\n", UINT32_MAX);
        fprintf(answers, "R %" PRIu32 " 0 0 0 -\n", UINT32_MAX);
        ++count;
    }

    /* Capacity growth queries */
    static const struct { uint32_t c, cap, want; } GROW[] = {
        { 0, 8, 8 },
        { 6, 8, 8 },
        { 7, 8, 16 },
        { 15, 16, 32 },
        { 0x3FFFFFFFU, 0x40000000U, 0x80000000U },
        { 0x7FFFFFFEU, 0x80000000U, 0x80000000U },
        { 0x7FFFFFFFU, 0x80000000U, 0 },
        { UINT32_MAX, 8, 0 },
        { 0, 0, 0 },
        { 0x80000000U, 8, 0 },
    };
    for (size_t i = 0; i < sizeof GROW / sizeof *GROW; ++i) {
        fprintf(queries, "G %" PRIu32 " %" PRIu32 "\n", GROW[i].c, GROW[i].cap);
        fprintf(answers, "G %" PRIu32 " %" PRIu32 " %" PRIu32 "\n", GROW[i].c, GROW[i].cap, GROW[i].want);
        ++count;
    }

    /* Merge queries */
    for (size_t i = 0; i < MERGE_COUNT; ++i) {
        const MergeCase *c = &MERGE_CASES[i];
        fprintf(queries, "M %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 "\n",
                c->a.file_id, c->a.offset, c->a.len, c->a.macro_origin,
                c->b.file_id, c->b.offset, c->b.len, c->b.macro_origin);
        fprintf(answers, "M %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 "\n",
                c->expected.file_id, c->expected.offset, c->expected.len, c->expected.macro_origin);
        ++count;
    }

    /* span_same_source queries (including embedded NULs) */
    static const char s_nul_a[4] = { 'a', '\0', 'b', 'c' };
    static const char s_nul_b[4] = { 'a', '\0', 'b', 'd' };
    static const struct {
        const char *pa; size_t pal;
        const char *ca; size_t cal;
        const char *pb; size_t pbl;
        const char *cb; size_t cbl;
        int want;
    } SAME[] = {
        { "a.sc", 4, "", 0, "a.sc", 4, "", 0, 1 },
        { "a.sc", 4, "hi", 2, "b.sc", 4, "hi", 2, 0 },
        { "a.sc", 4, s_nul_a, 4, "a.sc", 4, s_nul_a, 4, 1 },
        { "a.sc", 4, s_nul_a, 4, "a.sc", 4, s_nul_b, 4, 0 },
        { "a.sc", 4, s_nul_a, 3, "a.sc", 4, s_nul_a, 4, 0 },
        { s_nul_a, 4, "x", 1, s_nul_b, 4, "x", 1, 0 },
    };
    for (size_t i = 0; i < sizeof SAME / sizeof *SAME; ++i) {
        fprintf(queries, "S %zu %zu %zu %zu\n", SAME[i].pal, SAME[i].cal, SAME[i].pbl, SAME[i].cbl);
        if (SAME[i].pal > 0) REQUIRE(fwrite(SAME[i].pa, 1, SAME[i].pal, queries) == SAME[i].pal);
        if (SAME[i].cal > 0) REQUIRE(fwrite(SAME[i].ca, 1, SAME[i].cal, queries) == SAME[i].cal);
        if (SAME[i].pbl > 0) REQUIRE(fwrite(SAME[i].pb, 1, SAME[i].pbl, queries) == SAME[i].pbl);
        if (SAME[i].cbl > 0) REQUIRE(fwrite(SAME[i].cb, 1, SAME[i].cbl, queries) == SAME[i].cbl);
        fprintf(answers, "S %d\n", SAME[i].want);
        ++count;
    }

    /* Empty line_starts query */
    fputs("E\n", queries);
    fputs("E 0 0\n", answers);
    ++count;

    stage0_srcmgr_destroy(&ref);
    return count;
}

SpanCounts selfhost_span_cases(const char *work_dir, FILE *queries, FILE *answers) {
    SpanCounts counts = { .families = 9, .buffers = SAMPLE_COUNT };
    REQUIRE(compare_apis(work_dir, &STAGE0, &SHIPPED, &counts.comparisons) == 0);
    check_explicit_expectations();
    expect_span_oom(oom_huge_content);
    expect_span_oom(oom_cap_overflow);
    counts.merges = check_merges();
    counts.faults = find_faults(work_dir);
    counts.queries = emit_harness_cases(queries, answers);
    return counts;
}

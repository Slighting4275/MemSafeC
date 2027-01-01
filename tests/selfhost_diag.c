/* See selfhost_diag.h. */

#define _GNU_SOURCE

#include "selfhost_diag.h"
#include "common/diag.h"
#include "common/diag_codes.h"
#include "common/span.h"
#include "diag_sc.h"
#include "test_process.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define sc_diag_init stage0_diag_init
#define sc_diag_emit stage0_diag_emit
#define sc_report_error stage0_report_error
#define sc_diag_error stage0_diag_error
#define sc_diag_warning stage0_diag_warning
#define sc_diag_suggest_edit stage0_diag_suggest_edit
#define sc_diag_has_errors stage0_diag_has_errors
#define sc_diag_recursion_limit stage0_diag_recursion_limit
#define sc_recursion_enter stage0_recursion_enter
#include "common/diag.c"
#undef sc_diag_init
#undef sc_diag_emit
#undef sc_report_error
#undef sc_diag_error
#undef sc_diag_warning
#undef sc_diag_suggest_edit
#undef sc_diag_has_errors
#undef sc_diag_recursion_limit
#undef sc_recursion_enter

typedef struct DiagApi {
    void (*init)(ScDiagEngine *diag, const ScSourceManager *srcmgr, FILE *out);
    void (*emit)(ScDiagEngine *diag, ScDiagSeverity severity, const char *code,
                 ScSpan primary_span, const char *message, const ScDiagLabel *labels,
                 size_t label_count, const char *note, const char *help);
    void (*error)(ScDiagEngine *diag, const char *code, ScSpan span, const char *message);
    void (*warning)(ScDiagEngine *diag, const char *code, ScSpan span, const char *message);
    void (*report_error)(FILE *out, const char *code, const char *format, ...);
    void (*suggest_edit)(ScDiagEngine *diag, ScSpan span, const char *title, const char *replacement);
    void (*recursion_limit)(ScDiagEngine *diag, ScSpan span);
    bool (*recursion_enter)(ScDiagEngine *diag, ScSpan span);
    bool (*has_errors)(const ScDiagEngine *diag);
} DiagApi;

static const DiagApi STAGE0 = {
    stage0_diag_init,
    stage0_diag_emit,
    stage0_diag_error,
    stage0_diag_warning,
    stage0_report_error,
    stage0_diag_suggest_edit,
    stage0_diag_recursion_limit,
    stage0_recursion_enter,
    stage0_diag_has_errors,
};

static const DiagApi SHIPPED = {
    sc_diag_init,
    sc_diag_emit,
    sc_diag_error,
    sc_diag_warning,
    sc_report_error,
    sc_diag_suggest_edit,
    sc_diag_recursion_limit,
    sc_recursion_enter,
    sc_diag_has_errors,
};

typedef struct EditRecord {
    size_t count;
    ScSpan last_span;
    const char *last_title;
    const char *last_replacement;
} EditRecord;

static void record_edit(void *ctx, ScSpan span, const char *title, const char *replacement) {
    EditRecord *rec = (EditRecord *)ctx;
    rec->count++;
    rec->last_span = span;
    rec->last_title = title;
    rec->last_replacement = replacement;
}

static bool same_bytes(const char *a, size_t la, const char *b, size_t lb) {
    if (la != lb) return false;
    return la == 0 || memcmp(a, b, la) == 0;
}

static bool same_engine_state(const ScDiagEngine *a, const ScDiagEngine *b) {
    return a->error_count == b->error_count &&
           a->warning_count == b->warning_count &&
           a->warnings_as_errors == b->warnings_as_errors &&
           a->has_safety_error == b->has_safety_error &&
           a->recursion_limit == b->recursion_limit &&
           a->recursion_depth == b->recursion_depth &&
           a->recursion_limit_exceeded == b->recursion_limit_exceeded;
}

typedef struct MemStream {
    FILE *fp;
    char *data;
    size_t size;
} MemStream;

static void mem_open(MemStream *m) {
    *m = (MemStream){};
    m->fp = open_memstream(&m->data, &m->size);
    REQUIRE(m->fp != nullptr);
}

static void mem_close(MemStream *m) {
    REQUIRE(fclose(m->fp) == 0);
    m->fp = nullptr;
}

static void mem_free(MemStream *m) {
    free(m->data);
    m->data = nullptr;
    m->size = 0;
}

/* Compares two DiagApi implementations byte-for-byte across all 11 edge-case
 * families and returns the count of mismatches detected. */
static size_t compare_apis(const DiagApi *a, const DiagApi *b, size_t *total) {
    size_t failed = 0;

    ScSourceManager sm = {};
    sc_srcmgr_init(&sm);

    const char *basic_src =
        "int main(void) {\n"
        "\t  int x = 1;\n"
        "\t\tx = x + 2;\n"
        "    return x;\n"
        "}\n";
    ScFileId fid_basic = sc_srcmgr_add_buffer(&sm, "basic.sc", basic_src, strlen(basic_src));

    const char *empty_src = "";
    ScFileId fid_empty = sc_srcmgr_add_buffer(&sm, "empty.sc", empty_src, 0);

    const char *trail_nl_src = "alpha\n";
    ScFileId fid_trail = sc_srcmgr_add_buffer(&sm, "trail.sc", trail_nl_src, strlen(trail_nl_src));

    const char *no_trail_src = "alpha";
    ScFileId fid_notrail = sc_srcmgr_add_buffer(&sm, "notrail.sc", no_trail_src, strlen(no_trail_src));

    /* UTF-8 multi-byte characters and tabs. */
    const char *utf8_src = "\tconst char *s = \"\xc3\xa9\xe2\x9c\x93\xf0\x9f\x94\xa5\";\n";
    ScFileId fid_utf8 = sc_srcmgr_add_buffer(&sm, "utf8.sc", utf8_src, strlen(utf8_src));

    /* Embedded NUL bytes on a source line. */
    static const char nul_src[] = { '\t', 'a', '\0', 'b', '\0', 'c', 'd', '\n' };
    ScFileId fid_nul = sc_srcmgr_add_buffer(&sm, "nul.sc", nul_src, sizeof nul_src);

    /* Long line (> 256 bytes) to exercise chunked diag_fill_indent in diag_host.c. */
    char long_line[600];
    for (size_t i = 0; i < 580; ++i) {
        long_line[i] = (i % 17 == 0) ? '\t' : 'a';
    }
    memcpy(long_line + 580, "target_end\n", 11);
    ScFileId fid_long = sc_srcmgr_add_buffer(&sm, "long.sc", long_line, 591);

    /* ---- Family 1: Null ScSourceManager, SC_FILE_NONE, out-of-range file_id, lc.line == 0 ---- */
    {
        MemStream ma, mb;
        mem_open(&ma);
        mem_open(&mb);
        ScDiagEngine da = {}, db = {};
        a->init(&da, nullptr, ma.fp);
        b->init(&db, nullptr, mb.fp);
        a->emit(&da, SC_DIAG_ERROR, "SC0212", sc_span_make(fid_basic, 0, 3), "null srcmgr", nullptr, 0, nullptr, nullptr);
        b->emit(&db, SC_DIAG_ERROR, "SC0212", sc_span_make(fid_basic, 0, 3), "null srcmgr", nullptr, 0, nullptr, nullptr);
        a->emit(&da, SC_DIAG_ERROR, "SC0212", sc_span_make(SC_FILE_NONE, 0, 3), "file none", nullptr, 0, nullptr, nullptr);
        b->emit(&db, SC_DIAG_ERROR, "SC0212", sc_span_make(SC_FILE_NONE, 0, 3), "file none", nullptr, 0, nullptr, nullptr);
        mem_close(&ma);
        mem_close(&mb);
        failed += !same_engine_state(&da, &db) || !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);

        /* Out-of-range file_id and synthetic lc.line == 0. */
        mem_open(&ma);
        mem_open(&mb);
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);
        a->emit(&da, SC_DIAG_ERROR, "SC0212", sc_span_make(sm.count + 5, 0, 2), "bad fid", nullptr, 0, "n", "h");
        b->emit(&db, SC_DIAG_ERROR, "SC0212", sc_span_make(sm.count + 5, 0, 2), "bad fid", nullptr, 0, "n", "h");
        a->emit(&da, SC_DIAG_ERROR, "SC0212", sc_span_make(UINT32_MAX, 0, 2), "max fid", nullptr, 0, nullptr, nullptr);
        b->emit(&db, SC_DIAG_ERROR, "SC0212", sc_span_make(UINT32_MAX, 0, 2), "max fid", nullptr, 0, nullptr, nullptr);

        uint32_t saved_lines = sm.files[fid_empty].line_count;
        sm.files[fid_empty].line_count = 0;
        a->emit(&da, SC_DIAG_ERROR, "SC0212", sc_span_make(fid_empty, 0, 1), "line zero", nullptr, 0, "nz", "hz");
        b->emit(&db, SC_DIAG_ERROR, "SC0212", sc_span_make(fid_empty, 0, 1), "line zero", nullptr, 0, "nz", "hz");
        sm.files[fid_empty].line_count = saved_lines;

        mem_close(&ma);
        mem_close(&mb);
        failed += !same_engine_state(&da, &db) || !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);
    }

    /* ---- Family 2: init(..., nullptr) defaults to stderr vs explicit out = nullptr ---- */
    {
        ScDiagEngine da = {}, db = {};
        a->init(&da, &sm, nullptr);
        b->init(&db, &sm, nullptr);
        failed += !(da.out == stderr && db.out == stderr &&
                    da.recursion_limit == SC_DEFAULT_RECURSION_LIMIT &&
                    db.recursion_limit == SC_DEFAULT_RECURSION_LIMIT &&
                    da.recursion_depth == 0 && db.recursion_depth == 0 &&
                    !da.recursion_limit_exceeded && !db.recursion_limit_exceeded &&
                    !a->has_errors(&da) && !b->has_errors(&db));
        ++*total;

        da.out = nullptr;
        db.out = nullptr;
        a->error(&da, "SC0401", sc_span_make(fid_basic, 0, 3), "silent safety err");
        b->error(&db, "SC0401", sc_span_make(fid_basic, 0, 3), "silent safety err");
        a->warning(&da, "SC0106", sc_span_make(fid_basic, 0, 3), "silent warn");
        b->warning(&db, "SC0106", sc_span_make(fid_basic, 0, 3), "silent warn");
        failed += !(same_engine_state(&da, &db) && da.error_count == 1 && da.warning_count == 1 &&
                    da.has_safety_error && a->has_errors(&da) && b->has_errors(&db));
        ++*total;
    }

    /* ---- Family 3: Zero-length spans, EOF/empty/trailing-nl, col0 >= line_len, col0 == 0 max ---- */
    {
        MemStream ma, mb;
        mem_open(&ma);
        mem_open(&mb);
        ScDiagEngine da = {}, db = {};
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);

        const ScSpan spans[] = {
            sc_span_make(fid_basic, 0, 0),                    /* zero-len -> 1 caret */
            sc_span_make(fid_empty, 0, 0),                    /* empty file, len 0 */
            sc_span_make(fid_empty, 0, 4),                    /* empty file, col0==line_len==0, len 4 */
            sc_span_make(fid_trail, 6, 0),                    /* trailing newline EOF line 2 col 1 */
            sc_span_make(fid_trail, 6, 3),                    /* trailing newline EOF line 2 col 1 len 3 */
            sc_span_make(fid_notrail, 5, 0),                  /* EOF col0 == line_len == 5 */
            sc_span_make(fid_notrail, 5, 4),                  /* col0 >= line_len preserves span.len */
            sc_span_make(fid_notrail, 100, 2),                /* clamped EOF offset -> col0 == line_len */
            sc_span_make(fid_notrail, 0, UINT32_MAX),         /* col0 == 0, no wrap in diag.c */
        };
        for (size_t i = 0; i < sizeof spans / sizeof *spans; ++i) {
            a->error(&da, "SC0110", spans[i], "span edge");
            b->error(&db, "SC0110", spans[i], "span edge");
        }
        mem_close(&ma);
        mem_close(&mb);
        failed += !same_engine_state(&da, &db) || !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);
    }

    /* ---- Family 4: Multi-line spans clamped to starting line (line_len - col0, min 1) ---- */
    {
        MemStream ma, mb;
        mem_open(&ma);
        mem_open(&mb);
        ScDiagEngine da = {}, db = {};
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);

        /* Line 1 is "int main(void) {" (len 16). Start at col 5 (col0=4), span across lines. */
        a->error(&da, "SC0110", sc_span_make(fid_basic, 4, 50), "multi-line span");
        b->error(&db, "SC0110", sc_span_make(fid_basic, 4, 50), "multi-line span");
        /* Start at last char of line 1 (col 16, col0=15, rem=1), span across newline. */
        a->error(&da, "SC0110", sc_span_make(fid_basic, 15, 20), "last-char multi-line");
        b->error(&db, "SC0110", sc_span_make(fid_basic, 15, 20), "last-char multi-line");
        /* Start exactly on newline of line 1 (col 17, col0=16 == line_len), span len 5. */
        a->error(&da, "SC0110", sc_span_make(fid_basic, 16, 5), "at-newline span");
        b->error(&db, "SC0110", sc_span_make(fid_basic, 16, 5), "at-newline span");

        mem_close(&ma);
        mem_close(&mb);
        failed += !same_engine_state(&da, &db) || !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);
    }

    /* ---- Family 5: Tabs, UTF-8 multi-byte chars, embedded NUL bytes, and >256 byte line ---- */
    {
        MemStream ma, mb;
        mem_open(&ma);
        mem_open(&mb);
        ScDiagEngine da = {}, db = {};
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);

        /* Line 2 of basic.sc: "\t  int x = 1;" */
        const char *l2 = strstr(basic_src, "int x");
        a->error(&da, "SC0212", sc_span_make(fid_basic, (uint32_t)(l2 - basic_src), 5), "tab line 2");
        b->error(&db, "SC0212", sc_span_make(fid_basic, (uint32_t)(l2 - basic_src), 5), "tab line 2");
        /* Line 3 of basic.sc: "\t\tx = x + 2;" */
        const char *l3 = strstr(basic_src, "x = x");
        a->error(&da, "SC0212", sc_span_make(fid_basic, (uint32_t)(l3 - basic_src), 9), "double tab");
        b->error(&db, "SC0212", sc_span_make(fid_basic, (uint32_t)(l3 - basic_src), 9), "double tab");
        /* UTF-8: point after the multi-byte emoji sequence (at closing quote). */
        const char *semi = strchr(utf8_src, ';');
        a->error(&da, "SC0103", sc_span_make(fid_utf8, (uint32_t)(semi - utf8_src), 1), "utf8 gutter");
        b->error(&db, "SC0103", sc_span_make(fid_utf8, (uint32_t)(semi - utf8_src), 1), "utf8 gutter");
        /* Embedded NUL: point at 'c' (offset 5, len 2 -> "cd"). */
        a->error(&da, "SC0104", sc_span_make(fid_nul, 5, 2), "embedded nul");
        b->error(&db, "SC0104", sc_span_make(fid_nul, 5, 2), "embedded nul");
        /* Long line (>256 bytes with interleaved tabs): point at "target_end" (offset 580, len 10). */
        a->error(&da, "SC0212", sc_span_make(fid_long, 580, 10), "long tabbed line");
        b->error(&db, "SC0212", sc_span_make(fid_long, 580, 10), "long tabbed line");

        mem_close(&ma);
        mem_close(&mb);
        failed += !same_engine_state(&da, &db) || !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);
    }

    /* ---- Family 6: warnings_as_errors promotion, NOTE/HELP invariance, out-of-range severity ---- */
    {
        MemStream ma, mb;
        mem_open(&ma);
        mem_open(&mb);
        ScDiagEngine da = {}, db = {};
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);

        /* Normal warning with a memory-safety code: MUST NOT set has_safety_error or pull row->help. */
        a->warning(&da, "SC0401", sc_span_make(fid_basic, 0, 3), "unpromoted warning");
        b->warning(&db, "SC0401", sc_span_make(fid_basic, 0, 3), "unpromoted warning");
        failed += !(same_engine_state(&da, &db) && da.warning_count == 1 && da.error_count == 0 && !da.has_safety_error);
        ++*total;

        /* NOTE and HELP keep counts unchanged. */
        a->emit(&da, SC_DIAG_NOTE, "SC0401", sc_span_make(fid_basic, 0, 3), "a note", nullptr, 0, nullptr, nullptr);
        b->emit(&db, SC_DIAG_NOTE, "SC0401", sc_span_make(fid_basic, 0, 3), "a note", nullptr, 0, nullptr, nullptr);
        a->emit(&da, SC_DIAG_HELP, "SC0401", sc_span_make(fid_basic, 0, 3), "a help", nullptr, 0, nullptr, nullptr);
        b->emit(&db, SC_DIAG_HELP, "SC0401", sc_span_make(fid_basic, 0, 3), "a help", nullptr, 0, nullptr, nullptr);
        failed += !(same_engine_state(&da, &db) && da.warning_count == 1 && da.error_count == 0 && !da.has_safety_error);
        ++*total;

        /* Out-of-range ScDiagSeverity values -> prints "error", does NOT increment counts or latch safety. */
        const ScDiagSeverity bad_sevs[] = { (ScDiagSeverity)4, (ScDiagSeverity)99, (ScDiagSeverity)255 };
        for (size_t i = 0; i < sizeof bad_sevs / sizeof *bad_sevs; ++i) {
            a->emit(&da, bad_sevs[i], "SC0401", sc_span_make(fid_basic, 0, 3), "oob sev", nullptr, 0, nullptr, nullptr);
            b->emit(&db, bad_sevs[i], "SC0401", sc_span_make(fid_basic, 0, 3), "oob sev", nullptr, 0, nullptr, nullptr);
        }
        failed += !(same_engine_state(&da, &db) && da.warning_count == 1 && da.error_count == 0 && !da.has_safety_error);
        ++*total;

        /* Enable warnings_as_errors -> promotes warning to error, latches safety, pulls row->help. */
        da.warnings_as_errors = true;
        db.warnings_as_errors = true;
        a->warning(&da, "SC0401", sc_span_make(fid_basic, 0, 3), "promoted warning");
        b->warning(&db, "SC0401", sc_span_make(fid_basic, 0, 3), "promoted warning");
        failed += !(same_engine_state(&da, &db) && da.warning_count == 1 && da.error_count == 1 && da.has_safety_error);
        ++*total;

        mem_close(&ma);
        mem_close(&mb);
        failed += !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);
    }

    /* ---- Family 7: Null/empty code/note/help, row->help fallback on ERROR only, unknown codes, sticky safety ---- */
    {
        MemStream ma, mb;
        mem_open(&ma);
        mem_open(&mb);
        ScDiagEngine da = {}, db = {};
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);

        /* Null and empty code/note/help combinations. */
        a->emit(&da, SC_DIAG_ERROR, nullptr, sc_span_make(SC_FILE_NONE, 0, 0), "null code", nullptr, 0, nullptr, nullptr);
        b->emit(&db, SC_DIAG_ERROR, nullptr, sc_span_make(SC_FILE_NONE, 0, 0), "null code", nullptr, 0, nullptr, nullptr);
        a->emit(&da, SC_DIAG_ERROR, "", sc_span_make(SC_FILE_NONE, 0, 0), "empty code", nullptr, 0, "", "");
        b->emit(&db, SC_DIAG_ERROR, "", sc_span_make(SC_FILE_NONE, 0, 0), "empty code", nullptr, 0, "", "");
        /* Unknown code -> no safety latch, no fallback help. */
        a->emit(&da, SC_DIAG_ERROR, "SC9999", sc_span_make(SC_FILE_NONE, 0, 0), "unknown code", nullptr, 0, "n1", nullptr);
        b->emit(&db, SC_DIAG_ERROR, "SC9999", sc_span_make(SC_FILE_NONE, 0, 0), "unknown code", nullptr, 0, "n1", nullptr);
        /* Known code without help or safety (SC0212). */
        a->emit(&da, SC_DIAG_ERROR, "SC0212", sc_span_make(SC_FILE_NONE, 0, 0), "non-safety", nullptr, 0, nullptr, nullptr);
        b->emit(&db, SC_DIAG_ERROR, "SC0212", sc_span_make(SC_FILE_NONE, 0, 0), "non-safety", nullptr, 0, nullptr, nullptr);
        /* Known code with help but NOT memory_safety (SC0901). */
        a->emit(&da, SC_DIAG_ERROR, "SC0901", sc_span_make(SC_FILE_NONE, 0, 0), "pkg err default help", nullptr, 0, nullptr, "");
        b->emit(&db, SC_DIAG_ERROR, "SC0901", sc_span_make(SC_FILE_NONE, 0, 0), "pkg err default help", nullptr, 0, nullptr, "");
        failed += !(same_engine_state(&da, &db) && !da.has_safety_error);
        ++*total;

        /* Known memory-safety code with explicit help (explicit overrides row->help), latches safety. */
        a->emit(&da, SC_DIAG_ERROR, "SC0401", sc_span_make(SC_FILE_NONE, 0, 0), "custom help", nullptr, 0, "note", "custom");
        b->emit(&db, SC_DIAG_ERROR, "SC0401", sc_span_make(SC_FILE_NONE, 0, 0), "custom help", nullptr, 0, "note", "custom");
        /* Known memory-safety code with empty help (falls back to row->help). */
        a->emit(&da, SC_DIAG_ERROR, "SC0501", sc_span_make(SC_FILE_NONE, 0, 0), "fallback help", nullptr, 0, nullptr, "");
        b->emit(&db, SC_DIAG_ERROR, "SC0501", sc_span_make(SC_FILE_NONE, 0, 0), "fallback help", nullptr, 0, nullptr, "");
        /* Subsequent non-safety error keeps has_safety_error latched true. */
        a->emit(&da, SC_DIAG_ERROR, "SC0212", sc_span_make(SC_FILE_NONE, 0, 0), "after safety", nullptr, 0, nullptr, nullptr);
        b->emit(&db, SC_DIAG_ERROR, "SC0212", sc_span_make(SC_FILE_NONE, 0, 0), "after safety", nullptr, 0, nullptr, nullptr);
        failed += !(same_engine_state(&da, &db) && da.has_safety_error && da.error_count == 8);
        ++*total;

        mem_close(&ma);
        mem_close(&mb);
        failed += !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);
    }

    /* ---- Family 8: Labels array (0/nullptr, mixed primary/secondary, null/empty/text msgs, invalid fid) ---- */
    {
        MemStream ma, mb;
        mem_open(&ma);
        mem_open(&mb);
        ScDiagEngine da = {}, db = {};
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);

        a->emit(&da, SC_DIAG_ERROR, "SC0401", sc_span_make(fid_basic, 0, 3), "zero labels", nullptr, 0, nullptr, nullptr);
        b->emit(&db, SC_DIAG_ERROR, "SC0401", sc_span_make(fid_basic, 0, 3), "zero labels", nullptr, 0, nullptr, nullptr);

        const ScDiagLabel labels[] = {
            { .span = sc_span_make(fid_basic, 4, 4), .message = "primary label", .is_primary = true },
            { .span = sc_span_make(fid_basic, 20, 5), .message = "secondary label", .is_primary = false },
            { .span = sc_span_make(fid_basic, 33, 1), .message = nullptr, .is_primary = true },
            { .span = sc_span_make(fid_basic, 35, 2), .message = "", .is_primary = false },
            { .span = sc_span_make(SC_FILE_NONE, 0, 1), .message = "skipped none", .is_primary = true },
            { .span = sc_span_make(999, 0, 1), .message = "skipped invalid", .is_primary = false },
        };
        a->emit(&da, SC_DIAG_ERROR, "SC0401", sc_span_make(fid_basic, 0, 3), "many labels",
                labels, sizeof labels / sizeof *labels, "note here", "help here");
        b->emit(&db, SC_DIAG_ERROR, "SC0401", sc_span_make(fid_basic, 0, 3), "many labels",
                labels, sizeof labels / sizeof *labels, "note here", "help here");

        mem_close(&ma);
        mem_close(&mb);
        failed += !same_engine_state(&da, &db) || !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);
    }

    /* ---- Family 9: sc_diag_suggest_edit callback interception ---- */
    {
        ScDiagEngine da = {}, db = {};
        a->init(&da, &sm, nullptr);
        b->init(&db, &sm, nullptr);
        EditRecord ra = {}, rb = {};

        /* No callback set -> does nothing. */
        a->suggest_edit(&da, sc_span_make(fid_basic, 0, 3), "t0", "r0");
        b->suggest_edit(&db, sc_span_make(fid_basic, 0, 3), "t0", "r0");

        da.offer_edit = record_edit;
        da.edit_context = &ra;
        db.offer_edit = record_edit;
        db.edit_context = &rb;

        /* SC_FILE_NONE -> must NOT fire. */
        a->suggest_edit(&da, sc_span_make(SC_FILE_NONE, 0, 3), "t1", "r1");
        b->suggest_edit(&db, sc_span_make(SC_FILE_NONE, 0, 3), "t1", "r1");
        /* macro_origin != 0 -> must NOT fire. */
        ScSpan macro_span = { .file_id = fid_basic, .offset = 4, .len = 2, .macro_origin = 7 };
        a->suggest_edit(&da, macro_span, "t2", "r2");
        b->suggest_edit(&db, macro_span, "t2", "r2");
        failed += !(ra.count == 0 && rb.count == 0);
        ++*total;

        /* Valid file_id and macro_origin == 0 -> MUST fire with exact args. */
        ScSpan good_span = sc_span_make(fid_basic, 4, 5);
        a->suggest_edit(&da, good_span, "fix it", "replacement");
        b->suggest_edit(&db, good_span, "fix it", "replacement");
        failed += !(ra.count == 1 && rb.count == 1 &&
                    ra.last_span.file_id == rb.last_span.file_id &&
                    ra.last_span.offset == rb.last_span.offset &&
                    ra.last_span.len == rb.last_span.len &&
                    ra.last_span.macro_origin == rb.last_span.macro_origin &&
                    strcmp(ra.last_title, "fix it") == 0 &&
                    strcmp(rb.last_title, "fix it") == 0 &&
                    strcmp(ra.last_replacement, "replacement") == 0 &&
                    strcmp(rb.last_replacement, "replacement") == 0);
        ++*total;
    }

    /* ---- Family 10: sc_recursion_enter / sc_recursion_leave / sc_diag_recursion_limit + stack floor ---- */
    {
        MemStream ma, mb;
        mem_open(&ma);
        mem_open(&mb);
        ScDiagEngine da = {}, db = {};
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);
        failed += !(da.recursion_limit == 128 && db.recursion_limit == 128 &&
                    da.recursion_depth == 0 && db.recursion_depth == 0 &&
                    !da.recursion_limit_exceeded && !db.recursion_limit_exceeded);
        ++*total;

        da.recursion_limit = 3;
        db.recursion_limit = 3;
        ScSpan sp = sc_span_make(fid_basic, 0, 3);
        for (int i = 0; i < 3; ++i) {
            bool ea = a->recursion_enter(&da, sp);
            bool eb = b->recursion_enter(&db, sp);
            failed += !(ea && eb && same_engine_state(&da, &db));
            ++*total;
        }
        /* Leave once, re-enter once (depth 3 -> 2 -> 3). */
        sc_recursion_leave(&da);
        sc_recursion_leave(&db);
        failed += !(da.recursion_depth == 2 && db.recursion_depth == 2);
        failed += !(a->recursion_enter(&da, sp) && b->recursion_enter(&db, sp));
        ++*total;

        /* 4th enter at depth == limit -> emits SC0011, latches recursion_limit_exceeded, returns false. */
        bool over_a = a->recursion_enter(&da, sp);
        bool over_b = b->recursion_enter(&db, sp);
        failed += !(!over_a && !over_b && da.recursion_limit_exceeded && db.recursion_limit_exceeded &&
                    same_engine_state(&da, &db) && da.error_count == 1);
        ++*total;

        /* Subsequent enters and diagnostics are completely suppressed. */
        bool after_a = a->recursion_enter(&da, sp);
        bool after_b = b->recursion_enter(&db, sp);
        a->emit(&da, SC_DIAG_ERROR, "SC0401", sp, "emit suppressed", nullptr, 0, "n", "h");
        b->emit(&db, SC_DIAG_ERROR, "SC0401", sp, "emit suppressed", nullptr, 0, "n", "h");
        a->error(&da, "SC0401", sp, "must be suppressed");
        b->error(&db, "SC0401", sp, "must be suppressed");
        a->warning(&da, "SC0106", sp, "also suppressed");
        b->warning(&db, "SC0106", sp, "also suppressed");
        failed += !(!after_a && !after_b && same_engine_state(&da, &db) &&
                    da.error_count == 1 && da.warning_count == 0 && !da.has_safety_error);
        ++*total;

        mem_close(&ma);
        mem_close(&mb);
        failed += !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);

        /* Direct sc_diag_recursion_limit call with limit 0 and 256. */
        mem_open(&ma);
        mem_open(&mb);
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);
        da.recursion_limit = 256;
        db.recursion_limit = 256;
        a->recursion_limit(&da, sp);
        b->recursion_limit(&db, sp);
        mem_close(&ma);
        mem_close(&mb);
        failed += !same_engine_state(&da, &db) || !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);

#ifdef __linux__
        /* Constrained stack-floor path: force stack floor above current frame address. */
        mem_open(&ma);
        mem_open(&mb);
        a->init(&da, &sm, ma.fp);
        b->init(&db, &sm, mb.fp);
        da.recursion_stack_floor = UINTPTR_MAX;
        db.recursion_stack_floor = UINTPTR_MAX;
        bool sfa = a->recursion_enter(&da, sp);
        bool sfb = b->recursion_enter(&db, sp);
        failed += !(!sfa && !sfb && da.recursion_limit_exceeded && db.recursion_limit_exceeded &&
                    da.recursion_depth == 0 && db.recursion_depth == 0 && same_engine_state(&da, &db));
        ++*total;
        /* Suppressed after stack-floor latch too. */
        a->error(&da, "SC0212", sp, "suppressed after stack floor");
        b->error(&db, "SC0212", sp, "suppressed after stack floor");
        mem_close(&ma);
        mem_close(&mb);
        failed += !same_engine_state(&da, &db) || !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);
#endif
    }

    /* ---- Family 11: sc_report_error variadic formatting (with/without .help and unknown code) ---- */
    {
        MemStream ma, mb;
        mem_open(&ma);
        mem_open(&mb);
        /* Code with .help (SC0901). */
        a->report_error(ma.fp, "SC0901", "cannot write %s (%d bytes)", "safec23.toml", 42);
        b->report_error(mb.fp, "SC0901", "cannot write %s (%d bytes)", "safec23.toml", 42);
        /* Code without .help (SC0005). */
        a->report_error(ma.fp, "SC0005", "cannot open '%s' (err %u)", "missing.sc", 2U);
        b->report_error(mb.fp, "SC0005", "cannot open '%s' (err %u)", "missing.sc", 2U);
        /* Unknown code. */
        a->report_error(ma.fp, "SC9999", "plain message 100%% ok");
        b->report_error(mb.fp, "SC9999", "plain message 100%% ok");
        mem_close(&ma);
        mem_close(&mb);
        failed += !same_bytes(ma.data, ma.size, mb.data, mb.size);
        ++*total;
        mem_free(&ma);
        mem_free(&mb);
    }

    sc_srcmgr_destroy(&sm);
    return failed;
}

/* Explicit verification of shipped overflow-safe caret clamping (where Stage 0
 * diag.c:85 wraps col0 + UINT32_MAX) and direct diag.sc entry points. */
static void check_shipped_overflow_and_direct(void) {
    ScSourceManager sm = {};
    sc_srcmgr_init(&sm);
    const char *src = "0123456789\n";
    ScFileId fid = sc_srcmgr_add_buffer(&sm, "wrap.sc", src, strlen(src));

    /* col0 = 2, line_len = 10, span.len = UINT32_MAX -> MUST clamp to 8 carets (no wrap). */
    MemStream m;
    mem_open(&m);
    ScDiagEngine diag = {};
    sc_diag_init(&diag, &sm, m.fp);
    sc_diag_error(&diag, "SC0110", sc_span_make(fid, 2, UINT32_MAX), "overflow-safe caret");
    mem_close(&m);
    const char *expected =
        "error[SC0110]: overflow-safe caret\n"
        "  --> wrap.sc:1:3\n"
        "   |\n"
        "  1 | 0123456789\n"
        "   |   ^^^^^^^^\n";
    REQUIRE(same_bytes(m.data, m.size, expected, strlen(expected)));
    mem_free(&m);

    /* Direct diag_plan_caret checks for UINT32_MAX wrap hazard and col0 >= line_len. */
    struct DiagCaretPlan p1 = diag_plan_caret(3, 10, UINT32_MAX, true);
    REQUIRE(p1.col0 == 2 && p1.indent_len == 2 && p1.caret_len == 8 && p1.caret_char == '^');
    struct DiagCaretPlan p2 = diag_plan_caret(10, 10, UINT32_MAX, false);
    REQUIRE(p2.col0 == 9 && p2.indent_len == 9 && p2.caret_len == 1 && p2.caret_char == '-');
    struct DiagCaretPlan p3 = diag_plan_caret(11, 10, 4, true);
    REQUIRE(p3.col0 == 10 && p3.indent_len == 10 && p3.caret_len == 4 && p3.caret_char == '^');
    struct DiagCaretPlan p4 = diag_plan_caret(0, 5, 0, false);
    REQUIRE(p4.col0 == 0 && p4.indent_len == 0 && p4.caret_len == 1 && p4.caret_char == '-');

    /* Direct diag_severity_name NUL-termination checks. */
    static const char *const names[4] = { "error", "warning", "note", "help" };
    for (uint8_t s = 0; s < 4; ++s) {
        sc_slice_c_uint8_t n = diag_severity_name(s);
        REQUIRE(n.len == strlen(names[s]) + 1 && n.ptr[n.len - 1] == '\0' && strcmp((const char *)n.ptr, names[s]) == 0);
    }
    sc_slice_c_uint8_t bad = diag_severity_name(200);
    REQUIRE(bad.len == 6 && bad.ptr[5] == '\0' && strcmp((const char *)bad.ptr, "error") == 0);

    sc_srcmgr_destroy(&sm);
}

/* ==== Planted faults: confirm compare_apis detects every broken contract ==== */

static void fault_init_no_stderr(ScDiagEngine *diag, const ScSourceManager *srcmgr, FILE *out) {
    sc_diag_init(diag, srcmgr, out);
    if (out == nullptr) diag->out = nullptr;
}

static void fault_emit_no_suppress(ScDiagEngine *diag, ScDiagSeverity sev, const char *code,
                                   ScSpan sp, const char *msg, const ScDiagLabel *labels,
                                   size_t label_count, const char *note, const char *help) {
    bool saved = diag->recursion_limit_exceeded;
    diag->recursion_limit_exceeded = false;
    sc_diag_emit(diag, sev, code, sp, msg, labels, label_count, note, help);
    diag->recursion_limit_exceeded = saved;
}

static void fault_emit_no_wae(ScDiagEngine *diag, ScDiagSeverity sev, const char *code,
                              ScSpan sp, const char *msg, const ScDiagLabel *labels,
                              size_t label_count, const char *note, const char *help) {
    bool saved = diag->warnings_as_errors;
    diag->warnings_as_errors = false;
    sc_diag_emit(diag, sev, code, sp, msg, labels, label_count, note, help);
    diag->warnings_as_errors = saved;
}

static void fault_emit_no_safety_latch(ScDiagEngine *diag, ScDiagSeverity sev, const char *code,
                                       ScSpan sp, const char *msg, const ScDiagLabel *labels,
                                       size_t label_count, const char *note, const char *help) {
    bool before = diag->has_safety_error;
    sc_diag_emit(diag, sev, code, sp, msg, labels, label_count, note, help);
    diag->has_safety_error = before;
}

static void fault_emit_no_fallback_help(ScDiagEngine *diag, ScDiagSeverity sev, const char *code,
                                        ScSpan sp, const char *msg, const ScDiagLabel *labels,
                                        size_t label_count, const char *note, const char *help) {
    const char *override_help = (help == nullptr || help[0] == '\0') ? "wrong-help" : help;
    sc_diag_emit(diag, sev, code, sp, msg, labels, label_count, note, override_help);
}

static void fault_emit_oob_sev_counts(ScDiagEngine *diag, ScDiagSeverity sev, const char *code,
                                      ScSpan sp, const char *msg, const ScDiagLabel *labels,
                                      size_t label_count, const char *note, const char *help) {
    if ((uint8_t)sev > (uint8_t)SC_DIAG_HELP) sev = SC_DIAG_ERROR;
    sc_diag_emit(diag, sev, code, sp, msg, labels, label_count, note, help);
}

static void fault_warning_no_wae(ScDiagEngine *diag, const char *code, ScSpan sp, const char *msg) {
    fault_emit_no_wae(diag, SC_DIAG_WARNING, code, sp, msg, nullptr, 0, nullptr, nullptr);
}

static void fault_suggest_ignores_macro(ScDiagEngine *diag, ScSpan span, const char *title, const char *replacement) {
    if (diag->offer_edit != nullptr && span.file_id != SC_FILE_NONE) {
        diag->offer_edit(diag->edit_context, span, title, replacement);
    }
}

static bool fault_recursion_no_limit(ScDiagEngine *diag, ScSpan span) {
    (void)span;
    ++diag->recursion_depth;
    return true;
}

static bool fault_has_errors_inverted(const ScDiagEngine *diag) {
    return !sc_diag_has_errors(diag);
}

static void fault_report_no_help(FILE *out, const char *code, const char *format, ...) {
    va_list args;
    va_start(args, format);
    fprintf(out, "error[%s]: ", code);
    vfprintf(out, format, args);
    fputc('\n', out);
    va_end(args);
}

static size_t find_faults(void) {
    DiagApi faults[10];
    for (size_t i = 0; i < sizeof faults / sizeof *faults; ++i) faults[i] = SHIPPED;
    faults[0].init = fault_init_no_stderr;
    faults[1].emit = fault_emit_no_suppress;
    faults[2].warning = fault_warning_no_wae;
    faults[3].emit = fault_emit_no_safety_latch;
    faults[4].emit = fault_emit_no_fallback_help;
    faults[5].emit = fault_emit_oob_sev_counts;
    faults[6].suggest_edit = fault_suggest_ignores_macro;
    faults[7].recursion_enter = fault_recursion_no_limit;
    faults[8].has_errors = fault_has_errors_inverted;
    faults[9].report_error = fault_report_no_help;

    for (size_t i = 0; i < sizeof faults / sizeof *faults; ++i) {
        size_t total = 0;
        size_t found = compare_apis(&STAGE0, &faults[i], &total);
        if (found == 0) fprintf(stderr, "diag fault %zu was not detected\n", i);
        REQUIRE(found > 0 && found < total);
    }
    return sizeof faults / sizeof *faults;
}

/* ==== Harness query and expected-answer generation ==== */

static void write_hex(FILE *out, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) fprintf(out, "%02x", (unsigned)data[i]);
}

static size_t emit_harness_cases(FILE *queries, FILE *answers) {
    size_t count = 0;

    /* N: diag_severity_name across 0..5, 99, 255 */
    static const uint8_t SEVS[] = { 0, 1, 2, 3, 4, 5, 99, 255 };
    for (size_t i = 0; i < sizeof SEVS / sizeof *SEVS; ++i) {
        uint8_t s = SEVS[i];
        const char *want = s == 1 ? "warning" : s == 2 ? "note" : s == 3 ? "help" : "error";
        size_t wlen = strlen(want) + 1;
        fprintf(queries, "N %u\n", (unsigned)s);
        fprintf(answers, "N %u %zu ", (unsigned)s, wlen);
        write_hex(answers, (const uint8_t *)want, wlen);
        fputc('\n', answers);
        ++count;
    }

    /* P: diag_plan_emit state machine cases */
    static const struct {
        uint32_t err, warn;
        int wae, safety, rec_exc;
        uint8_t sev;
        int has_out, has_code, has_note, has_help, code_ms, code_help;
    } PLAN_CASES[] = {
        /* Suppressed after recursion limit exceeded */
        { 1, 2, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1 },
        { 0, 0, 0, 1, 1, 99, 1, 0, 0, 0, 0, 0 },
        /* Error with safety + fallback help */
        { 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1 },
        /* Error with explicit help overrides fallback */
        { 0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 1, 1 },
        /* Error with out == nullptr updates counts + safety, suppresses output */
        { 3, 1, 0, 0, 0, 0, 0, 1, 1, 0, 1, 1 },
        /* Warning without warnings_as_errors */
        { 0, 4, 0, 0, 0, 1, 1, 1, 0, 0, 1, 1 },
        /* Warning promoted by warnings_as_errors */
        { 0, 4, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1 },
        /* NOTE and HELP keep counts unchanged */
        { 2, 3, 1, 0, 0, 2, 1, 0, 1, 0, 1, 1 },
        { 2, 3, 1, 1, 0, 3, 1, 0, 0, 1, 1, 1 },
        /* Out-of-range severities: display error, no count increment, valid=0 */
        { 5, 6, 1, 0, 0, 4, 1, 1, 0, 0, 1, 1 },
        { 5, 6, 0, 0, 0, 255, 1, 0, 1, 1, 1, 1 },
    };
    for (size_t i = 0; i < sizeof PLAN_CASES / sizeof *PLAN_CASES; ++i) {
        const auto *c = &PLAN_CASES[i];
        fprintf(queries, "P %" PRIu32 " %" PRIu32 " %d %d %d %u %d %d %d %d %d %d\n",
                c->err, c->warn, c->wae, c->safety, c->rec_exc, (unsigned)c->sev,
                c->has_out, c->has_code, c->has_note, c->has_help, c->code_ms, c->code_help);
        struct DiagEmitState st = {
            .error_count = c->err,
            .warning_count = c->warn,
            .warnings_as_errors = c->wae != 0,
            .has_safety_error = c->safety != 0,
            .recursion_limit_exceeded = c->rec_exc != 0,
        };
        struct DiagEmitFlags fl = {
            .severity = c->sev,
            .has_out = c->has_out != 0,
            .has_code = c->has_code != 0,
            .has_note = c->has_note != 0,
            .has_help = c->has_help != 0,
            .code_is_memory_safety = c->code_ms != 0,
            .code_has_help = c->code_help != 0,
        };
        struct DiagEmitPlan pl = diag_plan_emit(st, fl);
        fprintf(answers, "P %" PRIu32 " %" PRIu32 " %u %d %d %d %d %d %d %d %d\n",
                pl.error_count, pl.warning_count, (unsigned)pl.display_severity,
                pl.severity_valid ? 1 : 0, pl.has_safety_error ? 1 : 0, pl.suppressed ? 1 : 0,
                pl.emit_output ? 1 : 0, pl.emit_code ? 1 : 0, pl.emit_note ? 1 : 0,
                pl.emit_help ? 1 : 0, pl.use_code_help ? 1 : 0);
        ++count;
    }

    /* C: diag_plan_caret (including zero-len, multi-line, col0 >= line_len, UINT32_MAX) */
    static const struct {
        uint32_t col;
        size_t line_len;
        uint32_t span_len;
        int is_primary;
        uint32_t col0, indent_len, caret_len;
        uint8_t ch;
    } CARET_CASES[] = {
        { 1, 10, 0, 1, 0, 0, 1, '^' },
        { 0, 10, 0, 0, 0, 0, 1, '-' },
        { 5, 16, 50, 1, 4, 4, 12, '^' },
        { 16, 16, 20, 0, 15, 15, 1, '-' },
        { 17, 16, 5, 1, 16, 16, 5, '^' },
        { 1, 0, 0, 1, 0, 0, 1, '^' },
        { 1, 0, 4, 0, 0, 0, 4, '-' },
        { 3, 10, UINT32_MAX, 1, 2, 2, 8, '^' },
        { 10, 10, UINT32_MAX, 0, 9, 9, 1, '-' },
        { 11, 10, UINT32_MAX, 1, 10, 10, UINT32_MAX, '^' },
    };
    for (size_t i = 0; i < sizeof CARET_CASES / sizeof *CARET_CASES; ++i) {
        const auto *c = &CARET_CASES[i];
        fprintf(queries, "C %" PRIu32 " %zu %" PRIu32 " %d\n", c->col, c->line_len, c->span_len, c->is_primary);
        fprintf(answers, "C %" PRIu32 " %" PRIu32 " %" PRIu32 " %u\n",
                c->col0, c->indent_len, c->caret_len, (unsigned)c->ch);
        ++count;
    }

    /* I: diag_fill_indent (tabs, UTF-8, embedded NUL, col0 > line_len, empty) */
    static const uint8_t IND_MIXED[] = { '\t', 'a', '\t', 0xc3, 0xa9, '\0', 'z' };
    static const struct {
        const uint8_t *line;
        size_t len;
        uint32_t col0;
    } INDENT_CASES[] = {
        { (const uint8_t *)"", 0, 0 },
        { (const uint8_t *)"", 0, 5 },
        { IND_MIXED, sizeof IND_MIXED, 0 },
        { IND_MIXED, sizeof IND_MIXED, 3 },
        { IND_MIXED, sizeof IND_MIXED, 7 },
        { IND_MIXED, sizeof IND_MIXED, 20 },
    };
    for (size_t i = 0; i < sizeof INDENT_CASES / sizeof *INDENT_CASES; ++i) {
        const auto *c = &INDENT_CASES[i];
        fprintf(queries, "I %zu %" PRIu32 "\n", c->len, c->col0);
        if (c->len > 0) REQUIRE(fwrite(c->line, 1, c->len, queries) == c->len);
        size_t n = (size_t)c->col0 < c->len ? (size_t)c->col0 : c->len;
        fprintf(answers, "I %zu ", n);
        if (n == 0) {
            fputs("-\n", answers);
        } else {
            for (size_t k = 0; k < n; ++k) {
                uint8_t b = c->line[k] == '\t' ? (uint8_t)'\t' : (uint8_t)' ';
                fprintf(answers, "%02x", (unsigned)b);
            }
            fputc('\n', answers);
        }
        ++count;
    }

    /* E: diag_should_suggest_edit truth table */
    for (int cb = 0; cb <= 1; ++cb) {
        for (uint32_t fid = 0; fid <= 1; ++fid) {
            for (uint32_t mo = 0; mo <= 1; ++mo) {
                int want = (cb && fid != 0 && mo == 0) ? 1 : 0;
                fprintf(queries, "E %d %" PRIu32 " %" PRIu32 "\n", cb, fid, mo);
                fprintf(answers, "E %d\n", want);
                ++count;
            }
        }
    }

    /* R: diag_recursion_step */
    static const struct { int exc; uint32_t depth, limit; int want; } REC_CASES[] = {
        { 1, 0, 128, 1 },
        { 1, 128, 128, 1 },
        { 0, 0, 128, 0 },
        { 0, 127, 128, 0 },
        { 0, 128, 128, 2 },
        { 0, 200, 128, 2 },
        { 0, 0, 0, 2 },
    };
    for (size_t i = 0; i < sizeof REC_CASES / sizeof *REC_CASES; ++i) {
        fprintf(queries, "R %d %" PRIu32 " %" PRIu32 "\n", REC_CASES[i].exc, REC_CASES[i].depth, REC_CASES[i].limit);
        fprintf(answers, "R %d\n", REC_CASES[i].want);
        ++count;
    }

    /* H: diag_has_errors */
    static const uint32_t ERR_CNTS[] = { 0, 1, 42, UINT32_MAX };
    for (size_t i = 0; i < sizeof ERR_CNTS / sizeof *ERR_CNTS; ++i) {
        fprintf(queries, "H %" PRIu32 "\n", ERR_CNTS[i]);
        fprintf(answers, "H %d\n", ERR_CNTS[i] > 0 ? 1 : 0);
        ++count;
    }

    /* L: diag_format_recursion_limit */
    static const uint32_t LIMITS[] = { 0, 1, 128, 256, UINT32_MAX };
    for (size_t i = 0; i < sizeof LIMITS / sizeof *LIMITS; ++i) {
        char want[80];
        int n = snprintf(want, sizeof want, "compiler recursion depth limit exceeded (limit %" PRIu32 ")", LIMITS[i]);
        REQUIRE(n > 0 && (size_t)n < sizeof want);
        fprintf(queries, "L %" PRIu32 "\n", LIMITS[i]);
        fprintf(answers, "L %d 0 ", n);
        write_hex(answers, (const uint8_t *)want, (size_t)n);
        fputc('\n', answers);
        ++count;
    }

    return count;
}

DiagCounts selfhost_diag_cases(FILE *queries, FILE *answers) {
    DiagCounts counts = { .families = 11 };
    REQUIRE(compare_apis(&STAGE0, &SHIPPED, &counts.comparisons) == 0);
    check_shipped_overflow_and_direct();
    counts.faults = find_faults();
    counts.queries = emit_harness_cases(queries, answers);
    return counts;
}

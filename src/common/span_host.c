/*
 * The C API of span.h over the Safe C23 source-span and line-index routines
 * in span.sc. This host keeps file I/O, heap ownership, NUL-terminated copies,
 * and OOM abort handling in C while delegating pure indexing, growth planning,
 * binary search, line slicing, and byte-exact deduplication to span.sc.
 *
 * build/safec23 links this file with selfhost/span_sc.o. Stage 0 links span.c.
 */

#include "common/span.h"
#include "span_sc.h" /* Generated from span.sc by the bootstrap. */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static_assert(sizeof(ScFileId) == sizeof(uint32_t));
static_assert(sizeof(ScSpan) == sizeof(struct SpanCore));
static_assert(offsetof(ScSpan, file_id) == offsetof(struct SpanCore, file_id));
static_assert(offsetof(ScSpan, offset) == offsetof(struct SpanCore, offset));
static_assert(offsetof(ScSpan, len) == offsetof(struct SpanCore, len));
static_assert(offsetof(ScSpan, macro_origin) == offsetof(struct SpanCore, macro_origin));
static_assert(sizeof(ScLineCol) == sizeof(struct SpanLineCol));
static_assert(offsetof(ScLineCol, line) == offsetof(struct SpanLineCol, line));
static_assert(offsetof(ScLineCol, col) == offsetof(struct SpanLineCol, col));

[[noreturn]] static void sc_span_oom(void) {
    fputs("safec23: fatal: out of memory in source manager\n", stderr);
    abort();
}

void sc_srcmgr_init(ScSourceManager *sm) {
    sm->builtin_file = SC_FILE_NONE;
    sm->count = 0;
    sm->cap = 8;
    sm->files = calloc(sm->cap, sizeof(ScSourceFile));
    if (sm->files == nullptr) {
        sc_span_oom();
    }
}

void sc_srcmgr_destroy(ScSourceManager *sm) {
    for (uint32_t i = 1; i <= sm->count; ++i) {
        free(sm->files[i].path);
        free(sm->files[i].content);
        free(sm->files[i].line_starts);
    }
    free(sm->files);
    sm->files = nullptr;
    sm->builtin_file = SC_FILE_NONE;
    sm->count = 0;
    sm->cap = 0;
}

ScFileId sc_srcmgr_add_buffer(ScSourceManager *sm, const char *path,
                              const char *content, size_t len) {
    uint32_t next_cap = span_grow_files_cap(sm->count, sm->cap);
    if (next_cap == 0) {
        sc_span_oom();
    }
    if (next_cap != sm->cap) {
        if ((size_t)next_cap > SIZE_MAX / sizeof(ScSourceFile)) {
            sc_span_oom();
        }
        ScSourceFile *nf = realloc(sm->files, (size_t)next_cap * sizeof(ScSourceFile));
        if (nf == nullptr) {
            sc_span_oom();
        }
        sm->files = nf;
        sm->cap = next_cap;
    }

    const sc_slice_c_uint8_t input = {
        .ptr = content != nullptr ? (const uint8_t *)content : (const uint8_t *)"",
        .len = len,
    };
    uint32_t lines = span_count_lines(input);
    if (lines == 0) {
        sc_span_oom();
    }
    if ((size_t)lines > SIZE_MAX / sizeof(uint32_t)) {
        sc_span_oom();
    }

    size_t path_len = strlen(path);
    if (path_len == SIZE_MAX || len == SIZE_MAX) {
        sc_span_oom();
    }
    char *path_copy = malloc(path_len + 1);
    char *buf_copy = malloc(len + 1);
    uint32_t *starts = malloc((size_t)lines * sizeof(uint32_t));
    if (path_copy == nullptr || buf_copy == nullptr || starts == nullptr) {
        free(path_copy);
        free(buf_copy);
        free(starts);
        sc_span_oom();
    }
    memcpy(path_copy, path, path_len + 1);
    if (len > 0) {
        memcpy(buf_copy, content, len);
    }
    buf_copy[len] = '\0';

    const sc_slice_c_uint8_t copied = {
        .ptr = (const uint8_t *)buf_copy,
        .len = len,
    };
    uint32_t written = span_fill_line_starts(copied, (sc_slice_uint32_t){ .ptr = starts, .len = lines });
    if (written != lines) {
        free(path_copy);
        free(buf_copy);
        free(starts);
        sc_span_oom();
    }

    ScFileId id = ++sm->count;
    sm->files[id] = (ScSourceFile){
        .path = path_copy,
        .content = buf_copy,
        .len = len,
        .line_starts = starts,
        .line_count = lines,
    };
    return id;
}

ScFileId sc_srcmgr_load_file(ScSourceManager *sm, const char *path) {
    FILE *fp = fopen(path, "rb");
    if (fp == nullptr) {
        return SC_FILE_NONE;
    }
    /* fopen can open a directory, whose size means nothing. Only reading it fails. */
    if (fgetc(fp) == EOF && ferror(fp)) {
        fclose(fp);
        return SC_FILE_NONE;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return SC_FILE_NONE;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return SC_FILE_NONE;
    }
    rewind(fp);
    size_t len = (size_t)sz;
    if (len == SIZE_MAX) {
        fclose(fp);
        sc_span_oom();
    }
    char *buf = malloc(len + 1);
    if (buf == nullptr) {
        fclose(fp);
        sc_span_oom();
    }
    size_t nread = len > 0 ? fread(buf, 1, len, fp) : 0;
    bool failed = ferror(fp) != 0;
    fclose(fp);
    if (failed) {
        free(buf);
        return SC_FILE_NONE;
    }
    buf[nread] = '\0';

    /* Repeated includes of the same file share its diagnostic and DWARF file
     * index. The preprocessor still expands that source for each input. */
    const sc_slice_c_uint8_t path_view = {
        .ptr = (const uint8_t *)path,
        .len = strlen(path),
    };
    const sc_slice_c_uint8_t content_view = {
        .ptr = (const uint8_t *)buf,
        .len = nread,
    };
    for (ScFileId id = 1; id <= sm->count; ++id) {
        const ScSourceFile *file = &sm->files[id];
        const sc_slice_c_uint8_t existing_path = {
            .ptr = (const uint8_t *)file->path,
            .len = strlen(file->path),
        };
        const sc_slice_c_uint8_t existing_content = {
            .ptr = (const uint8_t *)file->content,
            .len = file->len,
        };
        if (span_same_source(existing_path, existing_content, path_view, content_view)) {
            free(buf);
            return id;
        }
    }
    ScFileId id = sc_srcmgr_add_buffer(sm, path, buf, nread);
    free(buf);
    return id;
}

const ScSourceFile *sc_srcmgr_get(const ScSourceManager *sm, ScFileId id) {
    if (id == SC_FILE_NONE || id > sm->count) {
        return nullptr;
    }
    return &sm->files[id];
}

ScLineCol sc_srcmgr_line_col(const ScSourceManager *sm, ScSpan span) {
    const ScSourceFile *f = sc_srcmgr_get(sm, span.file_id);
    if (f == nullptr || f->line_count == 0) {
        return (ScLineCol){ .line = 0, .col = 0 };
    }
    const sc_slice_c_uint32_t starts = {
        .ptr = f->line_starts,
        .len = f->line_count,
    };
    struct SpanLineCol lc = span_line_col(starts, f->len, span.offset);
    return (ScLineCol){ .line = lc.line, .col = lc.col };
}

const char *sc_srcmgr_line_slice(const ScSourceManager *sm, ScFileId id,
                                 uint32_t line, size_t *out_len) {
    const ScSourceFile *f = sc_srcmgr_get(sm, id);
    if (f == nullptr || line == 0 || line > f->line_count) {
        *out_len = 0;
        return "";
    }
    const sc_slice_c_uint8_t content = {
        .ptr = (const uint8_t *)f->content,
        .len = f->len,
    };
    const sc_slice_c_uint32_t starts = {
        .ptr = f->line_starts,
        .len = f->line_count,
    };
    struct SpanLineRange r = span_line_range(content, starts, line);
    if (!r.valid) {
        *out_len = 0;
        return "";
    }
    *out_len = r.len;
    return f->content + r.start;
}

#include "common/span.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void sc_span_oom(void) {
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

static void sc_build_line_index(ScSourceFile *f) {
    uint32_t lines = 1;
    for (size_t i = 0; i < f->len; ++i) {
        if (f->content[i] == '\n') {
            /* A zero-length wrapped index cannot even hold the initial line. */
            if (lines == UINT32_MAX) sc_span_oom();
            lines++;
        }
    }
    f->line_starts = malloc(lines * sizeof(uint32_t));
    if (f->line_starts == nullptr) {
        sc_span_oom();
    }
    uint32_t idx = 0;
    f->line_starts[idx++] = 0;
    for (size_t i = 0; i < f->len; ++i) {
        if (f->content[i] == '\n') {
            f->line_starts[idx++] = (uint32_t)(i + 1);
        }
    }
    f->line_count = lines;
}

ScFileId sc_srcmgr_add_buffer(ScSourceManager *sm, const char *path,
                              const char *content, size_t len) {
    if (sm->count + 1 >= sm->cap) {
        if (sm->cap > UINT32_MAX / 2) sc_span_oom();
        uint32_t new_cap = sm->cap * 2;
        ScSourceFile *nf = realloc(sm->files, new_cap * sizeof(ScSourceFile));
        if (nf == nullptr) {
            sc_span_oom();
        }
        sm->files = nf;
        sm->cap = new_cap;
    }

    ScFileId id = ++sm->count;
    size_t path_len = strlen(path);
    char *path_copy = malloc(path_len + 1);
    char *buf_copy = malloc(len + 1);
    if (path_copy == nullptr || buf_copy == nullptr) {
        free(path_copy);
        free(buf_copy);
        sc_span_oom();
    }
    memcpy(path_copy, path, path_len + 1);
    if (len > 0) {
        memcpy(buf_copy, content, len);
    }
    buf_copy[len] = '\0';

    sm->files[id] = (ScSourceFile){
        .path = path_copy,
        .content = buf_copy,
        .len = len,
        .line_starts = nullptr,
        .line_count = 0,
    };
    sc_build_line_index(&sm->files[id]);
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
    for (ScFileId id = 1; id <= sm->count; ++id) {
        const ScSourceFile *file = &sm->files[id];
        if (file->len == nread && strcmp(file->path, path) == 0 &&
            memcmp(file->content, buf, nread) == 0) {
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
    uint32_t off = span.offset;
    if (off > f->len) {
        off = (uint32_t)f->len;
    }
    uint32_t lo = 0;
    uint32_t hi = f->line_count;
    while (lo + 1 < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (f->line_starts[mid] <= off) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return (ScLineCol){
        .line = lo + 1,
        .col = (off - f->line_starts[lo]) + 1,
    };
}

const char *sc_srcmgr_line_slice(const ScSourceManager *sm, ScFileId id,
                                 uint32_t line, size_t *out_len) {
    const ScSourceFile *f = sc_srcmgr_get(sm, id);
    if (f == nullptr || line == 0 || line > f->line_count) {
        *out_len = 0;
        return "";
    }
    uint32_t start = f->line_starts[line - 1];
    uint32_t end = (line < f->line_count) ? f->line_starts[line] : (uint32_t)f->len;
    while (end > start && (f->content[end - 1] == '\n' || f->content[end - 1] == '\r')) {
        end--;
    }
    *out_len = end - start;
    return f->content + start;
}

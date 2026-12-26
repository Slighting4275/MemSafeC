#ifndef SC_COMMON_SPAN_H
#define SC_COMMON_SPAN_H

#include <stddef.h>
#include <stdint.h>

typedef uint32_t ScFileId;
static constexpr ScFileId SC_FILE_NONE = 0;

typedef struct ScSpan {
    ScFileId file_id;
    uint32_t offset;
    uint32_t len;
    uint32_t macro_origin; /* 0 if directly from source, else expansion site id */
} ScSpan;

typedef struct ScLineCol {
    uint32_t line; /* 1-based */
    uint32_t col;  /* 1-based byte column */
} ScLineCol;

typedef struct ScSourceFile {
    char *path;
    char *content;
    size_t len;
    uint32_t *line_starts;
    uint32_t line_count;
} ScSourceFile;

typedef struct ScSourceManager {
    ScSourceFile *files; /* 1-based; index 0 unused */
    ScFileId builtin_file; /* Compiler-made buffer with no file on disk, or SC_FILE_NONE. */
    uint32_t count;
    uint32_t cap;
} ScSourceManager;

void sc_srcmgr_init(ScSourceManager *sm);
void sc_srcmgr_destroy(ScSourceManager *sm);

[[nodiscard]] ScFileId sc_srcmgr_add_buffer(ScSourceManager *sm, const char *path,
                                            const char *content, size_t len);
[[nodiscard]] ScFileId sc_srcmgr_load_file(ScSourceManager *sm, const char *path);
[[nodiscard]] const ScSourceFile *sc_srcmgr_get(const ScSourceManager *sm, ScFileId id);
[[nodiscard]] ScLineCol sc_srcmgr_line_col(const ScSourceManager *sm, ScSpan span);
[[nodiscard]] const char *sc_srcmgr_line_slice(const ScSourceManager *sm, ScFileId id,
                                               uint32_t line, size_t *out_len);

static inline ScSpan sc_span_make(ScFileId file_id, uint32_t offset, uint32_t len) {
    return (ScSpan){ .file_id = file_id, .offset = offset, .len = len, .macro_origin = 0 };
}

static inline ScSpan sc_span_merge(ScSpan a, ScSpan b) {
    if (a.file_id == SC_FILE_NONE) {
        return b;
    }
    if (b.file_id == SC_FILE_NONE || a.file_id != b.file_id) {
        return a;
    }
    uint32_t start = a.offset < b.offset ? a.offset : b.offset;
    uint32_t a_end = a.offset + a.len;
    uint32_t b_end = b.offset + b.len;
    uint32_t end = a_end > b_end ? a_end : b_end;
    return (ScSpan){
        .file_id = a.file_id,
        .offset = start,
        .len = end - start,
        .macro_origin = a.macro_origin,
    };
}

#endif /* SC_COMMON_SPAN_H */

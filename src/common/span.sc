/*
 * Pure source-span arithmetic, line-index construction, binary-search line/column
 * lookup, line-range slicing, and byte-exact source deduplication.
 *
 * The bootstrap emits this unit with `emit-c --lib`; span_host.c owns file I/O,
 * heap allocations, NUL-terminated buffer copies, and the C API in span.h.
 *
 * Stage 0 links span.c instead, which build/safec23 does not link.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr uint32_t SPAN_FILE_NONE = 0U;
static constexpr uint32_t SPAN_U32_MAX = 4294967295U;
static constexpr uint32_t SPAN_HALF_U32_MAX = 2147483647U;

struct SpanCore {
    uint32_t file_id;
    uint32_t offset;
    uint32_t len;
    uint32_t macro_origin;
};

struct SpanLineCol {
    uint32_t line;
    uint32_t col;
};

struct SpanLineRange {
    uint32_t start;
    uint32_t len;
    bool valid;
};

static uint32_t span_end_sat(uint32_t offset, uint32_t len) {
    if (len > SPAN_U32_MAX - offset) return SPAN_U32_MAX;
    return offset + len;
}

static bool span_bytes_equal(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

/* Counts lines (1 + number of '\n' bytes). Returns 0 on overflow or
 * content.len >= UINT32_MAX so the host aborts cleanly via sc_span_oom. */
uint32_t span_count_lines(const uint8_t[_Slice] content) {
    if (content.len >= (size_t)SPAN_U32_MAX) return 0;
    uint32_t lines = 1;
    for (size_t i = 0; i < content.len; ++i) {
        if (content[i] == (uint8_t)'\n') {
            if (lines == SPAN_U32_MAX) return 0;
            ++lines;
        }
    }
    return lines;
}

/* Writes line_starts[0] = 0 and (uint32_t)(i + 1) after each '\n', strictly
 * checked against line_starts.len. */
uint32_t span_fill_line_starts(const uint8_t[_Slice] content, uint32_t[_Slice] line_starts) {
    if (content.len >= (size_t)SPAN_U32_MAX) return 0;
    uint32_t idx = 0;
    line_starts[idx] = 0;
    ++idx;
    for (size_t i = 0; i < content.len; ++i) {
        if (content[i] == (uint8_t)'\n') {
            line_starts[idx] = (uint32_t)(i + 1);
            ++idx;
        }
    }
    return idx;
}

/* Checked capacity doubling plan for 1-based files[] (needs index count + 1).
 * Returns cap unchanged if count + 1 < cap, doubled capacity if growth is
 * needed, or 0 on uint32_t overflow or zero cap. */
uint32_t span_grow_files_cap(uint32_t count, uint32_t cap) {
    if (count == SPAN_U32_MAX || cap == 0) return 0;
    uint32_t needed = count + 1;
    if (needed < cap) return cap;
    uint32_t next = cap;
    while (needed >= next) {
        if (next > SPAN_HALF_U32_MAX) return 0;
        next *= 2;
    }
    return next;
}

/* Clamps offset to content_len and finds 1-based { line, col } via
 * overflow-safe binary search. Returns { 0, 0 } on empty line_starts. */
struct SpanLineCol span_line_col(const uint32_t[_Slice] line_starts, size_t content_len, uint32_t offset) {
    if (line_starts.len == 0 || line_starts.len > (size_t)SPAN_U32_MAX) {
        return (struct SpanLineCol){ .line = 0, .col = 0 };
    }
    uint32_t off = offset;
    if ((size_t)off > content_len) {
        off = (uint32_t)content_len;
    }
    uint32_t lo = 0;
    uint32_t hi = (uint32_t)line_starts.len;
    while (lo + 1 < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (line_starts[mid] <= off) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    uint32_t base = line_starts[lo];
    uint32_t col = off >= base ? (off - base) + 1 : 1;
    return (struct SpanLineCol){
        .line = lo + 1,
        .col = col,
    };
}

/* Validates 1 <= line <= line_starts.len, computes [start, end), and strips
 * any trailing sequence of '\n' and '\r' while preserving bare mid-line '\r'. */
struct SpanLineRange span_line_range(const uint8_t[_Slice] content, const uint32_t[_Slice] line_starts, uint32_t line) {
    struct SpanLineRange invalid = { .start = 0, .len = 0, .valid = false };
    if (line == 0 || (size_t)line > line_starts.len || content.len >= (size_t)SPAN_U32_MAX) {
        return invalid;
    }
    uint32_t start = line_starts[line - 1];
    uint32_t end = (size_t)line < line_starts.len ? line_starts[line] : (uint32_t)content.len;
    if (start > end) {
        return invalid;
    }
    while (end > start && (content[end - 1] == (uint8_t)'\n' || content[end - 1] == (uint8_t)'\r')) {
        --end;
    }
    if ((size_t)start > content.len) {
        return invalid;
    }
    return (struct SpanLineRange){
        .start = start,
        .len = end - start,
        .valid = true,
    };
}

/* Checked span merge with overflow-safe endpoint arithmetic. */
struct SpanCore span_merge(struct SpanCore a, struct SpanCore b) {
    if (a.file_id == SPAN_FILE_NONE) {
        return b;
    }
    if (b.file_id == SPAN_FILE_NONE || a.file_id != b.file_id) {
        return a;
    }
    uint32_t start = a.offset < b.offset ? a.offset : b.offset;
    uint32_t a_end = span_end_sat(a.offset, a.len);
    uint32_t b_end = span_end_sat(b.offset, b.len);
    uint32_t end = a_end > b_end ? a_end : b_end;
    return (struct SpanCore){
        .file_id = a.file_id,
        .offset = start,
        .len = end - start,
        .macro_origin = a.macro_origin,
    };
}

/* Explicit-length byte equality (embedded-NUL safe) for load_file dedup. */
bool span_same_source(const uint8_t[_Slice] path_a, const uint8_t[_Slice] content_a,
                      const uint8_t[_Slice] path_b, const uint8_t[_Slice] content_b) {
    return span_bytes_equal(path_a, path_b) && span_bytes_equal(content_a, content_b);
}

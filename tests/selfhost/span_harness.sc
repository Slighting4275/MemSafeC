/*
 * Runs src/common/span.sc itself on both --backend=filcc and --backend=native.
 * Reads binary-safe query records from argv[1]:
 *   F <len>\n<len raw bytes><off_count>\n<off0> ... <offN>\n<line_count>\n<ln0> ... <lnM>\n
 *   G <count> <cap>\n
 *   M <afid> <aoff> <alen> <amo> <bfid> <boff> <blen> <bmo>\n
 *   S <pa_len> <ca_len> <pb_len> <cb_len>\n<pa><ca><pb><cb>
 *   E\n
 *
 * With a second argument ("fill_empty", "fill_short", or "range_oob"), prints
 * "past " and executes a deliberate out-of-bounds slice access that must trap
 * identically on both backends.
 */
#include "common/span.sc"

static constexpr size_t MAX_FILE = 131072;
static constexpr size_t MAX_LINES = 4096;

struct Output {
    uint8_t bytes[4096];
    size_t len;
};

static void flush(struct Output *out) {
    const uint8_t[_Slice] text = out->bytes[..out->len];
    if (text.len > 0) (void)sc_write_stdout(&text[0], text.len);
    out->len = 0;
}

static void put(struct Output *out, uint8_t c) {
    if (out->len == sizeof(out->bytes)) flush(out);
    out->bytes[out->len] = c;
    ++out->len;
}

static void put_text(struct Output *out, const uint8_t[_Slice] text) {
    for (size_t i = 0; i < text.len; ++i) put(out, text[i]);
}

static void put_u64(struct Output *out, uint64_t value) {
    uint8_t digits[20] = {};
    size_t at = sizeof(digits);
    uint64_t rest = value;
    do {
        --at;
        digits[at] = (uint8_t)('0' + rest % 10);
        rest /= 10;
    } while (rest != 0);
    put_text(out, digits[at..]);
}

static void put_hex(struct Output *out, const uint8_t[_Slice] data) {
    const uint8_t[_Slice] hex = "0123456789abcdef";
    for (size_t i = 0; i < data.len; ++i) {
        uint8_t c = data[i];
        put(out, hex[c >> 4]);
        put(out, hex[c & 15]);
    }
}

static uint64_t read_u64(const uint8_t[_Slice] file, size_t *at) {
    uint64_t n = 0;
    while (*at < file.len && file[*at] >= '0' && file[*at] <= '9') {
        n = n * 10 + (uint64_t)(file[*at] - '0');
        ++*at;
    }
    if (*at < file.len && (file[*at] == ' ' || file[*at] == '\n')) {
        ++*at;
    }
    return n;
}

static bool same_word(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static int reach_past(const uint8_t[_Slice] mode) {
    uint32_t starts[2] = {};
    sc_print("past ");
    if (same_word(mode, "fill_empty")) {
        uint32_t n = span_fill_line_starts("abc", starts[..0]);
        sc_print_u64(n);
        return 5;
    }
    if (same_word(mode, "fill_short")) {
        /* 3 lines ("a\n", "b\n", "") into a 2-slot slice must trap on index 2. */
        uint32_t n = span_fill_line_starts("a\nb\n", starts[..2]);
        sc_print_u64(n);
        return 6;
    }
    if (same_word(mode, "range_oob")) {
        /* Corrupted line_starts[1] = 10 past content.len = 3 traps on content[9]. */
        uint32_t bad[2] = { 0, 10 };
        struct SpanLineRange r = span_line_range("abc", bad[..2], 1);
        sc_print_u64(r.len);
        return 7;
    }
    return 8;
}

int main(int argc, char *argv[]) {
    if (argc < 2) return 2;
    if (argc > 2) return reach_past(sc_bytes(argv[2]));

    int fd = sc_open_read(argv[1]);
    if (fd < 0) return 3;
    uint8_t buffer[MAX_FILE] = {};
    int64_t got = sc_read_fd(fd, &buffer[0], sizeof(buffer));
    if (sc_close_fd(fd) != 0 || got <= 0 || (size_t)got >= sizeof(buffer)) return 4;
    const uint8_t[_Slice] file = buffer[..(size_t)got];

    uint32_t starts[MAX_LINES] = {};
    struct Output out = {};
    size_t at = 0;

    while (at < file.len) {
        uint8_t tag = file[at];
        ++at;
        if (at < file.len && (file[at] == ' ' || file[at] == '\n')) ++at;

        if (tag == (uint8_t)'F') {
            size_t len = (size_t)read_u64(file, &at);
            const uint8_t[_Slice] content = file[at..at + len];
            at += len;
            uint32_t lines = span_count_lines(content);
            uint32_t written = span_fill_line_starts(content, starts[..lines]);
            put_text(&out, "F ");
            put_u64(&out, lines);
            put(&out, ' ');
            put_u64(&out, written);
            for (uint32_t i = 0; i < written; ++i) {
                put(&out, ' ');
                put_u64(&out, starts[i]);
            }
            put(&out, '\n');

            size_t off_count = (size_t)read_u64(file, &at);
            for (size_t i = 0; i < off_count; ++i) {
                uint32_t off = (uint32_t)read_u64(file, &at);
                struct SpanLineCol lc = span_line_col(starts[..written], content.len, off);
                put_text(&out, "C ");
                put_u64(&out, off);
                put(&out, ' ');
                put_u64(&out, lc.line);
                put(&out, ' ');
                put_u64(&out, lc.col);
                put(&out, '\n');
            }

            size_t line_q = (size_t)read_u64(file, &at);
            for (size_t i = 0; i < line_q; ++i) {
                uint32_t ln = (uint32_t)read_u64(file, &at);
                struct SpanLineRange r = span_line_range(content, starts[..written], ln);
                put_text(&out, "R ");
                put_u64(&out, ln);
                put(&out, ' ');
                put_u64(&out, r.valid ? 1 : 0);
                put(&out, ' ');
                put_u64(&out, r.start);
                put(&out, ' ');
                put_u64(&out, r.len);
                put(&out, ' ');
                if (r.valid) {
                    put_hex(&out, content[r.start..r.start + r.len]);
                } else {
                    put(&out, '-');
                }
                put(&out, '\n');
            }
        } else if (tag == (uint8_t)'G') {
            uint32_t count = (uint32_t)read_u64(file, &at);
            uint32_t cap = (uint32_t)read_u64(file, &at);
            uint32_t next = span_grow_files_cap(count, cap);
            put_text(&out, "G ");
            put_u64(&out, count);
            put(&out, ' ');
            put_u64(&out, cap);
            put(&out, ' ');
            put_u64(&out, next);
            put(&out, '\n');
        } else if (tag == (uint8_t)'M') {
            struct SpanCore a = {
                .file_id = (uint32_t)read_u64(file, &at),
                .offset = (uint32_t)read_u64(file, &at),
                .len = (uint32_t)read_u64(file, &at),
                .macro_origin = (uint32_t)read_u64(file, &at),
            };
            struct SpanCore b = {
                .file_id = (uint32_t)read_u64(file, &at),
                .offset = (uint32_t)read_u64(file, &at),
                .len = (uint32_t)read_u64(file, &at),
                .macro_origin = (uint32_t)read_u64(file, &at),
            };
            struct SpanCore m = span_merge(a, b);
            put_text(&out, "M ");
            put_u64(&out, m.file_id);
            put(&out, ' ');
            put_u64(&out, m.offset);
            put(&out, ' ');
            put_u64(&out, m.len);
            put(&out, ' ');
            put_u64(&out, m.macro_origin);
            put(&out, '\n');
        } else if (tag == (uint8_t)'S') {
            size_t pa_len = (size_t)read_u64(file, &at);
            size_t ca_len = (size_t)read_u64(file, &at);
            size_t pb_len = (size_t)read_u64(file, &at);
            size_t cb_len = (size_t)read_u64(file, &at);
            const uint8_t[_Slice] pa = file[at..at + pa_len];
            at += pa_len;
            const uint8_t[_Slice] ca = file[at..at + ca_len];
            at += ca_len;
            const uint8_t[_Slice] pb = file[at..at + pb_len];
            at += pb_len;
            const uint8_t[_Slice] cb = file[at..at + cb_len];
            at += cb_len;
            bool same = span_same_source(pa, ca, pb, cb);
            put_text(&out, "S ");
            put_u64(&out, same ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'E') {
            struct SpanLineCol lc = span_line_col(starts[..0], 10, 5);
            put_text(&out, "E ");
            put_u64(&out, lc.line);
            put(&out, ' ');
            put_u64(&out, lc.col);
            put(&out, '\n');
        } else {
            return 9;
        }
    }

    flush(&out);
    return 0;
}

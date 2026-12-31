/*
 * Runs src/common/diag.sc itself on both --backend=filcc and --backend=native.
 * Reads binary-safe query records from argv[1]:
 *   N <sev>\n
 *   P <err> <warn> <wae> <safety> <rec_exc> <sev> <out> <code> <note> <help> <code_ms> <code_help>\n
 *   C <col> <line_len> <span_len> <is_primary>\n
 *   I <line_len> <col0>\n<line_len raw bytes>
 *   E <has_cb> <file_id> <macro_origin>\n
 *   R <exceeded> <depth> <limit>\n
 *   H <error_count>\n
 *   L <limit>\n
 *
 * With a second argument ("indent_empty", "indent_short", "limit_short", or
 * "limit_no_nul"), prints "past " and executes a deliberate out-of-bounds slice
 * access inside diag.sc that must trap identically on both backends.
 */
#include "common/diag.sc"

static constexpr size_t MAX_FILE = 131072;
static constexpr size_t MAX_INDENT = 4096;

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
    uint8_t buf[64] = {};
    sc_print("past ");
    if (same_word(mode, "indent_empty")) {
        uint32_t n = diag_fill_indent("abc", buf[..0], 3);
        sc_print_u64(n);
        return 5;
    }
    if (same_word(mode, "indent_short")) {
        uint32_t n = diag_fill_indent("a\tbcd", buf[..2], 4);
        sc_print_u64(n);
        return 6;
    }
    if (same_word(mode, "limit_short")) {
        size_t n = diag_format_recursion_limit(128, buf[..10]);
        sc_print_u64(n);
        return 7;
    }
    if (same_word(mode, "limit_no_nul")) {
        /* 47 + 3 + 1 = 51 bytes before NUL; 51-byte slice traps on trailing NUL write. */
        size_t n = diag_format_recursion_limit(128, buf[..51]);
        sc_print_u64(n);
        return 8;
    }
    return 9;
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

    uint8_t indent_buf[MAX_INDENT] = {};
    uint8_t msg_buf[80] = {};
    struct Output out = {};
    size_t at = 0;

    while (at < file.len) {
        uint8_t tag = file[at];
        ++at;
        if (at < file.len && (file[at] == ' ' || file[at] == '\n')) ++at;

        if (tag == (uint8_t)'N') {
            uint8_t sev = (uint8_t)read_u64(file, &at);
            const uint8_t[_Slice] name = diag_severity_name(sev);
            put_text(&out, "N ");
            put_u64(&out, sev);
            put(&out, ' ');
            put_u64(&out, name.len);
            put(&out, ' ');
            put_hex(&out, name);
            put(&out, '\n');
        } else if (tag == (uint8_t)'P') {
            struct DiagEmitState st = {
                .error_count = (uint32_t)read_u64(file, &at),
                .warning_count = (uint32_t)read_u64(file, &at),
                .warnings_as_errors = read_u64(file, &at) != 0,
                .has_safety_error = read_u64(file, &at) != 0,
                .recursion_limit_exceeded = read_u64(file, &at) != 0,
            };
            struct DiagEmitFlags fl = {
                .severity = (uint8_t)read_u64(file, &at),
                .has_out = read_u64(file, &at) != 0,
                .has_code = read_u64(file, &at) != 0,
                .has_note = read_u64(file, &at) != 0,
                .has_help = read_u64(file, &at) != 0,
                .code_is_memory_safety = read_u64(file, &at) != 0,
                .code_has_help = read_u64(file, &at) != 0,
            };
            struct DiagEmitPlan pl = diag_plan_emit(st, fl);
            put_text(&out, "P ");
            put_u64(&out, pl.error_count);
            put(&out, ' ');
            put_u64(&out, pl.warning_count);
            put(&out, ' ');
            put_u64(&out, (uint64_t)pl.display_severity);
            put(&out, ' ');
            put_u64(&out, pl.severity_valid ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, pl.has_safety_error ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, pl.suppressed ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, pl.emit_output ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, pl.emit_code ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, pl.emit_note ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, pl.emit_help ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, pl.use_code_help ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'C') {
            uint32_t col = (uint32_t)read_u64(file, &at);
            size_t line_len = (size_t)read_u64(file, &at);
            uint32_t span_len = (uint32_t)read_u64(file, &at);
            bool is_primary = read_u64(file, &at) != 0;
            struct DiagCaretPlan c = diag_plan_caret(col, line_len, span_len, is_primary);
            put_text(&out, "C ");
            put_u64(&out, c.col0);
            put(&out, ' ');
            put_u64(&out, c.indent_len);
            put(&out, ' ');
            put_u64(&out, c.caret_len);
            put(&out, ' ');
            put_u64(&out, c.caret_char);
            put(&out, '\n');
        } else if (tag == (uint8_t)'I') {
            size_t line_len = (size_t)read_u64(file, &at);
            uint32_t col0 = (uint32_t)read_u64(file, &at);
            const uint8_t[_Slice] line = file[at..at + line_len];
            at += line_len;
            size_t need = (size_t)col0 < line.len ? (size_t)col0 : line.len;
            uint32_t n = diag_fill_indent(line, indent_buf[..need], col0);
            put_text(&out, "I ");
            put_u64(&out, n);
            put(&out, ' ');
            if (n > 0) {
                put_hex(&out, indent_buf[..n]);
            } else {
                put(&out, '-');
            }
            put(&out, '\n');
        } else if (tag == (uint8_t)'E') {
            bool has_cb = read_u64(file, &at) != 0;
            uint32_t file_id = (uint32_t)read_u64(file, &at);
            uint32_t macro_origin = (uint32_t)read_u64(file, &at);
            bool ok = diag_should_suggest_edit(has_cb, file_id, macro_origin);
            put_text(&out, "E ");
            put_u64(&out, ok ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'R') {
            bool exceeded = read_u64(file, &at) != 0;
            uint32_t depth = (uint32_t)read_u64(file, &at);
            uint32_t limit = (uint32_t)read_u64(file, &at);
            enum DiagRecursionStep step = diag_recursion_step(exceeded, depth, limit);
            put_text(&out, "R ");
            put_u64(&out, (uint64_t)step);
            put(&out, '\n');
        } else if (tag == (uint8_t)'H') {
            uint32_t err_cnt = (uint32_t)read_u64(file, &at);
            bool has_err = diag_has_errors(err_cnt);
            put_text(&out, "H ");
            put_u64(&out, has_err ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'L') {
            uint32_t limit = (uint32_t)read_u64(file, &at);
            size_t len = diag_format_recursion_limit(limit, msg_buf[..]);
            put_text(&out, "L ");
            put_u64(&out, len);
            put(&out, ' ');
            put_u64(&out, msg_buf[len]);
            put(&out, ' ');
            put_hex(&out, msg_buf[..len]);
            put(&out, '\n');
        } else {
            return 10;
        }
    }

    flush(&out);
    return 0;
}

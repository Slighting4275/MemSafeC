/*
 * Runs src/front/lex.sc itself and prints
 *   NAME                 what each kind of token is called, and the value after the last
 *   = NUMBER             for each text in the file, whether all of it is one
 *                        preprocessing number, then its tokens and errors in order:
 *   KIND AT LEN FLAGS INT TEXT
 *   ! STATUS AT LEN
 * FLAGS are the first on its line, a blank before it, a float with f, an integer with u,
 * how many l, a decimal integer and an escape that C reads in another way. TEXT is a
 * name, a decoded string or the digits of a float. The file has the length of each text,
 * a line end and the text.
 *
 * With a second argument it asks for something past the end of a slice. "next" starts
 * past the end of the source and gives an LX_EOF. "strip" and "unescape" have too little
 * room and must trap.
 */
#include "front/lex.sc"

static constexpr size_t MAX_FILE = 600000;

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

static void put_number(struct Output *out, uint64_t value) {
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

static void put_quoted(struct Output *out, const uint8_t[_Slice] text) {
    const uint8_t[_Slice] hex = "0123456789abcdef";
    put_text(out, " \"");
    for (size_t i = 0; i < text.len; ++i) {
        uint8_t c = text[i];
        if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') {
            put(out, c);
        } else {
            put(out, '\\');
            put(out, hex[c >> 4]);
            put(out, hex[c & 15]);
        }
    }
    put(out, '"');
}

static void put_flag(struct Output *out, bool flag) {
    put(out, flag ? '1' : '0');
}

static void put_token(struct Output *out, const uint8_t[_Slice] source, const struct LxToken *t, uint8_t[_Slice] room) {
    put_number(out, (uint64_t)t->kind);
    put(out, ' ');
    put_number(out, t->lexeme.at);
    put(out, ' ');
    put_number(out, t->lexeme.len);
    put(out, ' ');
    put_flag(out, t->at_bol);
    put_flag(out, t->leading_space);
    put_flag(out, t->float_is_f32);
    put_flag(out, t->int_is_unsigned);
    put_number(out, t->int_long_count);
    put_flag(out, t->int_is_decimal);
    put_flag(out, t->str_inexact);
    put(out, ' ');
    put_number(out, t->int_val);
    const uint8_t[_Slice] text = source[t->text.at..t->text.at + t->text.len];
    switch (t->text_kind) {
        case LX_NO_TEXT: break;
        case LX_NAME: put_quoted(out, text); break;
        case LX_ESCAPED: {
            size_t len = sc_lex_core_unescape(text, room);
            put_quoted(out, room[..len]);
            break;
        }
        case LX_FLOAT: {
            size_t len = sc_lex_core_strip_separators(text, room);
            put_quoted(out, room[..len]);
            break;
        }
    }
    put(out, '\n');
}

static void put_tokens(struct Output *out, const uint8_t[_Slice] source, uint8_t[_Slice] room) {
    put_text(out, sc_lex_core_is_pp_number(source) ? "= 1\n" : "= 0\n");
    struct LxCursor cursor = { .at_bol = true };
    struct LxToken t = {};
    do {
        enum LxStatus status = sc_lex_core_next(source, &cursor, &t);
        if (status == LX_LINE_COMMENT) continue;
        if (status != LX_OK) {
            put_text(out, "! ");
            put_number(out, (uint64_t)status);
            put(out, ' ');
            put_number(out, t.fault.at);
            put(out, ' ');
            put_number(out, t.fault.len);
            put(out, '\n');
        }
        if (t.kind == LX_ERROR) return;
        put_token(out, source, &t, room);
    } while (t.kind != LX_EOF);
}

static size_t parse_length(const uint8_t[_Slice] file, size_t *at) {
    size_t length = 0;
    while (file[*at] != '\n') {
        length = length * 10 + (size_t)(file[*at] - '0');
        ++*at;
    }
    ++*at;
    return length;
}

static int go_past(const uint8_t[_Slice] what) {
    uint8_t room[3] = {};
    sc_print("past ");
    if (is(what, "next")) {
        struct LxCursor cursor = { .at = 1000 };
        struct LxToken t = {};
        enum LxStatus status = sc_lex_core_next("x", &cursor, &t);
        sc_print(status == LX_OK && t.kind == LX_EOF && t.lexeme.at == 1 ? "end\n" : "bad\n");
        return 0;
    }
    /* Three bytes fit and the fourth does not. */
    size_t len = is(what, "strip") ? sc_lex_core_strip_separators("1'2.3", room[..]) : sc_lex_core_unescape("a\\n\\x41\\\\", room[..]);
    sc_print_u64(len);
    return 6;
}

int main(int argc, char *argv[]) {
    if (argc < 2) return 2;
    if (argc > 2) return go_past(sc_bytes(argv[2]));
    int fd = sc_open_read(argv[1]);
    if (fd < 0) return 3;
    uint8_t buffer[MAX_FILE] = {};
    int64_t got = sc_read_fd(fd, &buffer[0], sizeof(buffer));
    if (sc_close_fd(fd) != 0 || got <= 0 || (size_t)got >= sizeof(buffer)) return 4;
    const uint8_t[_Slice] file = buffer[..(size_t)got];
    uint8_t room[MAX_FILE] = {};

    struct Output out = {};
    for (uint16_t k = 0; k <= (uint16_t)LX_RSHIFT_EQ + 1; ++k) {
        const uint8_t[_Slice] name = sc_lex_core_kind_name((enum LxKind)k);
        if (name[name.len - 1] != 0) return 5;
        put_text(&out, name[..name.len - 1]);
        put(&out, '\n');
    }
    size_t at = 0;
    while (at < file.len) {
        size_t length = parse_length(file, &at);
        put_tokens(&out, file[at..at + length], room[..]);
        at += length;
    }
    flush(&out);
    return 0;
}

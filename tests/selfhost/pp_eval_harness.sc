/*
 * Runs src/front/pp_eval.sc itself. Each line of the file is the depth allowed, the number
 * of tokens and, for each token, its kind, whether it is unsigned and its value. For each
 * line it prints
 *   STATUS FAULT UNSIGNED BITS
 *
 * With a second argument it asks for a token past the end. "end" gives the evaluator an
 * expression that stops too soon, which is an error of the expression. "apply", "shift"
 * and "divide" ask for an operator that is not there and must trap.
 */
#include "front/pp_eval.sc"

static constexpr size_t MAX_FILE = 1000000;
static constexpr size_t MAX_TOKENS = 2048;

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

static void put_number(struct Output *out, uint64_t value, uint8_t end) {
    uint8_t digits[20] = {};
    size_t at = sizeof(digits);
    uint64_t rest = value;
    do {
        --at;
        digits[at] = (uint8_t)('0' + rest % 10);
        rest /= 10;
    } while (rest != 0);
    for (size_t i = at; i < sizeof(digits); ++i) put(out, digits[i]);
    put(out, end);
}

/* The number at `*at`, and the byte after it is skipped. */
static uint64_t take_number(const uint8_t[_Slice] file, size_t *at) {
    uint64_t value = 0;
    while (file[*at] >= '0' && file[*at] <= '9') {
        value = value * 10 + (uint64_t)(file[*at] - '0');
        ++*at;
    }
    ++*at;
    return value;
}

static bool same(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static int go_past(const uint8_t[_Slice] what) {
    struct PxToken tokens[4] = {};
    tokens[0] = (struct PxToken){ .value = 6, .kind = PX_INT, .is_unsigned = false };
    tokens[1] = (struct PxToken){ .value = 0, .kind = PX_SLASH, .is_unsigned = false };
    tokens[2] = (struct PxToken){ .value = 2, .kind = PX_INT, .is_unsigned = false };
    tokens[3] = (struct PxToken){ .value = 0, .kind = PX_SLASH, .is_unsigned = false };
    sc_print("past ");
    /* The fourth token exists, but not in this slice. */
    const struct PxToken[_Slice] three = tokens[..3];
    if (same(what, "end")) {
        struct PxResult whole = sc_pp_eval_core_run(three, 9);
        struct PxResult cut = sc_pp_eval_core_run(tokens[..2], 9);
        sc_print(whole.status == PX_OK && whole.bits == 3 && cut.status == PX_NO_OPERAND && cut.fault == 1 ? "end\n" : "bad\n");
        return 0;
    }
    struct PxExpr e = { .tokens = three, .pos = 0, .fault = 0, .depth = 0, .max_depth = 9, .status = PX_OK };
    struct PxValue six = signed_value(6);
    struct PxValue two = signed_value(2);
    struct PxValue v = same(what, "apply") ? apply(&e, 3, six, two, true) :
                       same(what, "shift") ? shift(&e, 3, six, two) : divide(&e, 3, six, two);
    sc_print_u64(v.bits);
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

    struct PxToken tokens[MAX_TOKENS] = {};
    struct Output out = {};
    size_t at = 0;
    while (at < file.len) {
        uint32_t max_depth = (uint32_t)take_number(file, &at);
        size_t count = (size_t)take_number(file, &at);
        for (size_t i = 0; i < count; ++i) {
            enum PxKind kind = (enum PxKind)take_number(file, &at);
            bool is_unsigned = take_number(file, &at) != 0;
            uint64_t value = take_number(file, &at);
            tokens[i] = (struct PxToken){ .value = value, .kind = kind, .is_unsigned = is_unsigned };
        }
        struct PxResult r = sc_pp_eval_core_run(tokens[..count], max_depth);
        put_number(&out, (uint64_t)r.status, ' ');
        put_number(&out, r.fault, ' ');
        put_number(&out, r.is_unsigned ? 1 : 0, ' ');
        put_number(&out, r.bits, '\n');
    }
    flush(&out);
    return 0;
}

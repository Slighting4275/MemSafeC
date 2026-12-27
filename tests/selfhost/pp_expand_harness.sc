/*
 * Runs src/front/pp_expand.sc itself. The file has numbers only. A query is
 *   COUNT (KIND NAME SPACE)...    the tokens of all macros
 *   COUNT NAME...                 their parameters
 *   COUNT (DEFINED NAME FIRST_PARAM PARAM_COUNT FIRST_TOKEN TOKEN_COUNT FUNCTION VARIADIC)...
 *                                 each #define, and each #undef, which has DEFINED 0
 *   VA_ARGS VA_OPT                two names
 *   COUNT (KIND NAME SPACE)...    the line to expand
 *   COUNT (KIND NAME)...          what its `#` and `##` make, in that order
 *   COUNT (DEPTH WORK)...         limits, to run it with each of them
 * The tokens are numbered in that order, first those of the macros, then the line. For
 * each run it prints
 *   STATUS AT WORK_LEFT COUNT (WHAT WHERE KIND NAME SPACE)...
 * where a token that `#` or `##` made has as WHAT the number after the line's last. A `##`
 * that nothing is written for ends the run.
 *
 * Every array is only as long as the module asked for, so that it traps if it needs more.
 *
 * With a second argument it runs a macro that is right, "good", or one whose numbers go
 * past the end of an array, which must trap.
 */
#include "front/pp_expand.sc"

static constexpr size_t MAX_FILE = 1000000;
static constexpr size_t MAX_ITEMS = 2048;
static constexpr size_t MAX_MACROS = 64;
static constexpr size_t MAX_FRAMES = 64;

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

/* The number after a space, but for the first of a line. */
static void put_number(struct Output *out, uint64_t value, bool first) {
    uint8_t digits[20] = {};
    size_t at = sizeof(digits);
    uint64_t rest = value;
    do {
        --at;
        digits[at] = (uint8_t)('0' + rest % 10);
        rest /= 10;
    } while (rest != 0);
    if (!first) put(out, ' ');
    for (size_t i = at; i < sizeof(digits); ++i) put(out, digits[i]);
}

/* The number at `*at`, and the byte after it is skipped. */
static size_t take_number(const uint8_t[_Slice] file, size_t *at) {
    uint64_t value = 0;
    while (file[*at] >= '0' && file[*at] <= '9') {
        value = value * 10 + (uint64_t)(file[*at] - '0');
        ++*at;
    }
    ++*at;
    return (size_t)value;
}

static bool same(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

/* The arrays, at their longest. */
struct Room {
    struct PmMacro macros[MAX_MACROS];
    struct PmToken tokens[MAX_ITEMS];
    uint32_t params[MAX_ITEMS];
    struct PmToken line[MAX_ITEMS];
    struct PmToken made[MAX_ITEMS];
    struct PmToken input[MAX_ITEMS];
    struct PmToken work[MAX_ITEMS];
    struct PmToken body[MAX_ITEMS];
    struct PmHide hides[MAX_ITEMS];
    struct PmArgument args[MAX_ITEMS];
    struct PmFrame frames[MAX_FRAMES];
};

/* How much of them a query has. */
struct Query {
    size_t macro_count;
    size_t token_count;
    size_t param_count;
    size_t line_count;
    size_t made_count;
    uint32_t va_args;
    uint32_t va_opt;
};

/* Reads tokens, which are numbered from `first`. Returns how many. */
static size_t take_tokens(const uint8_t[_Slice] file, size_t *at, struct PmToken[_Slice] tokens, size_t first) {
    size_t count = take_number(file, at);
    for (size_t i = 0; i < count; ++i) {
        enum PmKind kind = (enum PmKind)take_number(file, at);
        uint32_t name = (uint32_t)take_number(file, at);
        bool space = take_number(file, at) != 0;
        tokens[i] = (struct PmToken){ .what = first + i, .where = first + i, .name = name, .kind = kind, .space = space };
    }
    return count;
}

static struct Query take_query(const uint8_t[_Slice] file, size_t *at, struct Room *room) {
    struct Query q = {};
    q.token_count = take_tokens(file, at, room->tokens[..], 0);
    q.param_count = take_number(file, at);
    for (size_t i = 0; i < q.param_count; ++i) room->params[i] = (uint32_t)take_number(file, at);
    size_t changes = take_number(file, at);
    for (size_t i = 0; i < changes; ++i) {
        bool defined = take_number(file, at) != 0;
        struct PmMacro m = { .name = (uint32_t)take_number(file, at) };
        m.first_param = take_number(file, at);
        m.param_count = take_number(file, at);
        m.first_token = take_number(file, at);
        m.token_count = take_number(file, at);
        m.function_like = take_number(file, at) != 0;
        m.variadic = take_number(file, at) != 0;
        /* One place more than are in use is all it may need. */
        q.macro_count = defined ? sc_pp_expand_core_define(room->macros[..q.macro_count + 1], q.macro_count, m) :
                                  sc_pp_expand_core_undef(room->macros[..q.macro_count], m.name);
    }
    q.va_args = (uint32_t)take_number(file, at);
    q.va_opt = (uint32_t)take_number(file, at);
    q.line_count = take_tokens(file, at, room->line[..], q.token_count);
    q.made_count = take_number(file, at);
    for (size_t i = 0; i < q.made_count; ++i) {
        enum PmKind kind = (enum PmKind)take_number(file, at);
        uint32_t name = (uint32_t)take_number(file, at);
        /* The module sets the rest, so what is wrong here must not show. */
        room->made[i] = (struct PmToken){
            .what = q.token_count + q.line_count + i, .where = 1, .hide = SIZE_MAX, .name = name, .kind = kind, .space = true, .pastes = true,
        };
    }
    return q;
}

static enum PmStatus expand(struct Room *room, const struct Query *q, struct PmRun *r) {
    size_t input = q->line_count;
    size_t work = 0;
    size_t body = 0;
    size_t hides = 0;
    size_t args = 0;
    size_t frames = 0;
    size_t made = 0;
    for (size_t i = 0; i < input; ++i) room->input[input - 1 - i] = room->line[i];
    for (;;) {
        enum PmStatus status = PM_RUNNING;
        {
            struct PmTables t = {
                .macros = room->macros[..q->macro_count],
                .tokens = room->tokens[..q->token_count],
                .params = room->params[..q->param_count],
                .input = room->input[..input],
                .work = room->work[..work],
                .body = room->body[..body],
                .hides = room->hides[..hides],
                .args = room->args[..args],
                .frames = room->frames[..frames],
            };
            status = sc_pp_expand_core_run(r, &t);
        }
        if (status == PM_GROW) {
            switch (r->pool) {
                case PM_INPUT: input = r->room; break;
                case PM_WORK: work = r->room; break;
                case PM_BODY: body = r->room; break;
                case PM_HIDES: hides = r->room; break;
                case PM_ARGS: args = r->room; break;
                case PM_FRAMES: frames = r->room; break;
            }
        } else if ((status == PM_PASTE || status == PM_STRING) && made < q->made_count) {
            r->made = room->made[made];
            ++made;
        } else {
            return status;
        }
    }
}

static int go_past(struct Room *room, const uint8_t[_Slice] what) {
    /* F(x) is `x 1`, and the line is F(2). */
    room->params[0] = 7;
    room->tokens[0] = (struct PmToken){ .name = 7, .kind = PM_IDENT };
    room->tokens[1] = (struct PmToken){ .what = 1, .where = 1, .kind = (enum PmKind)3 };
    struct PmMacro m = { .param_count = 1, .token_count = 2, .name = 9, .function_like = true };
    room->line[0] = (struct PmToken){ .what = 2, .where = 2, .name = 9, .kind = PM_IDENT };
    room->line[1] = (struct PmToken){ .what = 3, .where = 3, .kind = PM_LPAREN };
    room->line[2] = (struct PmToken){ .what = 4, .where = 4, .kind = (enum PmKind)3 };
    room->line[3] = (struct PmToken){ .what = 5, .where = 5, .kind = PM_RPAREN };
    struct Query q = { .macro_count = 1, .token_count = 2, .param_count = 1, .line_count = 4, .va_args = 1, .va_opt = 2 };
    struct PmRun r = { .input_len = 4, .work_left = 100, .max_depth = 9, .va_args = 1, .va_opt = 2 };
    sc_print("past ");
    if (same(what, "tokens")) m.token_count = 3;
    if (same(what, "params")) m.first_param = 1;
    if (same(what, "input")) r.input_len = 5;
    if (same(what, "hides")) room->line[0].hide = 3;
    size_t count = same(what, "define") ? sc_pp_expand_core_define(room->macros[..0], 0, m) : sc_pp_expand_core_define(room->macros[..1], 0, m);
    enum PmStatus status = expand(room, &q, &r);
    sc_print(count == 1 && status == PM_DONE && r.work_len == 2 && room->work[0].what == 4 && room->work[1].what == 1 ? "good\n" : "bad\n");
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc < 2) return 2;
    struct Room room = {};
    if (argc > 2) return go_past(&room, sc_bytes(argv[2]));
    int fd = sc_open_read(argv[1]);
    uint8_t buffer[MAX_FILE] = {};
    int64_t got = fd < 0 ? 0 : sc_read_fd(fd, &buffer[0], sizeof(buffer));
    if (fd >= 0) (void)sc_close_fd(fd);
    if (got <= 0 || (size_t)got >= sizeof(buffer)) return 4;
    const uint8_t[_Slice] file = buffer[..(size_t)got];

    struct Output out = {};
    size_t at = 0;
    while (at < file.len) {
        struct Query q = take_query(file, &at, &room);
        size_t runs = take_number(file, &at);
        for (size_t i = 0; i < runs; ++i) {
            struct PmRun r = { .input_len = q.line_count, .va_args = q.va_args, .va_opt = q.va_opt };
            r.max_depth = take_number(file, &at);
            r.work_left = take_number(file, &at);
            enum PmStatus status = expand(&room, &q, &r);
            bool done = status == PM_DONE;
            put_number(&out, (uint64_t)status, true);
            put_number(&out, done ? 0 : r.at, false);
            put_number(&out, r.work_left, false);
            put_number(&out, done ? r.work_len : 0, false);
            size_t first_made = q.token_count + q.line_count;
            for (size_t k = 0; done && k < r.work_len; ++k) {
                struct PmToken token = room.work[k];
                put_number(&out, token.what < first_made ? token.what : first_made, false);
                put_number(&out, token.where, false);
                put_number(&out, (uint64_t)token.kind, false);
                put_number(&out, token.name, false);
                put_number(&out, token.space ? 1 : 0, false);
            }
            put(&out, '\n');
        }
    }
    flush(&out);
    return 0;
}

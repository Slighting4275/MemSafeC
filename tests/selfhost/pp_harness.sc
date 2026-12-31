/*
 * Runs src/front/pp.sc itself on both --backend=filcc and --backend=native.
 * Reads binary-safe query records from argv[1]:
 *   K <tok_kind> <name_len>\n<name_bytes>
 *   H <name_len> <quoted>\n<name_bytes>
 *   C <ops>\n  (P <outer> <cond> | B <is_else> <arg_count> <eval_cond> | O <arg_count> | E | A <depth>)
 *   D <def> <va> <vo> <n>\n  (<n> tokens: kind sym int_val long_cnt is_u is_dec at_bol space)
 *   U <def> <va> <vo> <n>\n  (<n> tokens)
 *   F <at> <n>\n  (<n> tokens)
 *   V <def> <kind> <sym> <is_u> <is_dec>\n
 *   M <first_len> <n>\n<first_bytes>  (<n> tokens)
 *   L <limit> <has_limit> <is_u> <resource_len>\n
 *   N <n>\n  (<n> tokens)
 *   R <depth> <frame> <floor> <tok_cnt> <max_depth> <lvl_bytes>\n
 *   S <n>\n  (<n> tokens)
 *   J <cap> <dir_len> <rel_len>\n<dir_bytes><rel_bytes>
 *   A <cap> <raw_len>\n<raw_bytes>
 *
 * With a second argument ("splice_empty", "splice_short", "angle_oob", or
 * "defined_oob"), prints "past " and executes a deliberate out-of-bounds slice
 * access inside pp.sc that must trap identically on both backends.
 */
#include "front/pp.sc"

static constexpr size_t MAX_FILE = 131072;
static constexpr size_t MAX_TOKS = 128;
static constexpr size_t MAX_BUF = 4160;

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

static struct PpTok read_tok(const uint8_t[_Slice] file, size_t *at) {
    enum PpTokKind kind = (enum PpTokKind)read_u64(file, at);
    uint32_t sym = (uint32_t)read_u64(file, at);
    uint64_t int_val = read_u64(file, at);
    uint8_t long_cnt = (uint8_t)read_u64(file, at);
    bool is_u = read_u64(file, at) != 0;
    bool is_dec = read_u64(file, at) != 0;
    bool at_bol = read_u64(file, at) != 0;
    bool space = read_u64(file, at) != 0;
    return (struct PpTok){
        .int_val = int_val,
        .sym = sym,
        .kind = kind,
        .int_long_count = long_cnt,
        .int_is_unsigned = is_u,
        .int_is_decimal = is_dec,
        .at_bol = at_bol,
        .has_leading_space = space,
    };
}

static bool same_word(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static int reach_past(const uint8_t[_Slice] mode) {
    uint8_t buf[16] = {};
    struct PpTok toks[2] = {};
    sc_print("past ");
    if (same_word(mode, "splice_empty")) {
        size_t n = pp_strip_line_splices("abc", buf[..0]);
        sc_print_u64(n);
        return 5;
    }
    if (same_word(mode, "splice_short")) {
        size_t n = pp_strip_line_splices("a\\\nbcd", buf[..2]);
        sc_print_u64(n);
        return 6;
    }
    if (same_word(mode, "angle_oob")) {
        struct PpAngleResult r = pp_angle_finish(buf[..3], 3);
        sc_print_u64(r.len);
        return 7;
    }
    if (same_word(mode, "defined_oob")) {
        struct PpDefinedScan s = pp_scan_defined(toks[..1], 1);
        sc_print_u64(s.next_index);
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

    struct PpTok toks[MAX_TOKS] = {};
    uint8_t work_buf[MAX_BUF] = {};
    struct Output out = {};
    size_t at = 0;

    while (at < file.len) {
        uint8_t tag = file[at];
        ++at;
        if (at < file.len && (file[at] == ' ' || file[at] == '\n')) ++at;

        if (tag == (uint8_t)'K') {
            enum PpTokKind kind = (enum PpTokKind)read_u64(file, &at);
            size_t len = (size_t)read_u64(file, &at);
            const uint8_t[_Slice] name = file[at..at + len];
            at += len;
            enum PpDirectiveKind dk = pp_classify_directive(kind, name);
            bool id = pp_is_identifier(kind);
            put_text(&out, "K ");
            put_u64(&out, (uint64_t)dk);
            put(&out, ' ');
            put_u64(&out, id ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'H') {
            size_t len = (size_t)read_u64(file, &at);
            bool quoted = read_u64(file, &at) != 0;
            const uint8_t[_Slice] name = file[at..at + len];
            at += len;
            put_text(&out, "H ");
            put_u64(&out, pp_is_curated_std_header(name) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, pp_header_needs_limits(name) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, pp_header_allows_user_shadow(name, quoted) ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'C') {
            size_t ops = (size_t)read_u64(file, &at);
            struct PpCondStack st = {};
            put_text(&out, "C");
            for (size_t i = 0; i < ops; ++i) {
                uint8_t op = file[at];
                ++at;
                if (at < file.len && (file[at] == ' ' || file[at] == '\n')) ++at;
                put(&out, ' ');
                if (op == (uint8_t)'P') {
                    bool outer = read_u64(file, &at) != 0;
                    bool cond = read_u64(file, &at) != 0;
                    bool can = pp_cond_can_push(&st);
                    enum PpCondStatus rc = pp_cond_push(&st, outer, cond);
                    put_u64(&out, can ? 1 : 0);
                    put(&out, ':');
                    put_u64(&out, (uint64_t)rc);
                    put(&out, ':');
                    put_u64(&out, st.depth);
                    put(&out, ':');
                    put_u64(&out, pp_cond_active(&st, st.depth) ? 1 : 0);
                } else if (op == (uint8_t)'B') {
                    bool is_else = read_u64(file, &at) != 0;
                    size_t ac = (size_t)read_u64(file, &at);
                    bool ec = read_u64(file, &at) != 0;
                    struct PpCondBranchCheck chk = pp_cond_check_branch(&st, is_else, ac);
                    enum PpCondStatus rc = pp_cond_branch(&st, is_else, ac, ec);
                    put_u64(&out, (uint64_t)chk.status);
                    put(&out, ':');
                    put_u64(&out, chk.should_eval ? 1 : 0);
                    put(&out, ':');
                    put_u64(&out, chk.available ? 1 : 0);
                    put(&out, ':');
                    put_u64(&out, (uint64_t)rc);
                    put(&out, ':');
                    put_u64(&out, pp_cond_active(&st, st.depth) ? 1 : 0);
                } else if (op == (uint8_t)'O') {
                    size_t ac = (size_t)read_u64(file, &at);
                    enum PpCondStatus rc = pp_cond_pop(&st, ac);
                    put_u64(&out, (uint64_t)rc);
                    put(&out, ':');
                    put_u64(&out, st.depth);
                    put(&out, ':');
                    put_u64(&out, pp_cond_active(&st, st.depth) ? 1 : 0);
                } else if (op == (uint8_t)'E') {
                    put_u64(&out, (uint64_t)pp_cond_check_eof(&st));
                } else {
                    return 11;
                }
            }
            put(&out, '\n');
        } else if (tag == (uint8_t)'D') {
            uint32_t def_sym = (uint32_t)read_u64(file, &at);
            uint32_t va_sym = (uint32_t)read_u64(file, &at);
            uint32_t vo_sym = (uint32_t)read_u64(file, &at);
            struct PpReservedSyms syms = {
                .defined_sym = def_sym,
                .va_args_sym = va_sym,
                .va_opt_sym = vo_sym,
            };
            size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_TOKS) return 12;
            for (size_t i = 0; i < n; ++i) toks[i] = read_tok(file, &at);
            struct PpDefineResult r = pp_parse_define(toks[..n], syms);
            put_text(&out, "D ");
            put_u64(&out, (uint64_t)r.err);
            put(&out, ' ');
            put_u64(&out, r.fault_index);
            put(&out, ' ');
            put_u64(&out, r.use_directive_span ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, r.name);
            put(&out, ' ');
            put_u64(&out, r.params_start);
            put(&out, ' ');
            put_u64(&out, r.param_count);
            put(&out, ' ');
            put_u64(&out, r.body_start);
            put(&out, ' ');
            put_u64(&out, r.body_len);
            put(&out, ' ');
            put_u64(&out, r.function_like ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, r.variadic ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'U') {
            uint32_t def_sym = (uint32_t)read_u64(file, &at);
            uint32_t va_sym = (uint32_t)read_u64(file, &at);
            uint32_t vo_sym = (uint32_t)read_u64(file, &at);
            struct PpReservedSyms syms = {
                .defined_sym = def_sym,
                .va_args_sym = va_sym,
                .va_opt_sym = vo_sym,
            };
            size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_TOKS) return 13;
            for (size_t i = 0; i < n; ++i) toks[i] = read_tok(file, &at);
            put_text(&out, "U ");
            put_u64(&out, (uint64_t)pp_check_undef(toks[..n], syms));
            put(&out, ' ');
            put_u64(&out, (uint64_t)pp_check_defined_arg(toks[..n]));
            put(&out, '\n');
        } else if (tag == (uint8_t)'F') {
            size_t pos = (size_t)read_u64(file, &at);
            size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_TOKS) return 14;
            for (size_t i = 0; i < n; ++i) toks[i] = read_tok(file, &at);
            struct PpDefinedScan s = pp_scan_defined(toks[..n], pos);
            put_text(&out, "F ");
            put_u64(&out, s.ok ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, s.name_index);
            put(&out, ' ');
            put_u64(&out, s.next_index);
            put(&out, '\n');
        } else if (tag == (uint8_t)'V') {
            uint32_t def_sym = (uint32_t)read_u64(file, &at);
            enum PpTokKind k = (enum PpTokKind)read_u64(file, &at);
            uint32_t sym = (uint32_t)read_u64(file, &at);
            bool is_u = read_u64(file, &at) != 0;
            bool is_dec = read_u64(file, &at) != 0;
            struct PpTok t = {
                .kind = k,
                .sym = sym,
                .int_is_unsigned = is_u,
                .int_is_decimal = is_dec,
            };
            put_text(&out, "V ");
            put_u64(&out, (uint64_t)pp_eval_kind(t, def_sym));
            put(&out, '\n');
        } else if (tag == (uint8_t)'M') {
            size_t flen = (size_t)read_u64(file, &at);
            size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_TOKS) return 15;
            const uint8_t[_Slice] fname = file[at..at + flen];
            at += flen;
            for (size_t i = 0; i < n; ++i) toks[i] = read_tok(file, &at);
            struct PpEmbedParamPlan p = pp_parse_embed_params(toks[..n], fname);
            put_text(&out, "M ");
            put_u64(&out, (uint64_t)p.status);
            put(&out, ' ');
            put_u64(&out, p.expr_start);
            put(&out, ' ');
            put_u64(&out, p.expr_len);
            put(&out, ' ');
            put_u64(&out, p.fault_index);
            put(&out, '\n');
        } else if (tag == (uint8_t)'L') {
            uint64_t limit = read_u64(file, &at);
            bool has_limit = read_u64(file, &at) != 0;
            bool is_u = read_u64(file, &at) != 0;
            size_t rlen = (size_t)read_u64(file, &at);
            bool nonneg = pp_embed_limit_nonneg(limit, is_u);
            struct PpEmbedLenResult res = pp_embed_clamp_len(limit, has_limit, is_u, rlen);
            put_text(&out, "L ");
            put_u64(&out, nonneg ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, (uint64_t)res.status);
            put(&out, ' ');
            put_u64(&out, res.emit_len);
            put(&out, '\n');
        } else if (tag == (uint8_t)'N') {
            size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_TOKS) return 16;
            for (size_t i = 0; i < n; ++i) toks[i] = read_tok(file, &at);
            put_text(&out, "N ");
            put_u64(&out, (uint64_t)pp_validate_line(toks[..n]));
            put(&out, '\n');
        } else if (tag == (uint8_t)'R') {
            uint32_t depth = (uint32_t)read_u64(file, &at);
            uint64_t frame = read_u64(file, &at);
            uint64_t floor = read_u64(file, &at);
            size_t tok_cnt = (size_t)read_u64(file, &at);
            uint32_t max_d = (uint32_t)read_u64(file, &at);
            size_t lvl_b = (size_t)read_u64(file, &at);
            struct PpStackBudget b = pp_eval_stack_budget(tok_cnt, max_d, lvl_b);
            bool room = pp_stack_has_room(frame, floor, tok_cnt, max_d, lvl_b);
            put_text(&out, "R ");
            put_u64(&out, pp_include_depth_ok(depth) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, b.overflow ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, b.bytes);
            put(&out, ' ');
            put_u64(&out, room ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'S') {
            size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_TOKS) return 17;
            for (size_t i = 0; i < n; ++i) toks[i] = read_tok(file, &at);
            put_text(&out, "S");
            size_t pos = 0;
            for (;;) {
                struct PpSpanStep step = pp_next_span(toks[..n], pos);
                if (step.done) break;
                if (step.next <= pos) return 18;
                put(&out, ' ');
                put_u64(&out, step.is_directive ? 1 : 0);
                put(&out, ':');
                put_u64(&out, step.item_start);
                put(&out, ':');
                put_u64(&out, step.next);
                pos = step.next;
            }
            put(&out, '\n');
        } else if (tag == (uint8_t)'J') {
            size_t cap = (size_t)read_u64(file, &at);
            size_t dlen = (size_t)read_u64(file, &at);
            size_t rlen = (size_t)read_u64(file, &at);
            if (cap > MAX_BUF) return 19;
            const uint8_t[_Slice] dir = file[at..at + dlen];
            at += dlen;
            const uint8_t[_Slice] rel = file[at..at + rlen];
            at += rlen;
            struct PpPathResult r = pp_join_path(work_buf[..cap], dir, rel);
            put_text(&out, "J ");
            put_u64(&out, r.ok ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, r.len);
            if (r.ok) {
                put(&out, ' ');
                put_u64(&out, work_buf[r.len]);
                put(&out, ' ');
                put_hex(&out, work_buf[..r.len]);
            }
            put(&out, '\n');
        } else if (tag == (uint8_t)'A') {
            size_t cap = (size_t)read_u64(file, &at);
            size_t rlen = (size_t)read_u64(file, &at);
            if (cap > MAX_BUF) return 20;
            const uint8_t[_Slice] raw = file[at..at + rlen];
            at += rlen;
            struct PpAngleResult r = pp_join_angle_header(raw, work_buf[..cap]);
            put_text(&out, "A ");
            put_u64(&out, r.ok ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, r.start);
            put(&out, ' ');
            put_u64(&out, r.len);
            if (r.ok) {
                put(&out, ' ');
                put_u64(&out, work_buf[r.start + r.len]);
                put(&out, ' ');
                put_hex(&out, work_buf[r.start..r.start + r.len]);
            }
            put(&out, '\n');
        } else {
            return 21;
        }
    }

    flush(&out);
    return 0;
}

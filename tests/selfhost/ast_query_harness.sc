/*
 * Runs src/sema/ast_query.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1]:
 *   C <has_call> <call_kind> <has_callee> <callee_kind> <has_ty> <ty_kind> <ident> <has_bi> <bi_id>\n
 *   O <kind> <present> <h0> <h1> <h2> <count> <idx>\n
 *   S <kind> <present> <he0> <he1> <hs0> <hs1> <count> <case_len> <c0 ...> <cur_next> <cur_case>\n
 *
 * With a second argument ("switch_empty_slice", "switch_short_slice",
 * "switch_skip_past_end", "operand_out_empty", or "operand_out_short"),
 * prints "past " and executes a deliberate out-of-bounds slice access inside
 * ast_query.sc that must trap identically on both backends.
 */
#include "sema/ast_query.sc"

static constexpr size_t MAX_FILE = 262144;
static constexpr size_t MAX_CASES = 128;
static constexpr size_t MAX_SLOTS = 64;

struct Output {
    uint8_t bytes[4096];
    size_t len;
};

static void flush(struct Output *out) {
    const uint8_t[_Slice] text = out->bytes[..out->len];
    if (text.len > 0U) (void)sc_write_stdout(&text[0], text.len);
    out->len = 0U;
}

static void put(struct Output *out, uint8_t c) {
    if (out->len == sizeof(out->bytes)) flush(out);
    out->bytes[out->len] = c;
    ++out->len;
}

static void put_text(struct Output *out, const uint8_t[_Slice] text) {
    for (size_t i = 0U; i < text.len; ++i) put(out, text[i]);
}

static void put_u64(struct Output *out, uint64_t value) {
    uint8_t digits[20] = {};
    size_t at = sizeof(digits);
    uint64_t rest = value;
    do {
        --at;
        digits[at] = (uint8_t)('0' + rest % 10ULL);
        rest /= 10ULL;
    } while (rest != 0ULL);
    put_text(out, digits[at..]);
}

static void put_bool(struct Output *out, bool v) {
    put(out, v ? (uint8_t)'1' : (uint8_t)'0');
}

static void skip_ws(const uint8_t[_Slice] file, size_t *at) {
    while (*at < file.len && (file[*at] == (uint8_t)' ' || file[*at] == (uint8_t)'\n' || file[*at] == (uint8_t)'\r')) {
        ++*at;
    }
}

static uint64_t read_u64(const uint8_t[_Slice] file, size_t *at) {
    skip_ws(file, at);
    uint64_t n = 0ULL;
    while (*at < file.len && file[*at] >= (uint8_t)'0' && file[*at] <= (uint8_t)'9') {
        n = n * 10ULL + (uint64_t)(file[*at] - (uint8_t)'0');
        ++*at;
    }
    return n;
}

static bool same_word(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0U; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static int reach_past(const uint8_t[_Slice] mode) {
    uint32_t counts[2] = { 0U, 1U };
    enum AqOperandSlot slots[2] = {};

    sc_print("past ");
    if (same_word(mode, "switch_empty_slice")) {
        const struct AqStmtDesc d = { .kind = AQ_STMT_SWITCH, .present = true, .has_expr0 = true, .count = 1U };
        const struct AqPartCursor cur = { .next = 1U, .next_case = 0U };
        const struct AqPartStep step = aq_next_part(d, counts[..0], cur);
        sc_print_u64(step.has_part ? 1ULL : 0ULL);
        return 5;
    }
    if (same_word(mode, "switch_short_slice")) {
        const struct AqStmtDesc d = { .kind = AQ_STMT_SWITCH, .present = true, .has_expr0 = true, .count = 2U };
        const struct AqPartCursor cur = { .next = 1U, .next_case = 1U };
        const struct AqPartStep step = aq_next_part(d, counts[..1], cur);
        sc_print_u64(step.has_part ? 1ULL : 0ULL);
        return 6;
    }
    if (same_word(mode, "switch_skip_past_end")) {
        const struct AqStmtDesc d = { .kind = AQ_STMT_SWITCH, .present = true, .has_expr0 = true, .count = 3U };
        const struct AqPartCursor cur = { .next = 1U, .next_case = 0U };
        const struct AqPartStep step = aq_next_part(d, counts[..1], cur);
        sc_print_u64(step.has_part ? 1ULL : 0ULL);
        return 7;
    }
    if (same_word(mode, "operand_out_empty")) {
        const struct AqExprDesc d = { .kind = AQ_EXPR_UNARY, .present = true, .has_op0 = true };
        const size_t n = aq_fill_operand_slots(d, slots[..0]);
        sc_print_u64((uint64_t)n);
        return 8;
    }
    if (same_word(mode, "operand_out_short")) {
        const struct AqExprDesc d = { .kind = AQ_EXPR_CALL, .present = true, .has_op0 = true, .count = 2U };
        const size_t n = aq_fill_operand_slots(d, slots[..2]);
        sc_print_u64((uint64_t)n);
        return 9;
    }
    return 10;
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

    struct Output out = {};
    uint32_t cases[MAX_CASES] = {};
    enum AqOperandSlot slots[MAX_SLOTS] = {};
    size_t at = 0U;

    while (at < file.len) {
        skip_ws(file, &at);
        if (at >= file.len) break;
        const uint8_t op = file[at];
        ++at;
        if (op == (uint8_t)'C') {
            const struct AqCallDesc d = {
                .has_call = read_u64(file, &at) != 0ULL,
                .call_kind = (enum AqExprKind)read_u64(file, &at),
                .has_callee = read_u64(file, &at) != 0ULL,
                .callee_kind = (enum AqExprKind)read_u64(file, &at),
                .has_callee_type = read_u64(file, &at) != 0ULL,
                .callee_type_kind = (enum AqTypeKind)read_u64(file, &at),
                .callee_ident = (uint32_t)read_u64(file, &at),
                .has_builtin = read_u64(file, &at) != 0ULL,
                .builtin_id = (uint8_t)read_u64(file, &at),
            };
            put_u64(&out, (uint64_t)aq_call_target_sym(d));
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)aq_call_builtin_id(d));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'O') {
            const struct AqExprDesc d = {
                .kind = (enum AqExprKind)read_u64(file, &at),
                .present = read_u64(file, &at) != 0ULL,
                .has_op0 = read_u64(file, &at) != 0ULL,
                .has_op1 = read_u64(file, &at) != 0ULL,
                .has_op2 = read_u64(file, &at) != 0ULL,
                .count = (size_t)read_u64(file, &at),
            };
            const size_t idx = (size_t)read_u64(file, &at);
            const size_t n = aq_operand_count(d);
            const enum AqOperandSlot slot = aq_operand_slot(d, idx);
            uint64_t acc = 0ULL;
            if (n <= MAX_SLOTS) {
                const size_t filled = aq_fill_operand_slots(d, slots[..n]);
                for (size_t i = 0U; i < filled; ++i) {
                    acc = acc * 31ULL + (uint64_t)slots[i] + 1ULL;
                }
            }
            put_u64(&out, (uint64_t)n);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)slot);
            put(&out, (uint8_t)' ');
            put_u64(&out, acc);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'S') {
            const struct AqStmtDesc d = {
                .kind = (enum AqStmtKind)read_u64(file, &at),
                .present = read_u64(file, &at) != 0ULL,
                .has_expr0 = read_u64(file, &at) != 0ULL,
                .has_expr1 = read_u64(file, &at) != 0ULL,
                .has_stmt0 = read_u64(file, &at) != 0ULL,
                .has_stmt1 = read_u64(file, &at) != 0ULL,
                .count = (size_t)read_u64(file, &at),
            };
            const size_t case_len = (size_t)read_u64(file, &at);
            if (case_len > MAX_CASES) return 11;
            for (size_t i = 0U; i < case_len; ++i) {
                const struct AqSwitchCase c = { .stmt_count = (uint32_t)read_u64(file, &at) };
                cases[i] = aq_switch_case_stmts(c);
            }
            const struct AqPartCursor cur = {
                .next = (size_t)read_u64(file, &at),
                .next_case = (size_t)read_u64(file, &at),
            };
            const struct AqPartStep step = aq_next_part(d, cases[..case_len], cur);
            put_bool(&out, step.has_part);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)step.slot);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)step.case_idx);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)step.stmt_idx);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)step.next_cursor.next);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)step.next_cursor.next_case);
            put(&out, (uint8_t)'\n');
        } else {
            return 12;
        }
    }

    flush(&out);
    return 0;
}

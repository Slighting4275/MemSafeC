/*
 * Runs src/check/lockck.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1] exercising all 12 exported functions across
 * multi-word bitsets (words = 1, 2, 3):
 *   B: lock_set_has / lock_set_add / lock_set_remove
 *   H: lock_compute_held
 *   J: lock_join_state
 *   W: lock_place_is_whole
 *   M: lock_may_hold
 *   P: lock_prepare_locals
 *   E: lock_transfer_step
 *   T: lock_transfer_stmt
 *   K: lock_transfer_block
 *   S: lock_solve_func
 *
 * With a second argument (8 OOB slice-trap probes), prints "past " and
 * executes a deliberate out-of-bounds slice access inside lockck.sc that must
 * trap identically on both backends.
 */
#include "check/lockck.sc"

static constexpr size_t MAX_FILE = 524288U;
static constexpr size_t MAX_WORDS = 4U;
static constexpr size_t MAX_LOCALS = 16U;
static constexpr size_t MAX_BLOCKS = 16U;
static constexpr size_t MAX_STEPS = 64U;
static constexpr size_t MAX_STMTS = 64U;
static constexpr size_t MAX_REQS = 32U;
static constexpr size_t MAX_ARGS = 32U;
static constexpr size_t MAX_STATE_WORDS = 256U;
static constexpr size_t MAX_BLOCK_IN = 2048U;
static constexpr size_t MAX_SPANS = 64U;
static constexpr size_t MAX_DIAGS = 64U;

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
        digits[at] = (uint8_t)((uint64_t)'0' + rest % 10ULL);
        rest /= 10ULL;
    } while (rest != 0ULL);
    put_text(out, digits[at..]);
}

static void put_bool(struct Output *out, bool v) {
    put(out, v ? (uint8_t)'1' : (uint8_t)'0');
}

static void skip_ws(const uint8_t[_Slice] file, size_t *at) {
    while (*at < file.len &&
           (file[*at] == (uint8_t)' ' || file[*at] == (uint8_t)'\n' || file[*at] == (uint8_t)'\r')) {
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

static struct LockLocalDesc read_local(const uint8_t[_Slice] file, size_t *at) {
    struct LockLocalDesc l = {};
    l.has_type = read_u64(file, at) != 0ULL;
    l.type_kind = (enum LockTypeKind)read_u64(file, at);
    l.is_array_view = read_u64(file, at) != 0ULL;
    l.is_guard = read_u64(file, at) != 0ULL;
    l.contains_ref = read_u64(file, at) != 0ULL;
    l.reaches_dtor = read_u64(file, at) != 0ULL;
    l.has_inner = read_u64(file, at) != 0ULL;
    l.inner_kind = (enum LockTypeKind)read_u64(file, at);
    l.inner_record_id = (uint32_t)read_u64(file, at);
    return l;
}

static struct LockPlaceDesc read_place(const uint8_t[_Slice] file, size_t *at) {
    struct LockPlaceDesc p = {};
    p.local = (uint32_t)read_u64(file, at);
    p.field_depth = (uint8_t)read_u64(file, at);
    p.has_deref = read_u64(file, at) != 0ULL;
    p.has_index = read_u64(file, at) != 0ULL;
    p.has_ref_path = read_u64(file, at) != 0ULL;
    return p;
}

static struct LockStepDesc read_step(const uint8_t[_Slice] file, size_t *at) {
    struct LockStepDesc s = {};
    s.kind = (enum LockStepKind)read_u64(file, at);
    s.before = (size_t)read_u64(file, at);
    s.local = (uint32_t)read_u64(file, at);
    s.mutex_bit = (uint32_t)read_u64(file, at);
    s.span_id = (uint32_t)read_u64(file, at);
    return s;
}

static struct LockCallArgDesc read_arg(const uint8_t[_Slice] file, size_t *at) {
    struct LockCallArgDesc a = {};
    a.call_local = (uint32_t)read_u64(file, at);
    a.ref_local = (uint32_t)read_u64(file, at);
    a.stores_ref = read_u64(file, at) != 0ULL;
    a.is_noescape_ptr = read_u64(file, at) != 0ULL;
    return a;
}

static struct LockStmtDesc read_stmt(const uint8_t[_Slice] file, size_t *at) {
    struct LockStmtDesc s = {};
    s.kind = (enum LockStmtKind)read_u64(file, at);
    s.dst = read_place(file, at);
    s.src = read_place(file, at);
    s.is_mut = read_u64(file, at) != 0ULL;
    s.ref_kind = (enum LockRefKind)read_u64(file, at);
    s.drop_phase = (enum LockDropPhase)read_u64(file, at);
    s.span_id = (uint32_t)read_u64(file, at);
    s.req_start = (size_t)read_u64(file, at);
    s.req_count = (size_t)read_u64(file, at);
    s.arg_start = (size_t)read_u64(file, at);
    s.arg_count = (size_t)read_u64(file, at);
    return s;
}

static struct LockBlockDesc read_block(const uint8_t[_Slice] file, size_t *at) {
    struct LockBlockDesc b = {};
    b.stmt_start = (size_t)read_u64(file, at);
    b.stmt_count = (size_t)read_u64(file, at);
    b.step_start = (size_t)read_u64(file, at);
    b.step_count = (size_t)read_u64(file, at);
    b.term_kind = (enum LockTermKind)read_u64(file, at);
    b.target = (uint32_t)read_u64(file, at);
    b.false_target = (uint32_t)read_u64(file, at);
    b.term_span_id = (uint32_t)read_u64(file, at);
    return b;
}

static void put_diag(struct Output *out, struct LockDiagEvent ev) {
    put_u64(out, (uint64_t)ev.kind);
    put(out, (uint8_t)':');
    put_u64(out, (uint64_t)ev.site_kind);
    put(out, (uint8_t)':');
    put_u64(out, (uint64_t)ev.span_id);
    put(out, (uint8_t)':');
    put_u64(out, (uint64_t)ev.block_idx);
    put(out, (uint8_t)':');
    put_u64(out, (uint64_t)ev.site_idx);
}

static int run_trap(const uint8_t[_Slice] name) {
    sc_print("past ");
    if (same_word(name, "set_has_oob")) {
        const uint64_t set[1] = { 1ULL };
        sc_print_u64(lock_set_has(set[..1], 64U) ? 1ULL : 0ULL);
        return 5;
    }
    if (same_word(name, "set_add_oob")) {
        uint64_t set[1] = { 0ULL };
        lock_set_add(set[..1], 128U);
        sc_print_u64(set[0]);
        return 6;
    }
    if (same_word(name, "compute_held_short_held")) {
        const uint64_t entry[2] = { 1ULL, 2ULL };
        const uint64_t state[8] = {};
        uint64_t held[1] = {};
        lock_compute_held(2U, 0U, entry[..2], state[..8], LOCK_SET_MUST, held[..1]);
        sc_print_u64(held[0]);
        return 7;
    }
    if (same_word(name, "join_short_from")) {
        uint64_t into[4] = { 1ULL, 0ULL, 0ULL, 0ULL };
        const uint64_t from[3] = { 1ULL, 0ULL, 0ULL };
        sc_print_u64(lock_join_state(1U, into[..4], from[..3]) ? 1ULL : 0ULL);
        return 8;
    }
    if (same_word(name, "prepare_short_exposed")) {
        const struct LockLocalDesc locals[2] = {
            { .has_type = true, .type_kind = LOCK_TY_STRUCT, .is_guard = true },
            { .has_type = true, .type_kind = LOCK_TY_PTR, .contains_ref = true },
        };
        const struct LockStmtDesc stmts[1] = {};
        uint32_t tracked[2] = {};
        uint8_t exposed[1] = {};
        sc_print_u64((uint64_t)lock_prepare_locals(locals[..2], stmts[..0], tracked[..2], exposed[..1]));
        return 9;
    }
    if (same_word(name, "step_short_reported")) {
        const struct LockLocalDesc locals[1] = {};
        const uint32_t tracked[1] = {};
        const uint8_t exposed[1] = {};
        const uint64_t entry[1] = { 0ULL };
        const struct LockBlockDesc blocks[1] = {};
        const struct LockStepDesc steps[1] = {};
        const struct LockStmtDesc stmts[1] = {};
        const uint32_t reqs[1] = {};
        const struct LockCallArgDesc args[1] = {};
        const struct LockFuncDesc fn = {
            .words = 1U,
            .tracked_count = 0U,
            .locals = locals[..0],
            .tracked = tracked[..0],
            .exposed = exposed[..0],
            .entry = entry[..1],
            .blocks = blocks[..0],
            .steps = steps[..0],
            .stmts = stmts[..0],
            .req_locks = reqs[..0],
            .call_args = args[..0],
        };
        uint64_t state[4] = {};
        uint64_t held[1] = {};
        uint64_t lent[2] = {};
        uint64_t block_in[4] = {};
        uint8_t reached[1] = {};
        uint32_t work[1] = {};
        uint8_t waits[1] = {};
        uint8_t reported[1] = {};
        struct LockDiagEvent diags[2] = {};
        struct LockScratch sc = {
            .state = state[..4],
            .held = held[..1],
            .lent = lent[..2],
            .block_in = block_in[..4],
            .reached = reached[..1],
            .work = work[..1],
            .waits = waits[..1],
            .reported_span = reported[..1],
            .diags = diags[..2],
            .diag_count = 0U,
            .report = true,
        };
        const struct LockStepDesc step = {
            .kind = LOCK_STEP_NEED,
            .before = 0U,
            .local = LOCK_UNTRACKED,
            .mutex_bit = 0U,
            .span_id = 1U,
        };
        lock_transfer_step(&fn, &sc, step, 0U, 0U);
        sc_print_u64((uint64_t)sc.diag_count);
        return 10;
    }
    if (same_word(name, "step_short_diags")) {
        const struct LockLocalDesc locals[1] = {};
        const uint32_t tracked[1] = {};
        const uint8_t exposed[1] = {};
        const uint64_t entry[1] = { 0ULL };
        const struct LockBlockDesc blocks[1] = {};
        const struct LockStepDesc steps[1] = {};
        const struct LockStmtDesc stmts[1] = {};
        const uint32_t reqs[1] = {};
        const struct LockCallArgDesc args[1] = {};
        const struct LockFuncDesc fn = {
            .words = 1U,
            .tracked_count = 0U,
            .locals = locals[..0],
            .tracked = tracked[..0],
            .exposed = exposed[..0],
            .entry = entry[..1],
            .blocks = blocks[..0],
            .steps = steps[..0],
            .stmts = stmts[..0],
            .req_locks = reqs[..0],
            .call_args = args[..0],
        };
        uint64_t state[4] = {};
        uint64_t held[1] = {};
        uint64_t lent[2] = {};
        uint64_t block_in[4] = {};
        uint8_t reached[1] = {};
        uint32_t work[1] = {};
        uint8_t waits[1] = {};
        uint8_t reported[1] = {};
        struct LockDiagEvent diags[1] = {};
        struct LockScratch sc = {
            .state = state[..4],
            .held = held[..1],
            .lent = lent[..2],
            .block_in = block_in[..4],
            .reached = reached[..1],
            .work = work[..1],
            .waits = waits[..1],
            .reported_span = reported[..1],
            .diags = diags[..0],
            .diag_count = 0U,
            .report = true,
        };
        const struct LockStepDesc step = {
            .kind = LOCK_STEP_NEED,
            .before = 0U,
            .local = LOCK_UNTRACKED,
            .mutex_bit = 0U,
            .span_id = 0U,
        };
        lock_transfer_step(&fn, &sc, step, 0U, 0U);
        sc_print_u64((uint64_t)sc.diag_count);
        return 11;
    }
    if (same_word(name, "solve_short_block_in")) {
        const struct LockLocalDesc locals[1] = {};
        const uint32_t tracked[1] = {};
        const uint8_t exposed[1] = {};
        const uint64_t entry[1] = { 0ULL };
        const struct LockBlockDesc blocks[2] = {
            { .term_kind = LOCK_TERM_GOTO, .target = 1U, .false_target = LOCK_UNTRACKED },
            { .term_kind = LOCK_TERM_RETURN, .target = LOCK_UNTRACKED, .false_target = LOCK_UNTRACKED },
        };
        const struct LockStepDesc steps[1] = {};
        const struct LockStmtDesc stmts[1] = {};
        const uint32_t reqs[1] = {};
        const struct LockCallArgDesc args[1] = {};
        const struct LockFuncDesc fn = {
            .words = 1U,
            .tracked_count = 0U,
            .locals = locals[..0],
            .tracked = tracked[..0],
            .exposed = exposed[..0],
            .entry = entry[..1],
            .blocks = blocks[..2],
            .steps = steps[..0],
            .stmts = stmts[..0],
            .req_locks = reqs[..0],
            .call_args = args[..0],
        };
        uint64_t state[4] = {};
        uint64_t held[1] = {};
        uint64_t lent[2] = {};
        uint64_t block_in[7] = {};
        uint8_t reached[2] = {};
        uint32_t work[2] = {};
        uint8_t waits[2] = {};
        uint8_t reported[1] = {};
        struct LockDiagEvent diags[1] = {};
        struct LockScratch sc = {
            .state = state[..4],
            .held = held[..1],
            .lent = lent[..2],
            .block_in = block_in[..7],
            .reached = reached[..2],
            .work = work[..2],
            .waits = waits[..2],
            .reported_span = reported[..0],
            .diags = diags[..0],
            .diag_count = 0U,
            .report = false,
        };
        sc_print_u64((uint64_t)lock_solve_func(&fn, &sc, false));
        return 12;
    }
    return 13;
}

int main(int argc, char *argv[]) {
    if (argc < 2) return 2;
    if (argc > 2) return run_trap(sc_bytes(argv[2]));

    int fd = sc_open_read(argv[1]);
    if (fd < 0) return 3;
    uint8_t buf[MAX_FILE] = {};
    int64_t got = sc_read_fd(fd, &buf[0], sizeof(buf));
    if (sc_close_fd(fd) != 0 || got <= 0 || (size_t)got >= sizeof(buf)) return 4;
    const uint8_t[_Slice] file = buf[..(size_t)got];
    struct Output out = {};
    size_t at = 0U;

    while (true) {
        skip_ws(file, &at);
        if (at >= file.len) break;
        const uint8_t tag = file[at];
        ++at;

        if (tag == (uint8_t)'B') {
            const size_t words = (size_t)read_u64(file, &at);
            uint64_t set[MAX_WORDS] = {};
            for (size_t w = 0U; w < words; ++w) set[w] = read_u64(file, &at);
            const uint32_t bit_add = (uint32_t)read_u64(file, &at);
            const uint32_t bit_rem = (uint32_t)read_u64(file, &at);
            const uint32_t bit_q1 = (uint32_t)read_u64(file, &at);
            const uint32_t bit_q2 = (uint32_t)read_u64(file, &at);
            lock_set_add(set[..words], bit_add);
            const bool h1 = lock_set_has(set[..words], bit_q1);
            lock_set_remove(set[..words], bit_rem);
            const bool h2 = lock_set_has(set[..words], bit_q2);
            put_bool(&out, h1);
            put(&out, (uint8_t)' ');
            put_bool(&out, h2);
            for (size_t w = 0U; w < words; ++w) {
                put(&out, (uint8_t)' ');
                put_u64(&out, set[w]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'H') {
            const size_t words = (size_t)read_u64(file, &at);
            const uint32_t tracked_count = (uint32_t)read_u64(file, &at);
            const enum LockSetKind set_kind = (enum LockSetKind)read_u64(file, &at);
            const size_t state_words = (1U + (size_t)tracked_count) * 4U * words;
            uint64_t entry[MAX_WORDS] = {};
            uint64_t state[MAX_STATE_WORDS] = {};
            uint64_t held[MAX_WORDS] = {};
            for (size_t w = 0U; w < words; ++w) entry[w] = read_u64(file, &at);
            for (size_t w = 0U; w < state_words; ++w) state[w] = read_u64(file, &at);
            lock_compute_held(words, tracked_count, entry[..words], state[..state_words],
                              set_kind, held[..words]);
            for (size_t w = 0U; w < words; ++w) {
                if (w > 0U) put(&out, (uint8_t)' ');
                put_u64(&out, held[w]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'J') {
            const size_t words = (size_t)read_u64(file, &at);
            const size_t state_words = (size_t)read_u64(file, &at);
            uint64_t into[MAX_STATE_WORDS] = {};
            uint64_t from[MAX_STATE_WORDS] = {};
            for (size_t w = 0U; w < state_words; ++w) into[w] = read_u64(file, &at);
            for (size_t w = 0U; w < state_words; ++w) from[w] = read_u64(file, &at);
            const bool ch = lock_join_state(words, into[..state_words], from[..state_words]);
            put_bool(&out, ch);
            for (size_t w = 0U; w < state_words; ++w) {
                put(&out, (uint8_t)' ');
                put_u64(&out, into[w]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'W') {
            const struct LockPlaceDesc p = read_place(file, &at);
            put_bool(&out, lock_place_is_whole(p));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'M') {
            const struct LockLocalDesc local = read_local(file, &at);
            const bool has_val = read_u64(file, &at) != 0ULL;
            const struct LockLocalDesc val = read_local(file, &at);
            put_bool(&out, lock_may_hold(local, has_val, val));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'P') {
            const size_t n_locals = (size_t)read_u64(file, &at);
            const size_t n_stmts = (size_t)read_u64(file, &at);
            struct LockLocalDesc locals[MAX_LOCALS] = {};
            struct LockStmtDesc stmts[MAX_STMTS] = {};
            uint32_t tracked[MAX_LOCALS] = {};
            uint8_t exposed[MAX_LOCALS] = {};
            for (size_t i = 0U; i < n_locals; ++i) locals[i] = read_local(file, &at);
            for (size_t i = 0U; i < n_stmts; ++i) stmts[i] = read_stmt(file, &at);
            const uint32_t tc = lock_prepare_locals(
                locals[..n_locals], stmts[..n_stmts], tracked[..n_locals], exposed[..n_locals]);
            put_u64(&out, (uint64_t)tc);
            for (size_t i = 0U; i < n_locals; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)tracked[i]);
            }
            for (uint32_t r = 0U; r < tc; ++r) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)exposed[(size_t)r]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'E' || tag == (uint8_t)'T' || tag == (uint8_t)'K' || tag == (uint8_t)'S') {
            const size_t words = (size_t)read_u64(file, &at);
            const size_t n_locals = (size_t)read_u64(file, &at);
            const size_t n_blocks = (size_t)read_u64(file, &at);
            const size_t n_steps = (size_t)read_u64(file, &at);
            const size_t n_stmts = (size_t)read_u64(file, &at);
            const size_t n_reqs = (size_t)read_u64(file, &at);
            const size_t n_args = (size_t)read_u64(file, &at);
            const size_t n_spans = (size_t)read_u64(file, &at);
            const bool report = read_u64(file, &at) != 0ULL;

            uint64_t entry[MAX_WORDS] = {};
            struct LockLocalDesc locals[MAX_LOCALS] = {};
            struct LockBlockDesc blocks[MAX_BLOCKS] = {};
            struct LockStepDesc steps[MAX_STEPS] = {};
            struct LockStmtDesc stmts[MAX_STMTS] = {};
            uint32_t reqs[MAX_REQS] = {};
            struct LockCallArgDesc args[MAX_ARGS] = {};
            uint32_t tracked[MAX_LOCALS] = {};
            uint8_t exposed[MAX_LOCALS] = {};

            for (size_t w = 0U; w < words; ++w) entry[w] = read_u64(file, &at);
            for (size_t i = 0U; i < n_locals; ++i) locals[i] = read_local(file, &at);
            for (size_t i = 0U; i < n_blocks; ++i) blocks[i] = read_block(file, &at);
            for (size_t i = 0U; i < n_steps; ++i) steps[i] = read_step(file, &at);
            for (size_t i = 0U; i < n_stmts; ++i) stmts[i] = read_stmt(file, &at);
            for (size_t i = 0U; i < n_reqs; ++i) reqs[i] = (uint32_t)read_u64(file, &at);
            for (size_t i = 0U; i < n_args; ++i) args[i] = read_arg(file, &at);

            const uint32_t tc = lock_prepare_locals(
                locals[..n_locals], stmts[..n_stmts], tracked[..n_locals], exposed[..n_locals]);
            const size_t state_words = (1U + (size_t)tc) * 4U * words;
            const size_t block_in_words = n_blocks * state_words;

            const struct LockFuncDesc fn = {
                .words = words,
                .tracked_count = tc,
                .locals = locals[..n_locals],
                .tracked = tracked[..n_locals],
                .exposed = exposed[..(size_t)tc],
                .entry = entry[..words],
                .blocks = blocks[..n_blocks],
                .steps = steps[..n_steps],
                .stmts = stmts[..n_stmts],
                .req_locks = reqs[..n_reqs],
                .call_args = args[..n_args],
            };

            uint64_t state[MAX_STATE_WORDS] = {};
            if (tag == (uint8_t)'E' || tag == (uint8_t)'T' || tag == (uint8_t)'K') {
                for (size_t w = 0U; w < state_words; ++w) state[w] = read_u64(file, &at);
            }
            uint64_t held[MAX_WORDS] = {};
            uint64_t lent[2U * MAX_WORDS] = {};
            uint64_t block_in[MAX_BLOCK_IN] = {};
            uint8_t reached[MAX_BLOCKS] = {};
            uint32_t work[MAX_BLOCKS] = {};
            uint8_t waits[MAX_BLOCKS] = {};
            uint8_t reported[MAX_SPANS] = {};
            struct LockDiagEvent diags[MAX_DIAGS] = {};
            struct LockScratch sc = {
                .state = state[..state_words],
                .held = held[..words],
                .lent = lent[..(2U * words)],
                .block_in = block_in[..block_in_words],
                .reached = reached[..n_blocks],
                .work = work[..n_blocks],
                .waits = waits[..n_blocks],
                .reported_span = reported[..n_spans],
                .diags = diags[..MAX_DIAGS],
                .diag_count = 0U,
                .report = report,
            };

            if (tag == (uint8_t)'E') {
                const struct LockStepDesc step = read_step(file, &at);
                lock_transfer_step(&fn, &sc, step, 0U, 0U);
                const size_t dc = sc.diag_count;
                put_u64(&out, (uint64_t)dc);
                for (size_t i = 0U; i < dc; ++i) {
                    put(&out, (uint8_t)' ');
                    put_diag(&out, diags[i]);
                }
                for (size_t w = 0U; w < state_words; ++w) {
                    put(&out, (uint8_t)' ');
                    put_u64(&out, state[w]);
                }
                put(&out, (uint8_t)'\n');
            } else if (tag == (uint8_t)'T') {
                const struct LockStmtDesc stmt = read_stmt(file, &at);
                lock_transfer_stmt(&fn, &sc, stmt, 0U, 0U);
                const size_t dc = sc.diag_count;
                put_u64(&out, (uint64_t)dc);
                for (size_t i = 0U; i < dc; ++i) {
                    put(&out, (uint8_t)' ');
                    put_diag(&out, diags[i]);
                }
                for (size_t w = 0U; w < state_words; ++w) {
                    put(&out, (uint8_t)' ');
                    put_u64(&out, state[w]);
                }
                put(&out, (uint8_t)'\n');
            } else if (tag == (uint8_t)'K') {
                const uint32_t bidx = (uint32_t)read_u64(file, &at);
                lock_transfer_block(&fn, &sc, bidx);
                const size_t dc = sc.diag_count;
                put_u64(&out, (uint64_t)dc);
                for (size_t i = 0U; i < dc; ++i) {
                    put(&out, (uint8_t)' ');
                    put_diag(&out, diags[i]);
                }
                for (size_t w = 0U; w < state_words; ++w) {
                    put(&out, (uint8_t)' ');
                    put_u64(&out, state[w]);
                }
                put(&out, (uint8_t)'\n');
            } else {
                const size_t emitted = lock_solve_func(&fn, &sc, report);
                put_u64(&out, (uint64_t)emitted);
                for (size_t i = 0U; i < emitted; ++i) {
                    put(&out, (uint8_t)' ');
                    put_diag(&out, diags[i]);
                }
                for (size_t b = 0U; b < n_blocks; ++b) {
                    put(&out, (uint8_t)' ');
                    put_u64(&out, (uint64_t)reached[b]);
                }
                for (size_t w = 0U; w < block_in_words; ++w) {
                    put(&out, (uint8_t)' ');
                    put_u64(&out, block_in[w]);
                }
                put(&out, (uint8_t)'\n');
            }
        } else {
            return 14;
        }
    }
    flush(&out);
    return 0;
}

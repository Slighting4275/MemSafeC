/*
 * Runs src/check/flowck.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1] exercising all 7 exported functions:
 *   J: flow_join
 *   I: flow_initial_null_state
 *   W: flow_whole_local
 *   L: flow_local_forgets_tag
 *   F: flow_forget_pointer_tags
 *   T: flow_transfer_block
 *   S: flow_solve_func
 *
 * With a second argument (8 OOB slice-trap probes), prints "past " and
 * executes a deliberate out-of-bounds slice access inside flowck.sc that must
 * trap identically on both backends.
 */
#include "check/flowck.sc"

static constexpr size_t MAX_FILE = 524288U;
static constexpr size_t MAX_LOCALS = 128U;
static constexpr size_t MAX_BLOCKS = 128U;
static constexpr size_t MAX_PREDS = 256U;
static constexpr size_t MAX_STMTS = 256U;
static constexpr size_t MAX_SLOTS = 1024U;
static constexpr size_t MAX_DIAGS = 256U;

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

static struct FlowSlot read_slot(const uint8_t[_Slice] file, size_t *at) {
    struct FlowSlot s = {};
    s.null_st = (enum FlowNullState)read_u64(file, at);
    s.has_tag = read_u64(file, at) != 0ULL;
    s.tag_unreachable = read_u64(file, at) != 0ULL;
    s.known_tag = (int64_t)read_u64(file, at);
    return s;
}

static void put_slot(struct Output *out, struct FlowSlot s) {
    put_u64(out, (uint64_t)s.null_st);
    put(out, (uint8_t)' ');
    put_bool(out, s.has_tag);
    put(out, (uint8_t)' ');
    put_bool(out, s.tag_unreachable);
    put(out, (uint8_t)' ');
    put_u64(out, (uint64_t)s.known_tag);
}

static struct FlowLocalDesc read_local(const uint8_t[_Slice] file, size_t *at) {
    struct FlowLocalDesc d = {};
    d.has_type = read_u64(file, at) != 0ULL;
    d.type_kind = (enum FlowTypeKind)read_u64(file, at);
    d.ptr_is_nullable = read_u64(file, at) != 0ULL;
    d.ptr_has_inner = read_u64(file, at) != 0ULL;
    d.ptr_inner_is_const = read_u64(file, at) != 0ULL;
    d.ptr_inner_is_interior_mutable = read_u64(file, at) != 0ULL;
    return d;
}

static struct FlowPlaceDesc read_place(const uint8_t[_Slice] file, size_t *at) {
    struct FlowPlaceDesc p = {};
    p.local = (uint32_t)read_u64(file, at);
    p.field_depth = (uint8_t)read_u64(file, at);
    p.has_deref = read_u64(file, at) != 0ULL;
    p.has_index = read_u64(file, at) != 0ULL;
    return p;
}

static struct FlowStmtDesc read_stmt(const uint8_t[_Slice] file, size_t *at) {
    struct FlowStmtDesc s = {};
    s.kind = (enum FlowStmtKind)read_u64(file, at);
    s.dst = read_place(file, at);
    s.src = read_place(file, at);
    s.is_mut = read_u64(file, at) != 0ULL;
    s.in_unsafe = read_u64(file, at) != 0ULL;
    s.tag_val = (int64_t)read_u64(file, at);
    return s;
}

static int run_trap(const uint8_t[_Slice] name) {
    sc_print("past ");
    if (same_word(name, "forget_short_st")) {
        const struct FlowLocalDesc locals[2] = {
            { .has_type = true, .type_kind = FLOW_TY_PRIM },
            { .has_type = true, .type_kind = FLOW_TY_PTR, .ptr_has_inner = true, .ptr_inner_is_const = false },
        };
        struct FlowSlot st[1] = { { .null_st = FLOW_NULL_NONNULL, .has_tag = true } };
        flow_forget_pointer_tags(locals[..2], st[..1]);
        sc_print_u64(st[0].has_tag ? 1ULL : 0ULL);
        return 5;
    }
    if (same_word(name, "transfer_short_stmts")) {
        const struct FlowLocalDesc locals[1] = {
            { .has_type = true, .type_kind = FLOW_TY_PTR, .ptr_is_nullable = true },
        };
        const struct FlowStmtDesc stmts[1] = {
            { .kind = FLOW_MIR_ASSUME_NONNULL, .src = { .local = 0U } },
        };
        struct FlowSlot st[1] = { { .null_st = FLOW_NULL_NULLABLE } };
        struct FlowDiagEvent diags[1] = {};
        sc_print_u64((uint64_t)flow_transfer_block(locals[..1], stmts[..1], 0U, 2U, 0U, st[..1], false, diags[..1], 0U));
        return 6;
    }
    if (same_word(name, "transfer_short_st")) {
        const struct FlowLocalDesc locals[2] = {
            { .has_type = true, .type_kind = FLOW_TY_PTR, .ptr_is_nullable = true },
            { .has_type = true, .type_kind = FLOW_TY_PTR, .ptr_is_nullable = true },
        };
        const struct FlowStmtDesc stmts[1] = {
            { .kind = FLOW_MIR_ASSUME_NONNULL, .src = { .local = 1U } },
        };
        struct FlowSlot st[1] = { { .null_st = FLOW_NULL_NULLABLE } };
        struct FlowDiagEvent diags[1] = {};
        sc_print_u64((uint64_t)flow_transfer_block(locals[..2], stmts[..1], 0U, 1U, 0U, st[..1], false, diags[..1], 0U));
        return 7;
    }
    if (same_word(name, "transfer_short_diags")) {
        const struct FlowLocalDesc locals[1] = {
            { .has_type = true, .type_kind = FLOW_TY_PTR, .ptr_is_nullable = true },
        };
        const struct FlowStmtDesc stmts[1] = {
            { .kind = FLOW_MIR_NULL_CHECK, .src = { .local = 0U } },
        };
        struct FlowSlot st[1] = { { .null_st = FLOW_NULL_NULLABLE } };
        struct FlowDiagEvent diags[1] = {};
        sc_print_u64((uint64_t)flow_transfer_block(locals[..1], stmts[..1], 0U, 1U, 0U, st[..1], true, diags[..0], 0U));
        return 8;
    }
    if (same_word(name, "solve_short_in_st")) {
        const struct FlowLocalDesc locals[2] = {
            { .has_type = true, .type_kind = FLOW_TY_PRIM },
            { .has_type = true, .type_kind = FLOW_TY_PRIM },
        };
        const struct FlowBlockDesc blocks[2] = {
            { .stmt_start = 0U, .stmt_count = 0U, .pred_start = 0U, .pred_count = 0U },
            { .stmt_start = 0U, .stmt_count = 0U, .pred_start = 0U, .pred_count = 1U },
        };
        const uint32_t preds[1] = { 0U };
        const struct FlowStmtDesc stmts[1] = {};
        struct FlowSlot in_st[3] = {};
        struct FlowSlot out_st[4] = {};
        struct FlowSlot tmp[2] = {};
        struct FlowDiagEvent diags[1] = {};
        sc_print_u64((uint64_t)flow_solve_func(
            locals[..2], blocks[..2], preds[..1], stmts[..0],
            in_st[..3], out_st[..4], tmp[..2], false, diags[..0]));
        return 9;
    }
    if (same_word(name, "solve_short_out_st")) {
        const struct FlowLocalDesc locals[2] = {
            { .has_type = true, .type_kind = FLOW_TY_PRIM },
            { .has_type = true, .type_kind = FLOW_TY_PRIM },
        };
        const struct FlowBlockDesc blocks[2] = {
            { .stmt_start = 0U, .stmt_count = 0U, .pred_start = 0U, .pred_count = 0U },
            { .stmt_start = 0U, .stmt_count = 0U, .pred_start = 0U, .pred_count = 1U },
        };
        const uint32_t preds[1] = { 0U };
        const struct FlowStmtDesc stmts[1] = {};
        struct FlowSlot in_st[4] = {};
        struct FlowSlot out_st[3] = {};
        struct FlowSlot tmp[2] = {};
        struct FlowDiagEvent diags[1] = {};
        sc_print_u64((uint64_t)flow_solve_func(
            locals[..2], blocks[..2], preds[..1], stmts[..0],
            in_st[..4], out_st[..3], tmp[..2], false, diags[..0]));
        return 10;
    }
    if (same_word(name, "solve_short_preds")) {
        const struct FlowLocalDesc locals[1] = {
            { .has_type = true, .type_kind = FLOW_TY_PRIM },
        };
        const struct FlowBlockDesc blocks[2] = {
            { .stmt_start = 0U, .stmt_count = 0U, .pred_start = 0U, .pred_count = 0U },
            { .stmt_start = 0U, .stmt_count = 0U, .pred_start = 0U, .pred_count = 2U },
        };
        const uint32_t preds[1] = { 0U };
        const struct FlowStmtDesc stmts[1] = {};
        struct FlowSlot in_st[2] = {};
        struct FlowSlot out_st[2] = {};
        struct FlowSlot tmp[1] = {};
        struct FlowDiagEvent diags[1] = {};
        sc_print_u64((uint64_t)flow_solve_func(
            locals[..1], blocks[..2], preds[..1], stmts[..0],
            in_st[..2], out_st[..2], tmp[..1], false, diags[..0]));
        return 11;
    }
    if (same_word(name, "solve_short_diags")) {
        const struct FlowLocalDesc locals[1] = {
            { .has_type = true, .type_kind = FLOW_TY_PTR, .ptr_is_nullable = true },
        };
        const struct FlowBlockDesc blocks[1] = {
            { .stmt_start = 0U, .stmt_count = 2U, .pred_start = 0U, .pred_count = 0U },
        };
        const uint32_t preds[1] = {};
        const struct FlowStmtDesc stmts[2] = {
            { .kind = FLOW_MIR_NULL_CHECK, .src = { .local = 0U } },
            { .kind = FLOW_MIR_NONNULL_STORE, .src = { .local = 0U } },
        };
        struct FlowSlot in_st[1] = {};
        struct FlowSlot out_st[1] = {};
        struct FlowSlot tmp[1] = {};
        struct FlowDiagEvent diags[1] = {};
        sc_print_u64((uint64_t)flow_solve_func(
            locals[..1], blocks[..1], preds[..0], stmts[..2],
            in_st[..1], out_st[..1], tmp[..1], true, diags[..1]));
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
        if (tag == (uint8_t)'J') {
            const struct FlowSlot a = read_slot(file, &at);
            const struct FlowSlot b = read_slot(file, &at);
            put_slot(&out, flow_join(a, b));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'I') {
            const struct FlowLocalDesc d = read_local(file, &at);
            put_u64(&out, (uint64_t)flow_initial_null_state(d));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'W') {
            const size_t local_count = (size_t)read_u64(file, &at);
            const struct FlowPlaceDesc p = read_place(file, &at);
            put_bool(&out, flow_whole_local(local_count, p));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'L') {
            const struct FlowLocalDesc d = read_local(file, &at);
            put_bool(&out, flow_local_forgets_tag(d));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'F') {
            const size_t n = (size_t)read_u64(file, &at);
            struct FlowLocalDesc locals[MAX_LOCALS] = {};
            struct FlowSlot st[MAX_LOCALS] = {};
            for (size_t i = 0U; i < n; ++i) locals[i] = read_local(file, &at);
            for (size_t i = 0U; i < n; ++i) st[i] = read_slot(file, &at);
            flow_forget_pointer_tags(locals[..n], st[..n]);
            for (size_t i = 0U; i < n; ++i) {
                if (i > 0U) put(&out, (uint8_t)' ');
                put_slot(&out, st[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'T') {
            const size_t n_locals = (size_t)read_u64(file, &at);
            const size_t n_stmts = (size_t)read_u64(file, &at);
            const uint32_t block_idx = (uint32_t)read_u64(file, &at);
            const bool emit_diags = read_u64(file, &at) != 0ULL;
            struct FlowLocalDesc locals[MAX_LOCALS] = {};
            struct FlowSlot st[MAX_LOCALS] = {};
            struct FlowStmtDesc stmts[MAX_STMTS] = {};
            struct FlowDiagEvent diags[MAX_DIAGS] = {};
            for (size_t i = 0U; i < n_locals; ++i) locals[i] = read_local(file, &at);
            for (size_t i = 0U; i < n_locals; ++i) st[i] = read_slot(file, &at);
            for (size_t i = 0U; i < n_stmts; ++i) stmts[i] = read_stmt(file, &at);
            const size_t emitted = flow_transfer_block(
                locals[..n_locals], stmts[..n_stmts], 0U, n_stmts, block_idx,
                st[..n_locals], emit_diags, diags[..MAX_DIAGS], 0U);
            put_u64(&out, (uint64_t)emitted);
            for (size_t i = 0U; i < emitted; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)diags[i].kind);
                put(&out, (uint8_t)':');
                put_u64(&out, (uint64_t)diags[i].block_idx);
                put(&out, (uint8_t)':');
                put_u64(&out, (uint64_t)diags[i].stmt_idx);
            }
            for (size_t i = 0U; i < n_locals; ++i) {
                put(&out, (uint8_t)' ');
                put_slot(&out, st[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'S') {
            const size_t n_locals = (size_t)read_u64(file, &at);
            const size_t n_blocks = (size_t)read_u64(file, &at);
            const size_t n_preds = (size_t)read_u64(file, &at);
            const size_t n_stmts = (size_t)read_u64(file, &at);
            const bool emit_diags = read_u64(file, &at) != 0ULL;
            struct FlowLocalDesc locals[MAX_LOCALS] = {};
            struct FlowBlockDesc blocks[MAX_BLOCKS] = {};
            uint32_t preds[MAX_PREDS] = {};
            struct FlowStmtDesc stmts[MAX_STMTS] = {};
            struct FlowSlot in_st[MAX_SLOTS] = {};
            struct FlowSlot out_st[MAX_SLOTS] = {};
            struct FlowSlot tmp[MAX_LOCALS] = {};
            struct FlowDiagEvent diags[MAX_DIAGS] = {};
            for (size_t i = 0U; i < n_locals; ++i) locals[i] = read_local(file, &at);
            for (size_t i = 0U; i < n_blocks; ++i) {
                blocks[i].stmt_start = (size_t)read_u64(file, &at);
                blocks[i].stmt_count = (size_t)read_u64(file, &at);
                blocks[i].pred_start = (size_t)read_u64(file, &at);
                blocks[i].pred_count = (size_t)read_u64(file, &at);
            }
            for (size_t i = 0U; i < n_preds; ++i) preds[i] = (uint32_t)read_u64(file, &at);
            for (size_t i = 0U; i < n_stmts; ++i) stmts[i] = read_stmt(file, &at);
            const size_t total_slots = n_blocks * n_locals;
            const size_t emitted = flow_solve_func(
                locals[..n_locals], blocks[..n_blocks], preds[..n_preds], stmts[..n_stmts],
                in_st[..total_slots], out_st[..total_slots], tmp[..n_locals],
                emit_diags, diags[..MAX_DIAGS]);
            put_u64(&out, (uint64_t)emitted);
            for (size_t i = 0U; i < emitted; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)diags[i].kind);
                put(&out, (uint8_t)':');
                put_u64(&out, (uint64_t)diags[i].block_idx);
                put(&out, (uint8_t)':');
                put_u64(&out, (uint64_t)diags[i].stmt_idx);
            }
            for (size_t i = 0U; i < total_slots; ++i) {
                put(&out, (uint8_t)' ');
                put_slot(&out, out_st[i]);
            }
            put(&out, (uint8_t)'\n');
        } else {
            return 14;
        }
    }
    flush(&out);
    return 0;
}

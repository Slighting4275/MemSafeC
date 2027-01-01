/*
 * Runs src/sema/checks.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1]:
 *   E <len> <kind0 op0 ...>
 *   P <len> <kind is_arr is_arrow idx_int cstr elided has_argc has_bt bt_kind ...>
 *   I <cstr elided has_argc has_bt bt_kind base_eff idx_eff idx_int retain> <plen> <steps...>
 *   A <has_ov addr_calls lhs_eff rhs_eff> <plen> <steps...>
 *   C <has_ct ct has_it it param_cnt param_i arg_ty arg_i arg_cnt> <eff0 ...>
 *   X <p0 p1 len_arg arg_cnt> <args...>
 *   B <has_ec len_arg arg_cnt buf_cnt> <arg0 has_bi0 ...>
 *   R <op lk lbits lu lbp rk rbits ru rbp plk plbits plu plbp ck cbits cu cbp trap>
 *   N <op ok obits ou obp pok pobits pou pobp cik cibits ciu cibp csk csbits csu csbp trap>
 *
 * With a second argument ("effects_short_slice", "place_short_slice",
 * "holds_short_slice", "extent_short_slice", or "byte_call_short_slice"),
 * prints "past " and executes a deliberate out-of-bounds slice access inside
 * checks.sc that must trap identically on both backends.
 */
#include "sema/checks.sc"

static constexpr size_t MAX_FILE = 262144;
static constexpr size_t MAX_NODES = 128;
static constexpr size_t MAX_STEPS = 128;
static constexpr size_t MAX_ARGS = 128;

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

static void put_i64(struct Output *out, int64_t value) {
    if (value < 0) {
        put(out, (uint8_t)'-');
        put_u64(out, (uint64_t)(-(value + 1)) + 1ULL);
    } else {
        put_u64(out, (uint64_t)value);
    }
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

static int64_t read_i64(const uint8_t[_Slice] file, size_t *at) {
    skip_ws(file, at);
    bool neg = false;
    if (*at < file.len && file[*at] == (uint8_t)'-') {
        neg = true;
        ++*at;
    }
    const uint64_t mag = read_u64(file, at);
    return neg ? -(int64_t)mag : (int64_t)mag;
}

static bool same_word(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0U; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static struct CkIndexCheckDesc read_index_check(const uint8_t[_Slice] file, size_t *at) {
    return (struct CkIndexCheckDesc){
        .cstr_bytes = read_u64(file, at) != 0ULL,
        .bounds_elided = read_u64(file, at) != 0ULL,
        .has_crt_argc = read_u64(file, at) != 0ULL,
        .has_base_type = read_u64(file, at) != 0ULL,
        .base_type_kind = (enum CkTypeKind)read_u64(file, at),
    };
}

static struct CkPlaceStep read_place_step(const uint8_t[_Slice] file, size_t *at) {
    return (struct CkPlaceStep){
        .kind = (enum CkExprKind)read_u64(file, at),
        .is_array_param = read_u64(file, at) != 0ULL,
        .is_arrow = read_u64(file, at) != 0ULL,
        .index_is_int = read_u64(file, at) != 0ULL,
        .index_desc = read_index_check(file, at),
    };
}

static struct CkScalar read_scalar(const uint8_t[_Slice] file, size_t *at) {
    return (struct CkScalar){
        .kind = (enum CkScalarKind)read_u64(file, at),
        .bits = (uint32_t)read_u64(file, at),
        .is_u = read_u64(file, at) != 0ULL,
        .bit_precise = read_u64(file, at) != 0ULL,
    };
}

static void put_arith_plan(struct Output *out, struct CkArithPlan p) {
    put_u64(out, (uint64_t)p.type.kind);
    put(out, (uint8_t)' ');
    put_u64(out, (uint64_t)p.type.bits);
    put(out, (uint8_t)' ');
    put_bool(out, p.type.is_u);
    put(out, (uint8_t)' ');
    put_bool(out, p.type.bit_precise);
    put(out, (uint8_t)' ');
    put_u64(out, (uint64_t)p.check);
    put(out, (uint8_t)' ');
    put_bool(out, p.trap_overflow);
    put(out, (uint8_t)' ');
    put_bool(out, p.wraps);
}

static int reach_past(const uint8_t[_Slice] mode) {
    struct CkEffectNode nodes[1] = { { .kind = CK_EXPR_INT, .op = CK_TOK_EOF } };
    struct CkPlaceStep steps[1] = { { .kind = CK_EXPR_MEMBER, .is_arrow = false } };
    uint8_t eff[1] = { 0U };
    struct CkExtentArgDesc args[1] = {};
    struct CkExtentBufferPlan bufs[1] = { { .arg = 0U, .has_byte_index = true } };

    sc_print("past ");
    if (same_word(mode, "effects_short_slice")) {
        const bool r = ck_has_effects(nodes[..1], 2U);
        sc_print_u64(r ? 1ULL : 0ULL);
        return 5;
    }
    if (same_word(mode, "place_short_slice")) {
        const bool r = ck_is_fixed_place(steps[..1], 2U);
        sc_print_u64(r ? 1ULL : 0ULL);
        return 6;
    }
    if (same_word(mode, "holds_short_slice")) {
        const bool r = ck_call_holds_arg(CK_TY_SLICE, 0U, 3U, eff[..1]);
        sc_print_u64(r ? 1ULL : 0ULL);
        return 7;
    }
    if (same_word(mode, "extent_short_slice")) {
        const struct CkExtentPlan p = ck_extent_check(1, -1, 2, 3U, args[..1]);
        sc_print_u64((uint64_t)p.buffer_count);
        return 8;
    }
    if (same_word(mode, "byte_call_short_slice")) {
        const struct CkByteCallPlan p = ck_byte_call_plan(true, 2, 3U, 2U, bufs[..1]);
        sc_print_u64((uint64_t)p.step_count);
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
    struct CkEffectNode nodes[MAX_NODES] = {};
    struct CkPlaceStep steps[MAX_STEPS] = {};
    uint8_t eff[MAX_ARGS] = {};
    struct CkExtentArgDesc ext_args[MAX_ARGS] = {};
    struct CkExtentBufferPlan bufs[2] = {};
    size_t at = 0U;

    while (at < file.len) {
        skip_ws(file, &at);
        if (at >= file.len) break;
        const uint8_t op = file[at];
        ++at;
        if (op == (uint8_t)'E') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_NODES) return 11;
            for (size_t i = 0U; i < n; ++i) {
                nodes[i] = (struct CkEffectNode){
                    .kind = (enum CkExprKind)read_u64(file, &at),
                    .op = (enum CkTokKind)read_u64(file, &at),
                };
            }
            put_bool(&out, ck_has_effects(nodes[..n], n));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'P') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_STEPS) return 12;
            for (size_t i = 0U; i < n; ++i) steps[i] = read_place_step(file, &at);
            put_bool(&out, ck_is_fixed_place(steps[..n], n));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'I') {
            const struct CkIndexDesc d = {
                .check = read_index_check(file, &at),
                .base_has_effects = read_u64(file, &at) != 0ULL,
                .index_has_effects = read_u64(file, &at) != 0ULL,
                .index_is_int = read_u64(file, &at) != 0ULL,
            };
            const bool retain = read_u64(file, &at) != 0ULL;
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_STEPS) return 13;
            for (size_t i = 0U; i < n; ++i) steps[i] = read_place_step(file, &at);
            const struct CkIndexPlan p = ck_index_plan(d, steps[..n], n, retain);
            put_u64(&out, (uint64_t)p.kind);
            put(&out, (uint8_t)' ');
            put_bool(&out, p.check_bounds);
            put(&out, (uint8_t)' ');
            put_bool(&out, p.has_argv_count);
            put(&out, (uint8_t)' ');
            put_bool(&out, p.base_first);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'A') {
            const bool has_ov = read_u64(file, &at) != 0ULL;
            const bool addr_calls = read_u64(file, &at) != 0ULL;
            const bool lhs_eff = read_u64(file, &at) != 0ULL;
            const bool rhs_eff = read_u64(file, &at) != 0ULL;
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_STEPS) return 14;
            for (size_t i = 0U; i < n; ++i) steps[i] = read_place_step(file, &at);
            put_bool(&out, ck_assign_target_first(has_ov, addr_calls, lhs_eff));
            put(&out, (uint8_t)' ');
            put_bool(&out, ck_assign_value_first(lhs_eff, rhs_eff, steps[..n], n));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'C') {
            const struct CkCallDesc d = {
                .has_callee_type = read_u64(file, &at) != 0ULL,
                .callee_type_kind = (enum CkTypeKind)read_u64(file, &at),
                .has_inner_type = read_u64(file, &at) != 0ULL,
                .inner_type_kind = (enum CkTypeKind)read_u64(file, &at),
            };
            const size_t param_cnt = (size_t)read_u64(file, &at);
            const size_t param_i = (size_t)read_u64(file, &at);
            const enum CkTypeKind arg_ty = (enum CkTypeKind)read_u64(file, &at);
            const size_t arg_i = (size_t)read_u64(file, &at);
            const size_t arg_cnt = (size_t)read_u64(file, &at);
            if (arg_cnt > MAX_ARGS) return 15;
            for (size_t i = 0U; i < arg_cnt; ++i) eff[i] = (uint8_t)read_u64(file, &at);
            const struct CkCallPlan p = ck_call_plan(d);
            put_bool(&out, p.has_signature);
            put(&out, (uint8_t)' ');
            put_bool(&out, p.through_pointer);
            put(&out, (uint8_t)' ');
            put_bool(&out, ck_call_param(d, param_cnt, param_i));
            put(&out, (uint8_t)' ');
            put_bool(&out, ck_call_holds_arg(arg_ty, arg_i, arg_cnt, eff[..arg_cnt]));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'X') {
            const int8_t p0 = (int8_t)read_i64(file, &at);
            const int8_t p1 = (int8_t)read_i64(file, &at);
            const int8_t len_arg = (int8_t)read_i64(file, &at);
            const size_t arg_cnt = (size_t)read_u64(file, &at);
            if (arg_cnt > MAX_ARGS) return 16;
            for (size_t i = 0U; i < arg_cnt; ++i) {
                ext_args[i] = (struct CkExtentArgDesc){
                    .expr_kind = (enum CkExprKind)read_u64(file, &at),
                    .unary_op = (enum CkTokKind)read_u64(file, &at),
                    .has_operand = read_u64(file, &at) != 0ULL,
                    .operand_kind = (enum CkExprKind)read_u64(file, &at),
                    .has_base_type = read_u64(file, &at) != 0ULL,
                    .base_type_kind = (enum CkTypeKind)read_u64(file, &at),
                    .has_elem_type = read_u64(file, &at) != 0ULL,
                    .elem_type_kind = (enum CkTypeKind)read_u64(file, &at),
                    .elem_prim = (enum CkPrimKind)read_u64(file, &at),
                };
            }
            const struct CkExtentPlan ep = ck_extent_check(p0, p1, len_arg, arg_cnt, ext_args[..arg_cnt]);
            put_i64(&out, (int64_t)ep.length_arg);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)ep.buffer_count);
            for (size_t i = 0U; i < (size_t)ep.buffer_count; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)ep.buffers[i].arg);
                put(&out, (uint8_t)' ');
                put_bool(&out, ep.buffers[i].has_byte_index);
            }
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'B') {
            const bool has_ec = read_u64(file, &at) != 0ULL;
            const int8_t len_arg = (int8_t)read_i64(file, &at);
            const size_t arg_cnt = (size_t)read_u64(file, &at);
            const size_t buf_cnt = (size_t)read_u64(file, &at);
            if (buf_cnt > 2U) return 17;
            for (size_t i = 0U; i < buf_cnt; ++i) {
                bufs[i] = (struct CkExtentBufferPlan){
                    .arg = (size_t)read_u64(file, &at),
                    .has_byte_index = read_u64(file, &at) != 0ULL,
                };
            }
            const struct CkByteCallPlan bp = ck_byte_call_plan(has_ec, len_arg, arg_cnt, buf_cnt, bufs[..buf_cnt]);
            put_u64(&out, (uint64_t)bp.step_count);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)bp.length_arg);
            for (size_t i = 0U; i < 3U; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)bp.index_bufs[i]);
            }
            for (size_t i = 0U; i < bp.step_count; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)bp.steps[i].arg);
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)bp.steps[i].index_buf);
                put(&out, (uint8_t)' ');
                put_bool(&out, bp.steps[i].check_extent);
            }
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'R') {
            const enum CkTokKind tok = (enum CkTokKind)read_u64(file, &at);
            const struct CkScalar lhs = read_scalar(file, &at);
            const struct CkScalar rhs = read_scalar(file, &at);
            const struct CkScalar plhs = read_scalar(file, &at);
            const struct CkScalar comm = read_scalar(file, &at);
            const bool trap = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)ck_arith_check(tok));
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)ck_arith_base_op(tok));
            put(&out, (uint8_t)' ');
            put_bool(&out, ck_arith_traps(lhs, trap));
            put(&out, (uint8_t)' ');
            put_arith_plan(&out, ck_arith_plan(tok, lhs, rhs, plhs, comm, trap));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'N') {
            const enum CkTokKind tok = (enum CkTokKind)read_u64(file, &at);
            const struct CkScalar operand = read_scalar(file, &at);
            const struct CkScalar pop = read_scalar(file, &at);
            const struct CkScalar comm_int = read_scalar(file, &at);
            const struct CkScalar comm_self = read_scalar(file, &at);
            const bool trap = read_u64(file, &at) != 0ULL;
            put_arith_plan(&out, ck_arith_plan_incdec(tok, operand, pop, comm_int, trap));
            put(&out, (uint8_t)' ');
            put_arith_plan(&out, ck_arith_plan_negate(pop, comm_self, trap));
            put(&out, (uint8_t)'\n');
        } else {
            return 18;
        }
    }

    flush(&out);
    return 0;
}

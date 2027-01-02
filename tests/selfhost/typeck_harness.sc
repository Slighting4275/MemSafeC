/*
 * Runs src/sema/typeck.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1] exercising all 23 exported functions.
 *
 * With a second argument ("mangle_mod_short_prefix", "mangle_mod_short_body",
 * "mangle_tu_short_prefix", or "mangle_tu_short_body"), prints "past " and
 * executes a deliberate out-of-bounds slice access inside typeck.sc that must
 * trap identically on both backends.
 */
#include "sema/typeck.sc"

static constexpr size_t MAX_FILE = 262144;
static constexpr size_t MAX_BYTES = 512;
static constexpr size_t MAX_CASES = 128;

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

static struct TcScalar read_scalar(const uint8_t[_Slice] file, size_t *at) {
    const enum TcCKind kind = (enum TcCKind)read_u64(file, at);
    const uint32_t bits = (uint32_t)read_u64(file, at);
    const bool is_u = read_u64(file, at) != 0ULL;
    const bool bit_precise = read_u64(file, at) != 0ULL;
    return (struct TcScalar){ .kind = kind, .bits = bits, .is_u = is_u, .bit_precise = bit_precise };
}

static void put_fold_out(struct Output *out, struct TcFoldOut res) {
    put_bool(out, res.ok);
    put(out, (uint8_t)' ');
    put_u64(out, res.val.v);
    put(out, (uint8_t)' ');
    put_u64(out, (uint64_t)res.val.t.kind);
    put(out, (uint8_t)' ');
    put_u64(out, (uint64_t)res.val.t.bits);
    put(out, (uint8_t)' ');
    put_bool(out, res.val.t.is_u);
    put(out, (uint8_t)' ');
    put_bool(out, res.val.t.bit_precise);
    put(out, (uint8_t)'\n');
}

static bool same_word(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0U; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static int reach_past(const uint8_t[_Slice] mode) {
    uint8_t mod[2] = { 97U, 98U };
    uint8_t raw[3] = { 120U, 121U, 122U };
    uint8_t dst[32] = {};

    sc_print("past ");
    if (same_word(mode, "mangle_mod_short_prefix")) {
        const size_t n = tc_format_mangle_mod(mod[..0], raw[..0], dst[..8]);
        sc_print_u64((uint64_t)n);
        return 5;
    }
    if (same_word(mode, "mangle_mod_short_body")) {
        const size_t n = tc_format_mangle_mod(mod[..2], raw[..3], dst[..21]);
        sc_print_u64((uint64_t)n);
        return 6;
    }
    if (same_word(mode, "mangle_tu_short_prefix")) {
        const size_t n = tc_format_mangle_tu(7U, raw[..0], dst[..6]);
        sc_print_u64((uint64_t)n);
        return 7;
    }
    if (same_word(mode, "mangle_tu_short_body")) {
        const size_t n = tc_format_mangle_tu(42U, raw[..3], dst[..12]);
        sc_print_u64((uint64_t)n);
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

    struct Output out = {};
    uint8_t mod_bytes[MAX_BYTES] = {};
    uint8_t raw_bytes[MAX_BYTES] = {};
    uint8_t dst_bytes[MAX_BYTES * 4U + 32U] = {};
    struct TcSwitchCase cases[MAX_CASES] = {};
    size_t at = 0U;

    while (at < file.len) {
        skip_ws(file, &at);
        if (at >= file.len) break;
        const uint8_t op = file[at];
        ++at;

        if (op == (uint8_t)'M') {
            const size_t mod_len = (size_t)read_u64(file, &at);
            const size_t raw_len = (size_t)read_u64(file, &at);
            const struct TcLenPlan lp = tc_mangle_mod_len(mod_len, raw_len);
            put_bool(&out, lp.ok);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)lp.len);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'m') {
            const size_t mlen = (size_t)read_u64(file, &at);
            if (mlen > MAX_BYTES) return 10;
            for (size_t i = 0U; i < mlen; ++i) mod_bytes[i] = (uint8_t)read_u64(file, &at);
            const size_t rlen = (size_t)read_u64(file, &at);
            if (rlen > MAX_BYTES) return 11;
            for (size_t i = 0U; i < rlen; ++i) raw_bytes[i] = (uint8_t)read_u64(file, &at);
            const struct TcLenPlan lp = tc_mangle_mod_len(mlen, rlen);
            if (!lp.ok || lp.len > sizeof(dst_bytes)) return 12;
            const size_t written = tc_format_mangle_mod(mod_bytes[..mlen], raw_bytes[..rlen], dst_bytes[..lp.len]);
            put_u64(&out, (uint64_t)written);
            for (size_t i = 0U; i < written; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)dst_bytes[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'T') {
            const uint32_t tu_id = (uint32_t)read_u64(file, &at);
            const size_t raw_len = (size_t)read_u64(file, &at);
            const struct TcLenPlan lp = tc_mangle_tu_len(tu_id, raw_len);
            put_bool(&out, lp.ok);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)lp.len);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'t') {
            const uint32_t tu_id = (uint32_t)read_u64(file, &at);
            const size_t rlen = (size_t)read_u64(file, &at);
            if (rlen > MAX_BYTES) return 13;
            for (size_t i = 0U; i < rlen; ++i) raw_bytes[i] = (uint8_t)read_u64(file, &at);
            const struct TcLenPlan lp = tc_mangle_tu_len(tu_id, rlen);
            if (!lp.ok || lp.len > sizeof(dst_bytes)) return 14;
            const size_t written = tc_format_mangle_tu(tu_id, raw_bytes[..rlen], dst_bytes[..lp.len]);
            put_u64(&out, (uint64_t)written);
            for (size_t i = 0U; i < written; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)dst_bytes[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'S') {
            const enum TcFoldMode mode = (enum TcFoldMode)read_u64(file, &at);
            put_bool(&out, tc_fold_strict(mode));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'R') {
            const uint64_t v = read_u64(file, &at);
            const struct TcScalar t = read_scalar(file, &at);
            put_u64(&out, tc_fold_reduce(v, t));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'I') {
            const uint64_t v = read_u64(file, &at);
            const struct TcScalar t = read_scalar(file, &at);
            put_bool(&out, tc_fold_is_min(v, t));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'N') {
            const uint64_t fv = read_u64(file, &at);
            const struct TcScalar ft = read_scalar(file, &at);
            const uint64_t tv = read_u64(file, &at);
            const struct TcScalar tt = read_scalar(file, &at);
            put_bool(&out, tc_fold_narrows_int(
                (struct TcIntVal){ .v = fv, .t = ft },
                (struct TcIntVal){ .v = tv, .t = tt }));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'U') {
            const enum TcUnaryOp uop = (enum TcUnaryOp)read_u64(file, &at);
            const uint64_t xv = read_u64(file, &at);
            const struct TcScalar xt = read_scalar(file, &at);
            const struct TcScalar pt = read_scalar(file, &at);
            const enum TcFoldMode mode = (enum TcFoldMode)read_u64(file, &at);
            put_fold_out(&out, tc_fold_unary_int(uop, (struct TcIntVal){ .v = xv, .t = xt }, pt, mode));
        } else if (op == (uint8_t)'B') {
            const enum TcBinOp bop = (enum TcBinOp)read_u64(file, &at);
            const uint64_t av = read_u64(file, &at);
            const struct TcScalar aty = read_scalar(file, &at);
            const uint64_t bv = read_u64(file, &at);
            const struct TcScalar bty = read_scalar(file, &at);
            const struct TcScalar tty = read_scalar(file, &at);
            const enum TcFoldMode mode = (enum TcFoldMode)read_u64(file, &at);
            put_fold_out(&out, tc_fold_binary_int(
                bop, (struct TcIntVal){ .v = av, .t = aty },
                (struct TcIntVal){ .v = bv, .t = bty }, tty, mode));
        } else if (op == (uint8_t)'L') {
            const size_t len = (size_t)read_u64(file, &at);
            if (len > MAX_BYTES) return 15;
            for (size_t i = 0U; i < len; ++i) raw_bytes[i] = (uint8_t)read_u64(file, &at);
            put_bool(&out, tc_is_banned_unsafe_libc(raw_bytes[..len]));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'K') {
            const enum TcPrimKind pk = (enum TcPrimKind)read_u64(file, &at);
            put_bool(&out, tc_is_stdckdint_prim(pk));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'W') {
            const enum TcTypeKind k = (enum TcTypeKind)read_u64(file, &at);
            const enum TcPrimKind pk = (enum TcPrimKind)read_u64(file, &at);
            const uint32_t bi = (uint32_t)read_u64(file, &at);
            const uint32_t pb = (uint32_t)read_u64(file, &at);
            put_u64(&out, (uint64_t)tc_bitfield_type_bits(k, pk, bi, pb));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'D') {
            const bool uv = read_u64(file, &at) != 0ULL;
            const bool tu = read_u64(file, &at) != 0ULL;
            const bool u = read_u64(file, &at) != 0ULL;
            const bool pkd = read_u64(file, &at) != 0ULL;
            const uint32_t tb = (uint32_t)read_u64(file, &at);
            const bool wci = read_u64(file, &at) != 0ULL;
            const uint64_t w_bits = read_u64(file, &at);
            const bool has_name = read_u64(file, &at) != 0ULL;
            const bool is_owned = read_u64(file, &at) != 0ULL;
            const enum TcBitfieldErr err = tc_check_bitfield_decl((struct TcBitfieldIn){
                .is_union_variant = uv,
                .is_tagged_union = tu,
                .is_union = u,
                .is_packed = pkd,
                .type_bits = tb,
                .width_is_const_int = wci,
                .width = (int64_t)w_bits,
                .has_name = has_name,
                .is_owned = is_owned,
            });
            put_u64(&out, (uint64_t)err);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'P') {
            const uint64_t val = read_u64(file, &at);
            const bool is_u = read_u64(file, &at) != 0ULL;
            const uint8_t lcnt = (uint8_t)read_u64(file, &at);
            const bool is_dec = read_u64(file, &at) != 0ULL;
            const bool lwide = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)tc_int_literal_prim(val, is_u, lcnt, is_dec, lwide));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'C') {
            const enum TcTypeKind dk = (enum TcTypeKind)read_u64(file, &at);
            const bool dv = read_u64(file, &at) != 0ULL;
            const bool da = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind sk = (enum TcTypeKind)read_u64(file, &at);
            const bool sa = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)tc_check_cast_rule(dk, dv, da, sk, sa));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'O') {
            const enum TcBinOp bop = (enum TcBinOp)read_u64(file, &at);
            const enum TcTypeKind tk = (enum TcTypeKind)read_u64(file, &at);
            const enum TcCKind ck = (enum TcCKind)read_u64(file, &at);
            put_u64(&out, (uint64_t)tc_check_operand_rule(bop, tk, ck));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'H') {
            const enum TcTypeKind tk = (enum TcTypeKind)read_u64(file, &at);
            const bool arith = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)tc_check_truth_rule(tk, arith));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'E') {
            const enum TcTypeKind ak = (enum TcTypeKind)read_u64(file, &at);
            const enum TcTypeKind bk = (enum TcTypeKind)read_u64(file, &at);
            const bool aa = read_u64(file, &at) != 0ULL;
            const bool ba = read_u64(file, &at) != 0ULL;
            const bool ahp = read_u64(file, &at) != 0ULL;
            const bool bhp = read_u64(file, &at) != 0ULL;
            const bool peq = read_u64(file, &at) != 0ULL;
            const bool apv = read_u64(file, &at) != 0ULL;
            const bool bpv = read_u64(file, &at) != 0ULL;
            const bool apf = read_u64(file, &at) != 0ULL;
            const bool bpf = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)tc_check_equality_rule((struct TcEqIn){
                .a_kind = ak, .b_kind = bk, .a_arith = aa, .b_arith = ba,
                .a_has_pointee = ahp, .b_has_pointee = bhp, .pointees_equal = peq,
                .a_pointee_void = apv, .b_pointee_void = bpv,
                .a_pointee_func = apf, .b_pointee_func = bpf,
            }));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'X') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_CASES) return 16;
            for (size_t i = 0U; i < n; ++i) {
                const bool d = read_u64(file, &at) != 0ULL;
                const bool vv = read_u64(file, &at) != 0ULL;
                const uint64_t vb = read_u64(file, &at);
                cases[i] = (struct TcSwitchCase){ .is_default = d, .valid_value = vv, .value = (int64_t)vb };
            }
            const bool cd = read_u64(file, &at) != 0ULL;
            const bool cv = read_u64(file, &at) != 0ULL;
            const uint64_t cb = read_u64(file, &at);
            put_bool(&out, tc_check_switch_dup(cases[..n], (struct TcSwitchCase){
                .is_default = cd, .valid_value = cv, .value = (int64_t)cb }));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'Z') {
            const uint32_t depth = (uint32_t)read_u64(file, &at);
            const uint32_t limit = (uint32_t)read_u64(file, &at);
            put_bool(&out, tc_check_nesting_depth(depth, limit));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'A') {
            const uint64_t len = read_u64(file, &at);
            const uint64_t elem_bytes = read_u64(file, &at);
            put_bool(&out, tc_array_bytes_fit(len, elem_bytes));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'G') {
            const size_t count = (size_t)read_u64(file, &at);
            const size_t cap = (size_t)read_u64(file, &at);
            const size_t init_cap = (size_t)read_u64(file, &at);
            const size_t elem_size = (size_t)read_u64(file, &at);
            const struct TcGrowPlan g = tc_plan_grow(count, cap, init_cap, elem_size);
            put_bool(&out, g.ok);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)g.new_cap);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)g.bytes);
            put(&out, (uint8_t)'\n');
        } else {
            return 17;
        }
    }

    flush(&out);
    return 0;
}

/*
 * Runs src/sema/typeck.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1] exercising all 56 exported functions.
 *
 * With a second argument (9 OOB slice-trap probes), prints "past " and
 * executes a deliberate out-of-bounds slice access inside typeck.sc that must
 * trap identically on both backends.
 */
#include "sema/typeck.sc"

static constexpr size_t MAX_FILE = 524288;
static constexpr size_t MAX_BYTES = 512;
static constexpr size_t MAX_CASES = 128;
static constexpr size_t MAX_FIELDS = 128;
static constexpr size_t MAX_SYMS = 192;
static constexpr size_t MAX_TOKS = 256;
static constexpr size_t MAX_GENERIC = 16;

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

static struct TcQuals read_quals(const uint8_t[_Slice] file, size_t *at) {
    const uint64_t bits = read_u64(file, at);
    return (struct TcQuals){
        .is_const = (bits & 1ULL) != 0ULL,
        .is_volatile = (bits & 2ULL) != 0ULL,
        .is_restrict = (bits & 4ULL) != 0ULL,
    };
}

static uint64_t quals_bits(struct TcQuals q) {
    return (q.is_const ? 1ULL : 0ULL) | (q.is_volatile ? 2ULL : 0ULL) | (q.is_restrict ? 4ULL : 0ULL);
}

static struct TcTypeDesc read_type_desc(const uint8_t[_Slice] file, size_t *at) {
    const enum TcTypeKind kind = (enum TcTypeKind)read_u64(file, at);
    const enum TcPrimKind prim = (enum TcPrimKind)read_u64(file, at);
    const enum TcTypeKind inner_kind = (enum TcTypeKind)read_u64(file, at);
    const enum TcPrimKind inner_prim = (enum TcPrimKind)read_u64(file, at);
    const struct TcQuals quals = read_quals(file, at);
    const struct TcQuals inner_quals = read_quals(file, at);
    const bool is_owned = read_u64(file, at) != 0ULL;
    const bool is_nullable = read_u64(file, at) != 0ULL;
    const bool is_noescape = read_u64(file, at) != 0ULL;
    const bool is_static_lt = read_u64(file, at) != 0ULL;
    const bool has_inner = read_u64(file, at) != 0ULL;
    return (struct TcTypeDesc){
        .kind = kind, .prim = prim, .inner_kind = inner_kind, .inner_prim = inner_prim,
        .quals = quals, .inner_quals = inner_quals, .is_owned = is_owned,
        .is_nullable = is_nullable, .is_noescape = is_noescape,
        .is_static_lt = is_static_lt, .has_inner = has_inner,
    };
}

static struct TcAssignIn read_assign_in(const uint8_t[_Slice] file, size_t *at) {
    const struct TcTypeDesc dst = read_type_desc(file, at);
    const struct TcTypeDesc src = read_type_desc(file, at);
    const bool types_eq = read_u64(file, at) != 0ULL;
    const bool inner_eq = read_u64(file, at) != 0ULL;
    const bool ignore_null = read_u64(file, at) != 0ULL;
    const bool decay = read_u64(file, at) != 0ULL;
    return (struct TcAssignIn){
        .dst = dst, .src = src, .types_equal = types_eq, .inner_equal = inner_eq,
        .ignore_null = ignore_null, .allow_array_decay = decay,
    };
}

static struct TcLvalueNode read_lv_node(const uint8_t[_Slice] file, size_t *at) {
    const enum TcLvalueKind kind = (enum TcLvalueKind)read_u64(file, at);
    const bool arrow = read_u64(file, at) != 0ULL;
    const bool arr = read_u64(file, at) != 0ULL;
    const bool crt = read_u64(file, at) != 0ULL;
    const bool cstr = read_u64(file, at) != 0ULL;
    const bool has_ty = read_u64(file, at) != 0ULL;
    return (struct TcLvalueNode){
        .kind = kind, .member_is_arrow = arrow, .index_base_is_array = arr,
        .index_has_crt_argc = crt, .index_is_cstr_bytes = cstr, .init_has_type = has_ty,
    };
}

static struct TcTagTok read_tag_tok(const uint8_t[_Slice] file, size_t *at) {
    const uint16_t kind = (uint16_t)read_u64(file, at);
    const uint32_t sym = (uint32_t)read_u64(file, at);
    const uint64_t ival = read_u64(file, at);
    const double fval = (double)read_u64(file, at);
    const bool is_f = read_u64(file, at) != 0ULL;
    const bool is_i = read_u64(file, at) != 0ULL;
    const bool isu = read_u64(file, at) != 0ULL;
    const uint8_t lc = (uint8_t)read_u64(file, at);
    const bool dec = read_u64(file, at) != 0ULL;
    const bool f32 = read_u64(file, at) != 0ULL;
    return (struct TcTagTok){
        .kind = kind, .sym = sym, .int_val = ival, .float_val = fval,
        .is_float_lit = is_f, .is_int_or_char_lit = is_i,
        .int_is_unsigned = isu, .int_long_count = lc,
        .int_is_decimal = dec, .float_is_f32 = f32,
    };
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
    if (same_word(mode, "omitted_fields_short_out")) {
        struct TcFieldMeta f[3] = {};
        uint8_t cov[3] = {};
        uint8_t rej[2] = {};
        const size_t n = tc_find_omitted_fields(f[..3], cov[..3], rej[..2]);
        sc_print_u64((uint64_t)n);
        return 9;
    }
    if (same_word(mode, "tagged_verify_bad_field")) {
        struct TcFieldMeta f[2] = {};
        const struct TcTaggedVerifyOut v = tc_tagged_init_verify(f[..2], true, true, 0, true, 2U);
        sc_print_u64((uint64_t)v.err);
        return 10;
    }
    if (same_word(mode, "merge_tags_short_flags")) {
        struct TcTagDeclDesc d[3] = {};
        struct TcTagTok t[1] = {};
        enum TcTagMergeFlag fl[2] = {};
        const struct TcTagMergeOut r = tc_merge_tags_plan(d[..3], t[..1], fl[..2]);
        sc_print_u64((uint64_t)r.err);
        return 11;
    }
    if (same_word(mode, "merge_tags_bad_tok_off")) {
        struct TcTagDeclDesc d[2] = {
            { .kind = TC_TDECL_STRUCT, .name = 7U, .tag_input = 1U, .tok_off = 0U, .tok_len = 1U },
            { .kind = TC_TDECL_STRUCT, .name = 7U, .tag_input = 2U, .tok_off = 5U, .tok_len = 1U },
        };
        struct TcTagTok t[1] = { { .kind = 1U, .sym = 2U } };
        enum TcTagMergeFlag fl[2] = {};
        const struct TcTagMergeOut r = tc_merge_tags_plan(d[..2], t[..1], fl[..2]);
        sc_print_u64((uint64_t)r.err);
        return 12;
    }
    if (same_word(mode, "generic_short_matrix")) {
        struct TcGenericAssoc a[3] = {
            { .is_default = false, .type_valid = true, .matches_control = false },
            { .is_default = false, .type_valid = true, .matches_control = false },
            { .is_default = false, .type_valid = true, .matches_control = true },
        };
        uint8_t mat[4] = {};
        enum TcGenericAssocErr errs[3] = {};
        const struct TcGenericPlan p = tc_select_generic_plan(a[..3], mat[..4], errs[..3]);
        sc_print_u64(p.ok ? 1ULL : 0ULL);
        return 13;
    }
    return 14;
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
    struct TcFieldMeta fields[MAX_FIELDS] = {};
    uint8_t cov_bytes[MAX_FIELDS] = {};
    uint8_t rej_bytes[MAX_FIELDS] = {};
    struct TcInitItemDesc init_items[MAX_FIELDS] = {};
    struct TcSymKey sym_keys[MAX_SYMS] = {};
    uint32_t name_ids[MAX_SYMS] = {};
    struct TcEnumVarKey ev_keys[MAX_SYMS] = {};
    struct TcGlobalKey glob_keys[MAX_SYMS] = {};
    struct TcTagTok tok_a[MAX_TOKS] = {};
    struct TcTagTok tok_b[MAX_TOKS] = {};
    struct TcTagDeclDesc tag_decls[MAX_SYMS] = {};
    enum TcTagMergeFlag tag_flags[MAX_SYMS] = {};
    struct TcGenericAssoc gen_assocs[MAX_GENERIC] = {};
    uint8_t gen_mat[MAX_GENERIC * MAX_GENERIC] = {};
    enum TcGenericAssocErr gen_errs[MAX_GENERIC] = {};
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
        } else if (op == (uint8_t)'a') {
            const enum TcTypeKind k = (enum TcTypeKind)read_u64(file, &at);
            const enum TcPrimKind p = (enum TcPrimKind)read_u64(file, &at);
            put_bool(&out, tc_is_atomic_scalar(k, p));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'q') {
            put_bool(&out, tc_is_assignable(read_assign_in(file, &at)));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'b') {
            const struct TcTypeDesc d = read_type_desc(file, &at);
            const struct TcTypeDesc s = read_type_desc(file, &at);
            put_bool(&out, tc_owner_into_borrow(d, s));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'j') {
            const struct TcTypeDesc a = read_type_desc(file, &at);
            const struct TcTypeDesc b = read_type_desc(file, &at);
            const bool ieq = read_u64(file, &at) != 0ULL;
            const struct TcJoinPtrPlan r = tc_join_pointers_plan((struct TcJoinPtrIn){
                .a = a, .b = b, .inners_equal = ieq });
            put_bool(&out, r.ok); put(&out, (uint8_t)' ');
            put_bool(&out, r.swapped); put(&out, (uint8_t)' ');
            put_bool(&out, r.is_nullptr_arm); put(&out, (uint8_t)' ');
            put_bool(&out, r.is_nullable); put(&out, (uint8_t)' ');
            put_bool(&out, r.is_noescape); put(&out, (uint8_t)' ');
            put_bool(&out, r.is_static_lt); put(&out, (uint8_t)' ');
            put_bool(&out, r.inner_from_other); put(&out, (uint8_t)' ');
            put_bool(&out, r.lifetime_from_other); put(&out, (uint8_t)' ');
            put_bool(&out, r.clone_inner_quals); put(&out, (uint8_t)' ');
            put_u64(&out, quals_bits(r.new_inner_quals));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'J') {
            const enum TcTypeKind ak = (enum TcTypeKind)read_u64(file, &at);
            const enum TcPrimKind ap = (enum TcPrimKind)read_u64(file, &at);
            const struct TcQuals aq = read_quals(file, &at);
            const uint64_t alen = read_u64(file, &at);
            const bool aa = read_u64(file, &at) != 0ULL;
            const bool af = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind bk = (enum TcTypeKind)read_u64(file, &at);
            const enum TcPrimKind bp = (enum TcPrimKind)read_u64(file, &at);
            const struct TcQuals bq = read_quals(file, &at);
            const uint64_t blen = read_u64(file, &at);
            const bool ba = read_u64(file, &at) != 0ULL;
            const bool bf = read_u64(file, &at) != 0ULL;
            const bool aeq = read_u64(file, &at) != 0ULL;
            const struct TcJoinArmsPlan r = tc_join_arms_plan((struct TcJoinArmsIn){
                .a_kind = ak, .a_prim = ap, .a_quals = aq, .a_array_len = alen,
                .a_arith = aa, .a_is_float = af, .b_kind = bk, .b_prim = bp,
                .b_quals = bq, .b_array_len = blen, .b_arith = ba, .b_is_float = bf,
                .array_elems_equal = aeq });
            put_u64(&out, (uint64_t)r.action); put(&out, (uint8_t)' ');
            put_bool(&out, r.decay_a_func); put(&out, (uint8_t)' ');
            put_bool(&out, r.decay_b_func); put(&out, (uint8_t)' ');
            put_bool(&out, r.array_from_b); put(&out, (uint8_t)' ');
            put_u64(&out, r.array_len);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'l') {
            put_u64(&out, (uint64_t)tc_classify_lvalue_node(read_lv_node(file, &at)));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'s') {
            put_u64(&out, (uint64_t)tc_classify_stored_array_node(read_lv_node(file, &at)));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'w') {
            const enum TcTypeKind tk = (enum TcTypeKind)read_u64(file, &at);
            const bool tcst = read_u64(file, &at) != 0ULL;
            const bool tcm = read_u64(file, &at) != 0ULL;
            const bool lv = read_u64(file, &at) != 0ULL;
            const bool iid = read_u64(file, &at) != 0ULL;
            const bool ifnd = read_u64(file, &at) != 0ULL;
            const bool iht = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind itk = (enum TcTypeKind)read_u64(file, &at);
            const bool ic = read_u64(file, &at) != 0ULL;
            const bool ist = read_u64(file, &at) != 0ULL;
            const bool iidx = read_u64(file, &at) != 0ULL;
            const bool ics = read_u64(file, &at) != 0ULL;
            const bool imem = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind mbk = (enum TcTypeKind)read_u64(file, &at);
            const bool mtag = read_u64(file, &at) != 0ULL;
            const bool mcnt = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)tc_check_write_target((struct TcWriteIn){
                .target_kind = tk, .target_is_const = tcst, .target_has_const_member = tcm,
                .is_lvalue = lv, .is_ident = iid, .ident_found = ifnd, .ident_has_type = iht,
                .ident_type_kind = itk, .ident_is_const = ic, .ident_is_static_storage = ist,
                .is_index = iidx, .index_base_is_const_slice = ics, .is_member = imem,
                .member_base_kind = mbk, .member_is_tagged_tag = mtag, .member_is_count_locked = mcnt }));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'r') {
            put_bool(&out, tc_check_array_storage(read_u64(file, &at) != 0ULL));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'o') {
            const bool coa = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind lk = (enum TcTypeKind)read_u64(file, &at);
            const bool q = read_u64(file, &at) != 0ULL;
            const bool lc = read_u64(file, &at) != 0ULL;
            const bool ld = read_u64(file, &at) != 0ULL;
            put_bool(&out, tc_check_const_array_owner(coa, lk, q, lc, ld));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'i') {
            const bool own = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind ek = (enum TcTypeKind)read_u64(file, &at);
            const bool ed = read_u64(file, &at) != 0ULL;
            put_bool(&out, tc_check_array_indirection(own, ek, ed));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'p') {
            const bool ta = read_u64(file, &at) != 0ULL;
            const uint32_t tal = (uint32_t)read_u64(file, &at);
            const bool av = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind lk = (enum TcTypeKind)read_u64(file, &at);
            const enum TcPrimKind lp = (enum TcPrimKind)read_u64(file, &at);
            const bool lpk = read_u64(file, &at) != 0ULL;
            const uint32_t lba = (uint32_t)read_u64(file, &at);
            put_bool(&out, tc_supported_packed_field((struct TcPackedFieldIn){
                .top_is_array = ta, .top_align = tal, .any_volatile = av,
                .leaf_kind = lk, .leaf_prim = lp, .leaf_is_packed = lpk, .leaf_byte_align = lba }));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'x') {
            const bool ao = read_u64(file, &at) != 0ULL;
            const bool om = read_u64(file, &at) != 0ULL;
            const bool oi = read_u64(file, &at) != 0ULL;
            const bool inf = read_u64(file, &at) != 0ULL;
            put_bool(&out, tc_names_mutex(ao, om, oi, inf));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'f') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_FIELDS) return 20;
            for (size_t i = 0U; i < n; ++i) {
                const uint32_t nm = (uint32_t)read_u64(file, &at);
                const bool bf = read_u64(file, &at) != 0ULL;
                const bool uv = read_u64(file, &at) != 0ULL;
                const bool zi = read_u64(file, &at) != 0ULL;
                const int64_t wv = (int64_t)read_u64(file, &at);
                fields[i] = (struct TcFieldMeta){ .name = nm, .is_bitfield = bf, .is_union_variant = uv, .zero_invalid = zi, .when_val = wv };
            }
            const uint32_t qn = (uint32_t)read_u64(file, &at);
            const size_t nxt = (size_t)read_u64(file, &at);
            const struct TcInitFieldOut r = tc_init_field(fields[..n], qn, nxt);
            put_u64(&out, (uint64_t)r.field); put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.next); put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'k') {
            const enum TcTypeKind k = (enum TcTypeKind)read_u64(file, &at);
            const bool iu = read_u64(file, &at) != 0ULL;
            const bool he = read_u64(file, &at) != 0ULL;
            const uint64_t alen = read_u64(file, &at);
            const size_t ic = (size_t)read_u64(file, &at);
            const bool zi = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)tc_check_init_omission_kind(k, iu, he, alen, ic, zi));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'F') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_FIELDS) return 21;
            for (size_t i = 0U; i < n; ++i) {
                const uint32_t nm = (uint32_t)read_u64(file, &at);
                const bool uv = read_u64(file, &at) != 0ULL;
                const bool zi = read_u64(file, &at) != 0ULL;
                const uint8_t c = (uint8_t)read_u64(file, &at);
                fields[i] = (struct TcFieldMeta){ .name = nm, .is_union_variant = uv, .zero_invalid = zi };
                cov_bytes[i] = c;
            }
            const size_t cnt = tc_find_omitted_fields(fields[..n], cov_bytes[..n], rej_bytes[..n]);
            put_u64(&out, (uint64_t)cnt);
            for (size_t i = 0U; i < n; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)rej_bytes[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'v') {
            const size_t nf = (size_t)read_u64(file, &at);
            if (nf > MAX_FIELDS) return 22;
            for (size_t i = 0U; i < nf; ++i) {
                const uint32_t nm = (uint32_t)read_u64(file, &at);
                const bool uv = read_u64(file, &at) != 0ULL;
                const bool zi = read_u64(file, &at) != 0ULL;
                const int64_t wv = (int64_t)read_u64(file, &at);
                fields[i] = (struct TcFieldMeta){ .name = nm, .is_union_variant = uv, .zero_invalid = zi, .when_val = wv };
            }
            const uint32_t tby = (uint32_t)read_u64(file, &at);
            const size_t ni = (size_t)read_u64(file, &at);
            if (ni > MAX_FIELDS) return 23;
            for (size_t i = 0U; i < ni; ++i) {
                init_items[i] = (struct TcInitItemDesc){ .destination = (size_t)read_u64(file, &at) };
            }
            const struct TcTaggedScanOut r = tc_tagged_init_scan(fields[..nf], tby, init_items[..ni]);
            put_u64(&out, (uint64_t)r.err); put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.bad_item_idx); put(&out, (uint8_t)' ');
            put_bool(&out, r.has_tag_item); put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.tag_item_idx); put(&out, (uint8_t)' ');
            put_bool(&out, r.has_variant); put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.variant_item_idx); put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.variant_field_idx); put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'V') {
            const size_t nf = (size_t)read_u64(file, &at);
            if (nf > MAX_FIELDS) return 24;
            for (size_t i = 0U; i < nf; ++i) {
                const uint32_t nm = (uint32_t)read_u64(file, &at);
                const bool uv = read_u64(file, &at) != 0ULL;
                const bool zi = read_u64(file, &at) != 0ULL;
                const int64_t wv = (int64_t)read_u64(file, &at);
                fields[i] = (struct TcFieldMeta){ .name = nm, .is_union_variant = uv, .zero_invalid = zi, .when_val = wv };
            }
            const bool hti = read_u64(file, &at) != 0ULL;
            const bool tic = read_u64(file, &at) != 0ULL;
            const int64_t tv = (int64_t)read_u64(file, &at);
            const bool hv = read_u64(file, &at) != 0ULL;
            const size_t vfi = (size_t)read_u64(file, &at);
            const struct TcTaggedVerifyOut r = tc_tagged_init_verify(fields[..nf], hti, tic, tv, hv, vfi);
            put_u64(&out, (uint64_t)r.err); put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.zero_invalid_count); put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'y') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_SYMS) return 25;
            for (size_t i = 0U; i < n; ++i) {
                const uint32_t nm = (uint32_t)read_u64(file, &at);
                const uint32_t onm = (uint32_t)read_u64(file, &at);
                const uint32_t ldn = (uint32_t)read_u64(file, &at);
                const uint32_t sd = (uint32_t)read_u64(file, &at);
                const uint32_t tid = (uint32_t)read_u64(file, &at);
                const bool priv = read_u64(file, &at) != 0ULL;
                const bool hld = read_u64(file, &at) != 0ULL;
                sym_keys[i] = (struct TcSymKey){
                    .name = nm, .orig_name = onm, .local_decl_name = ldn,
                    .scope_depth = sd, .tu_id = tid, .is_tu_private = priv, .has_local_decl = hld };
            }
            const uint32_t qn = (uint32_t)read_u64(file, &at);
            const uint32_t ctu = (uint32_t)read_u64(file, &at);
            put_u64(&out, (uint64_t)tc_lookup_sym_scoped(sym_keys[..n], qn, ctu));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'n') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_SYMS) return 26;
            for (size_t i = 0U; i < n; ++i) name_ids[i] = (uint32_t)read_u64(file, &at);
            const uint32_t tgt = (uint32_t)read_u64(file, &at);
            put_u64(&out, (uint64_t)tc_lookup_name_first(name_ids[..n], tgt));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'u') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_SYMS) return 27;
            for (size_t i = 0U; i < n; ++i) name_ids[i] = (uint32_t)read_u64(file, &at);
            const bool hm = read_u64(file, &at) != 0ULL;
            const uint32_t mn = (uint32_t)read_u64(file, &at);
            const bool hg = read_u64(file, &at) != 0ULL;
            const uint32_t gn = (uint32_t)read_u64(file, &at);
            const uint32_t tgt = (uint32_t)read_u64(file, &at);
            put_u64(&out, (uint64_t)tc_lookup_struct_idx(name_ids[..n], hm, mn, hg, gn, tgt));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'e') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_SYMS) return 28;
            for (size_t i = 0U; i < n; ++i) {
                const uint32_t nm = (uint32_t)read_u64(file, &at);
                const int64_t vv = (int64_t)read_u64(file, &at);
                ev_keys[i] = (struct TcEnumVarKey){ .name = nm, .value = vv };
            }
            const uint32_t tgt = (uint32_t)read_u64(file, &at);
            const struct TcEnumValOut r = tc_lookup_enum_val(ev_keys[..n], tgt);
            put_bool(&out, r.found); put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.value); put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'g') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_SYMS) return 29;
            for (size_t i = 0U; i < n; ++i) {
                const uint32_t nm = (uint32_t)read_u64(file, &at);
                const uint32_t tid = (uint32_t)read_u64(file, &at);
                const bool ig = read_u64(file, &at) != 0ULL;
                const bool is = read_u64(file, &at) != 0ULL;
                glob_keys[i] = (struct TcGlobalKey){ .name = nm, .tu_id = tid, .is_global = ig, .is_static = is };
            }
            const uint32_t qn = (uint32_t)read_u64(file, &at);
            const uint32_t ctu = (uint32_t)read_u64(file, &at);
            put_u64(&out, (uint64_t)tc_lookup_earlier_global(glob_keys[..n], qn, ctu));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'h') {
            const bool is_s = read_u64(file, &at) != 0ULL;
            const bool ap = read_u64(file, &at) != 0ULL;
            const bool bp = read_u64(file, &at) != 0ULL;
            const size_t na = (size_t)read_u64(file, &at);
            if (na > MAX_TOKS) return 30;
            for (size_t i = 0U; i < na; ++i) tok_a[i] = read_tag_tok(file, &at);
            const size_t nb = (size_t)read_u64(file, &at);
            if (nb > MAX_TOKS) return 31;
            for (size_t i = 0U; i < nb; ++i) tok_b[i] = read_tag_tok(file, &at);
            put_bool(&out, tc_same_tag_tokens(is_s, ap, bp, tok_a[..na], tok_b[..nb]));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'Q') {
            const size_t nd = (size_t)read_u64(file, &at);
            if (nd > MAX_SYMS) return 32;
            for (size_t i = 0U; i < nd; ++i) {
                const enum TcTagDeclKind dk = (enum TcTagDeclKind)read_u64(file, &at);
                const uint32_t nm = (uint32_t)read_u64(file, &at);
                const uint32_t tin = (uint32_t)read_u64(file, &at);
                const bool fwd = read_u64(file, &at) != 0ULL;
                const bool uni = read_u64(file, &at) != 0ULL;
                const bool pkd = read_u64(file, &at) != 0ULL;
                const size_t toff = (size_t)read_u64(file, &at);
                const size_t tlen = (size_t)read_u64(file, &at);
                tag_decls[i] = (struct TcTagDeclDesc){
                    .kind = dk, .name = nm, .tag_input = tin, .is_forward = fwd,
                    .is_union = uni, .is_packed = pkd, .tok_off = toff, .tok_len = tlen };
            }
            const size_t nt = (size_t)read_u64(file, &at);
            if (nt > MAX_TOKS) return 33;
            for (size_t i = 0U; i < nt; ++i) tok_a[i] = read_tag_tok(file, &at);
            const struct TcTagMergeOut r = tc_merge_tags_plan(tag_decls[..nd], tok_a[..nt], tag_flags[..nd]);
            put_u64(&out, (uint64_t)r.err); put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.err_decl_idx);
            if (r.err == TC_TME_OK) {
                for (size_t i = 0U; i < nd; ++i) {
                    put(&out, (uint8_t)' ');
                    put_u64(&out, (uint64_t)tag_flags[i]);
                }
            }
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'Y') {
            const bool sc = read_u64(file, &at) != 0ULL;
            const size_t ac = (size_t)read_u64(file, &at);
            const size_t ep = (size_t)read_u64(file, &at);
            const bool se = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind sk = (enum TcTypeKind)read_u64(file, &at);
            const bool so = read_u64(file, &at) != 0ULL;
            const bool shi = read_u64(file, &at) != 0ULL;
            const bool sic = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind sik = (enum TcTypeKind)read_u64(file, &at);
            const bool sits = read_u64(file, &at) != 0ULL;
            const bool fae = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind ftk = (enum TcTypeKind)read_u64(file, &at);
            const bool ffor = read_u64(file, &at) != 0ULL;
            const bool funs = read_u64(file, &at) != 0ULL;
            const bool fvar = read_u64(file, &at) != 0ULL;
            const bool fdir = read_u64(file, &at) != 0ULL;
            const uint8_t flk = (uint8_t)read_u64(file, &at);
            const size_t fpc = (size_t)read_u64(file, &at);
            const bool fhr = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind frk = (enum TcTypeKind)read_u64(file, &at);
            const enum TcPrimKind frp = (enum TcPrimKind)read_u64(file, &at);
            put_u64(&out, (uint64_t)tc_check_spawn_call((struct TcSpawnIn){
                .scoped = sc, .arg_count = ac, .expected_params = ep,
                .scope_is_error = se, .scope_kind = sk, .scope_is_owned = so,
                .scope_has_inner = shi, .scope_inner_const = sic,
                .scope_inner_kind = sik, .scope_inner_is_thread_scope = sits,
                .fn_arg_is_error = fae, .fn_ty_kind = ftk,
                .fn_is_foreign_or_filc = ffor, .fn_is_unsafe = funs,
                .fn_is_variadic = fvar, .fn_needs_direct_call = fdir,
                .fn_requires_lock_count = flk, .fn_param_count = fpc,
                .fn_has_ret = fhr, .fn_ret_kind = frk, .fn_ret_prim = frp }));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'c') {
            const size_t ac = (size_t)read_u64(file, &at);
            const size_t ep = (size_t)read_u64(file, &at);
            const bool h0 = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind k0 = (enum TcTypeKind)read_u64(file, &at);
            const bool hi0 = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind ik0 = (enum TcTypeKind)read_u64(file, &at);
            const bool ic0 = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)tc_check_cell_call((struct TcCellIn){
                .arg_count = ac, .expected_params = ep, .has_arg0_type = h0,
                .arg0_kind = k0, .arg0_has_inner = hi0, .arg0_inner_kind = ik0,
                .arg0_inner_is_cell = ic0 }));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'d') {
            const size_t ac = (size_t)read_u64(file, &at);
            const size_t ep = (size_t)read_u64(file, &at);
            const bool aae = read_u64(file, &at) != 0ULL;
            const bool h0 = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind k0 = (enum TcTypeKind)read_u64(file, &at);
            const bool hi0 = read_u64(file, &at) != 0ULL;
            const bool ic0 = read_u64(file, &at) != 0ULL;
            const enum TcTypeKind ik0 = (enum TcTypeKind)read_u64(file, &at);
            const enum TcPrimKind ip0 = (enum TcPrimKind)read_u64(file, &at);
            const enum TcTypeKind k1 = (enum TcTypeKind)read_u64(file, &at);
            const enum TcPrimKind p1 = (enum TcPrimKind)read_u64(file, &at);
            const enum TcTypeKind k2 = (enum TcTypeKind)read_u64(file, &at);
            const enum TcPrimKind p2 = (enum TcPrimKind)read_u64(file, &at);
            put_u64(&out, (uint64_t)tc_check_ckd_call((struct TcCkdIn){
                .arg_count = ac, .expected_params = ep, .any_arg_error = aae,
                .arg0_has_type = h0, .arg0_kind = k0, .arg0_has_inner = hi0,
                .arg0_inner_const = ic0, .arg0_inner_kind = ik0, .arg0_inner_prim = ip0,
                .arg1_kind = k1, .arg1_prim = p1, .arg2_kind = k2, .arg2_prim = p2 }));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'z') {
            const bool v = read_u64(file, &at) != 0ULL;
            const size_t ac = (size_t)read_u64(file, &at);
            const size_t pc = (size_t)read_u64(file, &at);
            put_u64(&out, (uint64_t)tc_check_call_arity(v, ac, pc));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'1') {
            const struct TcAssignIn asg = read_assign_in(file, &at);
            const bool pic = read_u64(file, &at) != 0ULL;
            const bool isa = read_u64(file, &at) != 0ULL;
            const bool mkp = read_u64(file, &at) != 0ULL;
            const bool sbf = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)tc_check_call_arg((struct TcCallArgIn){
                .assign = asg, .projects_into_cell = pic, .is_stored_array = isa,
                .call_may_keep_pointer = mkp, .stdout_byte_fallback_ok = sbf }));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'2') {
            const size_t len = (size_t)read_u64(file, &at);
            if (len > MAX_BYTES) return 34;
            for (size_t i = 0U; i < len; ++i) raw_bytes[i] = (uint8_t)read_u64(file, &at);
            const bool is_id = read_u64(file, &at) != 0ULL;
            const bool shd = read_u64(file, &at) != 0ULL;
            put_bool(&out, tc_is_bytes_call_name(raw_bytes[..len], is_id, shd));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'3') {
            const size_t ac = (size_t)read_u64(file, &at);
            const bool istr = read_u64(file, &at) != 0ULL;
            const bool icrt = read_u64(file, &at) != 0ULL;
            put_bool(&out, tc_check_bytes_call_arg(ac, istr, icrt));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'4') {
            const size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_GENERIC) return 35;
            for (size_t i = 0U; i < n; ++i) {
                const bool d = read_u64(file, &at) != 0ULL;
                const bool tv = read_u64(file, &at) != 0ULL;
                const bool mc = read_u64(file, &at) != 0ULL;
                gen_assocs[i] = (struct TcGenericAssoc){
                    .is_default = d, .type_valid = tv, .matches_control = mc };
            }
            const size_t mlen = n * n;
            for (size_t i = 0U; i < mlen; ++i) gen_mat[i] = (uint8_t)read_u64(file, &at);
            const struct TcGenericPlan p = tc_select_generic_plan(
                gen_assocs[..n], gen_mat[..mlen], gen_errs[..n]);
            put_bool(&out, p.ok); put(&out, (uint8_t)' ');
            put_bool(&out, p.no_match); put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)p.selected_idx);
            for (size_t i = 0U; i < n; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)gen_errs[i]);
            }
            put(&out, (uint8_t)'\n');
        } else {
            return 17;
        }
    }

    flush(&out);
    return 0;
}

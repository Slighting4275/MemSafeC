/*
 * Runs src/sema/ctype.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1]:
 *   U <os> <ls> <lls> <ps> <char_s> <kind> <prim> <has_ei> <enum_u> <bi_bits> <bi_u>\n
 *   C <ak> <ab> <au> <abp> <bk> <bb> <bu> <bbp>\n
 *   B <k> <bits> <u_> <bp> <is_bf> <bw>\n
 *   R <os> <ls> <lls> <ps> <char_s> <kind> <prim> <ck> <cbits> <cu> <cbp>\n
 *   L <ac> <a...> <bc> <b...>\n
 *   M <os> <ls> <lls> <ps> <char_s> <use_t> <chk_q> <ret_q> <par_q> <nn> <np> <nl> <a> <b>\n
 *     followed by <nn> type nodes, <np> param indices, <nl> lock IDs
 *   F <nn> <np> <nl> <nr> <nf> <from> <to>\n
 *     followed by <nn> type nodes, <np> param indices, <nl> lock IDs,
 *     <nr> record nodes, <nf> field type indices
 *   E <os> <ls> <lls> <ps> <char_s> <ne> <root>\n
 *     followed by <ne> expr nodes
 *
 * With a second argument ("match_node_oob", "match_param_oob", "match_lock_oob",
 * "ref_rec_oob", "ref_field_oob", "eval_scratch_short", or "eval_root_oob"),
 * prints "past " and executes a deliberate out-of-bounds slice access inside
 * ctype.sc that must trap identically on both backends.
 */
#include "sema/ctype.sc"

static constexpr size_t MAX_FILE = 524288;
static constexpr size_t MAX_NODES = 512;
static constexpr size_t MAX_PARAMS = 128;
static constexpr size_t MAX_LOCKS = 128;
static constexpr size_t MAX_RECORDS = 256;
static constexpr size_t MAX_FIELDS = 512;
static constexpr size_t MAX_EXPRS = 256;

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
        digits[at] = (uint8_t)('0' + rest % 10ULL);
        rest /= 10ULL;
    } while (rest != 0ULL);
    put_text(out, digits[at..]);
}

static void put_bool(struct Output *out, bool v) {
    put(out, v ? (uint8_t)'1' : (uint8_t)'0');
}

static void put_scalar(struct Output *out, struct CtScalar s) {
    put_u64(out, (uint64_t)s.kind);
    put(out, (uint8_t)' ');
    put_u64(out, (uint64_t)s.bits);
    put(out, (uint8_t)' ');
    put_bool(out, s.is_u);
    put(out, (uint8_t)' ');
    put_bool(out, s.bit_precise);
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

static struct CtTarget read_target(const uint8_t[_Slice] file, size_t *at) {
    uint8_t os = (uint8_t)read_u64(file, at);
    uint32_t ls = (uint32_t)read_u64(file, at);
    uint32_t lls = (uint32_t)read_u64(file, at);
    uint32_t ps = (uint32_t)read_u64(file, at);
    bool cs = read_u64(file, at) != 0ULL;
    return (struct CtTarget){
        .os = os,
        .long_size = ls,
        .llong_size = lls,
        .ptr_size = ps,
        .char_is_signed = cs,
    };
}

static struct CtScalar read_scalar(const uint8_t[_Slice] file, size_t *at) {
    enum CtKind k = (enum CtKind)read_u64(file, at);
    uint32_t bits = (uint32_t)read_u64(file, at);
    bool is_u = read_u64(file, at) != 0ULL;
    bool bp = read_u64(file, at) != 0ULL;
    return (struct CtScalar){
        .kind = k,
        .bits = bits,
        .is_u = is_u,
        .bit_precise = bp,
    };
}

static struct CtTypeNode read_type_node(const uint8_t[_Slice] file, size_t *at) {
    enum CtTypeKind kind = (enum CtTypeKind)read_u64(file, at);
    enum CtPrimKind prim = (enum CtPrimKind)read_u64(file, at);
    bool ic = read_u64(file, at) != 0ULL;
    bool iv = read_u64(file, at) != 0ULL;
    bool ir = read_u64(file, at) != 0ULL;
    uint32_t rid = (uint32_t)read_u64(file, at);
    uint32_t eid = (uint32_t)read_u64(file, at);
    bool hei = read_u64(file, at) != 0ULL;
    uint32_t bib = (uint32_t)read_u64(file, at);
    bool biu = read_u64(file, at) != 0ULL;
    uint32_t child = (uint32_t)read_u64(file, at);
    bool po = read_u64(file, at) != 0ULL;
    bool pn = read_u64(file, at) != 0ULL;
    bool ps = read_u64(file, at) != 0ULL;
    bool pne = read_u64(file, at) != 0ULL;
    uint64_t alen = read_u64(file, at);
    bool sce = read_u64(file, at) != 0ULL;
    bool so = read_u64(file, at) != 0ULL;
    uint32_t pst = (uint32_t)read_u64(file, at);
    uint32_t pc = (uint32_t)read_u64(file, at);
    bool fv = read_u64(file, at) != 0ULL;
    bool fu = read_u64(file, at) != 0ULL;
    uint32_t lst = (uint32_t)read_u64(file, at);
    uint8_t lc = (uint8_t)read_u64(file, at);
    return (struct CtTypeNode){
        .kind = kind,
        .prim = prim,
        .is_const = ic,
        .is_volatile = iv,
        .is_restrict = ir,
        .record_id = rid,
        .enum_id = eid,
        .has_enum_info = hei,
        .bitint_bits = bib,
        .bitint_is_unsigned = biu,
        .child = child,
        .ptr_is_owned = po,
        .ptr_is_nullable = pn,
        .ptr_is_static_lt = ps,
        .ptr_is_noescape = pne,
        .array_len = alen,
        .slice_is_const_elem = sce,
        .slice_is_owned = so,
        .param_start = pst,
        .param_count = pc,
        .func_is_variadic = fv,
        .func_is_unsafe = fu,
        .lock_start = lst,
        .lock_count = lc,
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
    struct CtMatchRules rules = {};
    struct CtTypeNode nodes[3] = {
        { .kind = CT_TY_PRIM, .prim = CT_PRIM_I32, .child = CT_NONE, .record_id = CT_NONE, .enum_id = CT_NONE },
        { .kind = CT_TY_FUNC, .child = 0U, .param_start = 0U, .param_count = 1U, .record_id = CT_NONE, .enum_id = CT_NONE },
        { .kind = CT_TY_FUNC, .child = 0U, .param_start = 0U, .param_count = 1U, .record_id = CT_NONE, .enum_id = CT_NONE },
    };
    struct CtParamNode params[1] = { { .type_idx = 0U } };
    uint32_t locks[1] = { 7U };
    struct CtRecordNode recs[1] = { { .record_id = 0U, .field_start = 0U, .field_count = 1U } };
    struct CtFieldNode fields[1] = { { .type_idx = 0U } };
    struct CtExprNode exprs[2] = {
        { .op = CT_EOP_LEAF, .lhs = CT_NONE, .rhs = CT_NONE, .ty_kind = CT_TY_PRIM, .ty_prim = CT_PRIM_I32 },
        { .op = CT_EOP_LEAF, .lhs = CT_NONE, .rhs = CT_NONE, .ty_kind = CT_TY_PRIM, .ty_prim = CT_PRIM_I32 },
    };
    struct CtValResult scratch[2] = {};
    struct CtTarget lin = { .os = 0U, .long_size = 8U, .llong_size = 8U, .ptr_size = 8U, .char_is_signed = true };

    sc_print("past ");
    if (same_word(mode, "match_node_oob")) {
        bool ok = ct_types_match(rules, nodes[..1], params[..0], locks[..0], 5U, 0U);
        sc_print_u64(ok ? 1ULL : 0ULL);
        return 5;
    }
    if (same_word(mode, "match_param_oob")) {
        bool ok = ct_types_match(rules, nodes[..3], params[..0], locks[..0], 1U, 2U);
        sc_print_u64(ok ? 1ULL : 0ULL);
        return 6;
    }
    if (same_word(mode, "match_lock_oob")) {
        nodes[1].param_count = 0U;
        nodes[2].param_count = 0U;
        nodes[1].lock_count = 1U;
        nodes[2].lock_count = 1U;
        bool ok = ct_types_match(rules, nodes[..3], params[..0], locks[..0], 1U, 2U);
        sc_print_u64(ok ? 1ULL : 0ULL);
        return 7;
    }
    if (same_word(mode, "ref_rec_oob")) {
        nodes[1] = (struct CtTypeNode){ .kind = CT_TY_STRUCT, .record_id = 0U, .child = CT_NONE, .enum_id = CT_NONE };
        struct CtRefRelation r = ct_ref_relation(nodes[..2], params[..0], locks[..0], recs[..0], fields[..0], 1U, 0U);
        sc_print_u64(r.derived ? 1ULL : 0ULL);
        return 8;
    }
    if (same_word(mode, "ref_field_oob")) {
        nodes[1] = (struct CtTypeNode){ .kind = CT_TY_STRUCT, .record_id = 0U, .child = CT_NONE, .enum_id = CT_NONE };
        struct CtRefRelation r = ct_ref_relation(nodes[..2], params[..0], locks[..0], recs[..1], fields[..0], 1U, 0U);
        sc_print_u64(r.derived ? 1ULL : 0ULL);
        return 9;
    }
    if (same_word(mode, "eval_scratch_short")) {
        struct CtValResult r = ct_eval_expr_type(lin, exprs[..2], 1U, scratch[..1]);
        sc_print_u64((uint64_t)r.prim);
        return 10;
    }
    if (same_word(mode, "eval_root_oob")) {
        struct CtValResult r = ct_eval_expr_type(lin, exprs[..1], 2U, scratch[..1]);
        sc_print_u64((uint64_t)r.prim);
        return 11;
    }
    return 12;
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
    struct CtTypeNode nodes[MAX_NODES] = {};
    struct CtParamNode params[MAX_PARAMS] = {};
    uint32_t locks[MAX_LOCKS] = {};
    struct CtRecordNode records[MAX_RECORDS] = {};
    struct CtFieldNode fields[MAX_FIELDS] = {};
    struct CtExprNode exprs[MAX_EXPRS] = {};
    struct CtValResult scratch[MAX_EXPRS] = {};
    uint32_t la[16] = {};
    uint32_t lb[16] = {};
    size_t at = 0;

    while (at < file.len) {
        skip_ws(file, &at);
        if (at >= file.len) break;
        uint8_t op = file[at];
        ++at;

        if (op == (uint8_t)'U') {
            struct CtTarget t = read_target(file, &at);
            enum CtTypeKind kind = (enum CtTypeKind)read_u64(file, &at);
            enum CtPrimKind prim = (enum CtPrimKind)read_u64(file, &at);
            bool has_ei = read_u64(file, &at) != 0ULL;
            enum CtPrimKind enum_u = (enum CtPrimKind)read_u64(file, &at);
            uint32_t bi_bits = (uint32_t)read_u64(file, &at);
            bool bi_u = read_u64(file, &at) != 0ULL;
            bool isu = ct_is_unsigned(t, kind, prim, has_ei, enum_u, bi_u);
            struct CtScalar sc = ct_of_prim_or_bitint(t, kind, prim, has_ei, enum_u, bi_bits, bi_u);
            struct CtScalar pr = ct_promote(sc);
            put_bool(&out, isu);
            put(&out, (uint8_t)' ');
            put_scalar(&out, sc);
            put(&out, (uint8_t)' ');
            put_scalar(&out, pr);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'C') {
            struct CtScalar a = read_scalar(file, &at);
            struct CtScalar b = read_scalar(file, &at);
            struct CtScalar ci = ct_common(a, b);
            struct CtScalar cf = ct_common_float(a, b);
            put_scalar(&out, ci);
            put(&out, (uint8_t)' ');
            put_scalar(&out, cf);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'B') {
            struct CtScalar d = read_scalar(file, &at);
            bool is_bf = read_u64(file, &at) != 0ULL;
            uint8_t bw = (uint8_t)read_u64(file, &at);
            struct CtScalar pl = ct_bitfield_place_type(d, is_bf, bw);
            put_scalar(&out, pl);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'R') {
            struct CtTarget t = read_target(file, &at);
            enum CtTypeKind kind = (enum CtTypeKind)read_u64(file, &at);
            enum CtPrimKind prim = (enum CtPrimKind)read_u64(file, &at);
            struct CtScalar sc = read_scalar(file, &at);
            enum CtPrimKind gp = ct_generic_primitive(t, prim);
            uint64_t rk = ct_integer_rank(t, kind, prim, sc);
            enum CtPrimKind cap = ct_common_arithmetic_prim(t, prim);
            put_u64(&out, (uint64_t)gp);
            put(&out, (uint8_t)' ');
            put_u64(&out, rk);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)cap);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'L') {
            size_t ac = (size_t)read_u64(file, &at);
            if (ac > 16) return 13;
            for (size_t i = 0; i < ac; ++i) la[i] = (uint32_t)read_u64(file, &at);
            size_t bc = (size_t)read_u64(file, &at);
            if (bc > 16) return 14;
            for (size_t i = 0; i < bc; ++i) lb[i] = (uint32_t)read_u64(file, &at);
            put_bool(&out, ct_func_locks_equal(la[..ac], lb[..bc]));
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'M') {
            struct CtTarget t = read_target(file, &at);
            struct CtMatchRules rules = {
                .target = t,
                .use_target = read_u64(file, &at) != 0ULL,
                .check_outer_quals = read_u64(file, &at) != 0ULL,
                .return_quals = read_u64(file, &at) != 0ULL,
                .param_quals = read_u64(file, &at) != 0ULL,
            };
            size_t nn = (size_t)read_u64(file, &at);
            size_t np = (size_t)read_u64(file, &at);
            size_t nl = (size_t)read_u64(file, &at);
            uint32_t ia = (uint32_t)read_u64(file, &at);
            uint32_t ib = (uint32_t)read_u64(file, &at);
            if (nn > MAX_NODES || np > MAX_PARAMS || nl > MAX_LOCKS) return 15;
            for (size_t i = 0; i < nn; ++i) nodes[i] = read_type_node(file, &at);
            for (size_t i = 0; i < np; ++i) params[i] = (struct CtParamNode){ .type_idx = (uint32_t)read_u64(file, &at) };
            for (size_t i = 0; i < nl; ++i) locks[i] = (uint32_t)read_u64(file, &at);
            bool eq = ct_types_match(rules, nodes[..nn], params[..np], locks[..nl], ia, ib);
            put_bool(&out, eq);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'F') {
            size_t nn = (size_t)read_u64(file, &at);
            size_t np = (size_t)read_u64(file, &at);
            size_t nl = (size_t)read_u64(file, &at);
            size_t nr = (size_t)read_u64(file, &at);
            size_t nf = (size_t)read_u64(file, &at);
            uint32_t from = (uint32_t)read_u64(file, &at);
            uint32_t to = (uint32_t)read_u64(file, &at);
            if (nn > MAX_NODES || np > MAX_PARAMS || nl > MAX_LOCKS || nr > MAX_RECORDS || nf > MAX_FIELDS) return 16;
            for (size_t i = 0; i < nn; ++i) nodes[i] = read_type_node(file, &at);
            for (size_t i = 0; i < np; ++i) params[i] = (struct CtParamNode){ .type_idx = (uint32_t)read_u64(file, &at) };
            for (size_t i = 0; i < nl; ++i) locks[i] = (uint32_t)read_u64(file, &at);
            for (size_t i = 0; i < nr; ++i) {
                uint32_t rid = (uint32_t)read_u64(file, &at);
                uint32_t fs = (uint32_t)read_u64(file, &at);
                uint32_t fc = (uint32_t)read_u64(file, &at);
                bool ic = read_u64(file, &at) != 0ULL;
                bool io = read_u64(file, &at) != 0ULL;
                records[i] = (struct CtRecordNode){
                    .record_id = rid,
                    .field_start = fs,
                    .field_count = fc,
                    .is_cell = ic,
                    .is_opaque = io,
                };
            }
            for (size_t i = 0; i < nf; ++i) fields[i] = (struct CtFieldNode){ .type_idx = (uint32_t)read_u64(file, &at) };
            struct CtRefRelation rel = ct_ref_relation(nodes[..nn], params[..np], locks[..nl],
                                                       records[..nr], fields[..nf], from, to);
            put_bool(&out, rel.copied);
            put(&out, (uint8_t)' ');
            put_bool(&out, rel.derived);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'E') {
            struct CtTarget t = read_target(file, &at);
            size_t ne = (size_t)read_u64(file, &at);
            uint32_t root = (uint32_t)read_u64(file, &at);
            if (ne > MAX_EXPRS) return 17;
            for (size_t i = 0; i < ne; ++i) {
                enum CtExprOp eop = (enum CtExprOp)read_u64(file, &at);
                uint32_t lhs = (uint32_t)read_u64(file, &at);
                uint32_t rhs = (uint32_t)read_u64(file, &at);
                enum CtTypeKind tk = (enum CtTypeKind)read_u64(file, &at);
                enum CtPrimKind tp = (enum CtPrimKind)read_u64(file, &at);
                bool hei = read_u64(file, &at) != 0ULL;
                enum CtPrimKind eu = (enum CtPrimKind)read_u64(file, &at);
                uint32_t bib = (uint32_t)read_u64(file, &at);
                bool biu = read_u64(file, &at) != 0ULL;
                bool is_bf = read_u64(file, &at) != 0ULL;
                uint8_t bw = (uint8_t)read_u64(file, &at);
                exprs[i] = (struct CtExprNode){
                    .op = eop,
                    .lhs = lhs,
                    .rhs = rhs,
                    .ty_kind = tk,
                    .ty_prim = tp,
                    .has_enum_info = hei,
                    .enum_underlying = eu,
                    .bitint_bits = bib,
                    .bitint_is_unsigned = biu,
                    .is_bitfield = is_bf,
                    .bit_width = bw,
                };
            }
            struct CtValResult r = ct_eval_expr_type(t, exprs[..ne], root, scratch[..ne]);
            put_u64(&out, (uint64_t)r.source);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.source_node);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.kind);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.prim);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.has_enum_info);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.enum_underlying);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.bitint_bits);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.bitint_is_unsigned);
            put(&out, (uint8_t)'\n');
        } else {
            return 18;
        }
    }

    flush(&out);
    return 0;
}

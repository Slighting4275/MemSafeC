/*
 * Runs src/front/parse.sc itself on both --backend=filcc and --backend=native.
 * Reads binary-safe query records from argv[1]:
 *   C <has_data> <len> <last_kind> <pos> <offset>\n
 *   T <n> <check_len>\n <k0> ... <k_{n-1}>\n
 *   B <off> <len> <first_val> <pos> <half_closed>\n
 *   G <cur_cap> <elem_size> <init_cap>\n
 *   O <tok_kind>\n
 *   N <name_len>\n<name_bytes>
 *   P <long_cnt> <void> <bool> <float> <double> <char> <short> <int> <signed> <unsigned>\n
 *   W <width> <is_unsigned>\n
 *   M <hc> <hg> <rlc> <hf> <ac> <ag> <ar> <af> <lt_cnt>\n
 *   L <sym> <n> <count>\n <v0> ... <v_{n-1}>\n
 *   E <mag> <neg> <rhs_mag> <rhs_neg> <l_lc> <l_u> <r_lc> <r_u>\n
 *   D <t0> <t1> <t2> <t3> <is_call> <is_init> <has_cast> <c> <p> <tb> <df> <dpf> <lt>\n
 *   F <cap> <file_id> <count>\n
 *   X <mode> <c_ty> <c_ex> <c_st> <c_dc> <c_tid> <c_eid> <c_sid> <c_did>
 *     <c_par> <c_ini> <c_gen> <c_fld> <c_ev> <c_sw> <c_lt> <c_msg> <c_scr> <c_td> <c_ltg>
 *     <pos> <hc> <rdepth> <rlim> <preset> <ntoks> <ntdefs>\n
 *     (followed by token records, and typedef syms for mode 2)
 *
 * With a second argument ("tag_empty", "tag_short", "locks_oob", "tail_oob",
 * "typedef_oob", "type_pool_oob", "expr_pool_oob", "stmt_pool_oob",
 * "decl_pool_oob", "field_pool_oob", "enum_pool_oob", "switch_pool_oob", or
 * "starts_type_oob"), prints "past " and executes a deliberate out-of-bounds
 * slice access inside parse.sc that must trap identically on both backends.
 */
#include "front/parse.sc"

static constexpr size_t MAX_FILE = 131072;
static constexpr size_t MAX_BUF = 256;
static constexpr size_t MAX_LIST = 32;
static constexpr size_t MAX_TOKS = 192;
static constexpr size_t MAX_POOL = 64;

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

static void put_i64(struct Output *out, int64_t value) {
    if (value < 0) {
        put(out, '-');
        uint64_t mag = (uint64_t)0ULL - (uint64_t)value;
        put_u64(out, mag);
    } else {
        put_u64(out, (uint64_t)value);
    }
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

static bool same_word(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static int reach_past(const uint8_t[_Slice] mode) {
    uint8_t buf[32] = {};
    uint32_t ids[2] = { 1U, 2U };
    enum ParseTokKind kinds[2] = { PARSE_TOK_IDENT, PARSE_TOK_EOF };
    struct ParseTypeNode tbuf[2] = {};
    struct ParseExprNode ebuf[2] = {};
    struct ParseStmtNode sbuf[2] = {};
    struct ParseDeclNode dbuf[2] = {};
    struct ParseFieldDecl fbuf[2] = {};
    struct ParseEnumVariant evbuf[2] = {};
    struct ParseSwitchCase swbuf[2] = {};
    struct ParseTok ptoks[2] = {
        { .kind = PARSE_TOK_IDENT, .sym = 99U },
        { .kind = PARSE_TOK_EOF },
    };
    sc_print("past ");
    if (same_word(mode, "tag_empty")) {
        size_t n = parse_write_local_tag_exact(1U, 0U, buf[..0]);
        sc_print_u64(n);
        return 5;
    }
    if (same_word(mode, "tag_short")) {
        size_t n = parse_write_local_tag_exact(1U, 0U, buf[..16]);
        sc_print_u64(n);
        return 6;
    }
    if (same_word(mode, "locks_oob")) {
        bool hit = parse_lock_list_contains(ids[..1], 2U, 99U);
        sc_print_u64(hit ? 1 : 0);
        return 7;
    }
    if (same_word(mode, "tail_oob")) {
        bool ok = parse_check_stream_tail(kinds[..1], 2U);
        sc_print_u64(ok ? 1 : 0);
        return 8;
    }
    if (same_word(mode, "typedef_oob")) {
        bool hit = parse_typedef_list_contains(ids[..1], 2U, 99U);
        sc_print_u64(hit ? 1 : 0);
        return 9;
    }
    if (same_word(mode, "type_pool_oob")) {
        struct ParseTypeNode n = parse_type_node_at(tbuf[..1], 1U);
        sc_print_u64((uint64_t)n.kind);
        return 11;
    }
    if (same_word(mode, "expr_pool_oob")) {
        struct ParseExprNode n = parse_expr_node_at(ebuf[..1], 1U);
        sc_print_u64((uint64_t)n.kind);
        return 12;
    }
    if (same_word(mode, "stmt_pool_oob")) {
        struct ParseStmtNode n = parse_stmt_node_at(sbuf[..1], 1U);
        sc_print_u64((uint64_t)n.kind);
        return 13;
    }
    if (same_word(mode, "decl_pool_oob")) {
        struct ParseDeclNode n = parse_decl_node_at(dbuf[..1], 1U);
        sc_print_u64((uint64_t)n.kind);
        return 14;
    }
    if (same_word(mode, "field_pool_oob")) {
        struct ParseFieldDecl n = parse_field_decl_at(fbuf[..1], 1U);
        sc_print_u64(n.name);
        return 15;
    }
    if (same_word(mode, "enum_pool_oob")) {
        struct ParseEnumVariant n = parse_enum_variant_at(evbuf[..1], 1U);
        sc_print_u64(n.name);
        return 16;
    }
    if (same_word(mode, "switch_pool_oob")) {
        struct ParseSwitchCase n = parse_switch_case_at(swbuf[..1], 1U);
        sc_print_u64(n.stmt_count);
        return 17;
    }
    if (same_word(mode, "starts_type_oob")) {
        bool ok = parse_starts_type_at(ptoks[..2], 0U, ids[..1], 2U);
        sc_print_u64(ok ? 1 : 0);
        return 18;
    }
    return 10;
}

static void put_res_summary(struct Output *out, struct ParseResult r) {
    put_u64(out, (uint64_t)r.status);
    put(out, ' ');
    put_u64(out, (uint64_t)r.grow_pool);
    put(out, ' ');
    put_u64(out, r.grow_need);
    put(out, ' ');
    put_u64(out, (uint64_t)r.err_kind);
    put(out, ' ');
    put_u64(out, r.err_span.offset);
    put(out, ' ');
    put_u64(out, r.err_span.len);
    put(out, ' ');
    put_u64(out, r.end_pos);
    put(out, ' ');
    put_u64(out, r.end_half_closed);
    put(out, ' ');
    put_u64(out, r.types_used);
    put(out, ' ');
    put_u64(out, r.exprs_used);
    put(out, ' ');
    put_u64(out, r.stmts_used);
    put(out, ' ');
    put_u64(out, r.decls_used);
    put(out, ' ');
    put_u64(out, r.type_ids_used);
    put(out, ' ');
    put_u64(out, r.expr_ids_used);
    put(out, ' ');
    put_u64(out, r.stmt_ids_used);
    put(out, ' ');
    put_u64(out, r.decl_ids_used);
    put(out, ' ');
    put_u64(out, r.params_used);
    put(out, ' ');
    put_u64(out, r.init_items_used);
    put(out, ' ');
    put_u64(out, r.generic_assocs_used);
    put(out, ' ');
    put_u64(out, r.fields_used);
    put(out, ' ');
    put_u64(out, r.enum_variants_used);
    put(out, ' ');
    put_u64(out, r.switch_cases_used);
    put(out, ' ');
    put_u64(out, r.lifetimes_used);
    put(out, ' ');
    put_u64(out, r.msg_parts_used);
    put(out, ' ');
    put_u64(out, r.typedefs_used);
    put(out, ' ');
    put_u64(out, r.local_tags_used);
    put(out, ' ');
    put_u64(out, r.final_depth);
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

    uint8_t work_buf[MAX_BUF] = {};
    uint32_t list_buf[MAX_LIST] = {};
    enum ParseTokKind kind_buf[MAX_LIST] = {};
    struct ParseTok tok_buf[MAX_TOKS] = {};
    uint32_t tdef_buf[MAX_POOL] = {};
    struct ParseLocalTag ltag_buf[MAX_POOL] = {};
    struct ParseTypeNode type_pool[MAX_POOL] = {};
    struct ParseExprNode expr_pool[MAX_POOL] = {};
    struct ParseStmtNode stmt_pool[MAX_POOL] = {};
    struct ParseDeclNode decl_pool[MAX_POOL] = {};
    uint32_t tid_pool[MAX_POOL] = {};
    uint32_t eid_pool[MAX_POOL] = {};
    uint32_t sid_pool[MAX_POOL] = {};
    uint32_t did_pool[MAX_POOL] = {};
    struct ParseParamNode param_pool[MAX_POOL] = {};
    struct ParseInitItemNode init_pool[MAX_POOL] = {};
    struct ParseGenericAssocNode gen_pool[MAX_POOL] = {};
    struct ParseFieldDecl field_pool[MAX_POOL] = {};
    struct ParseEnumVariant enum_pool[MAX_POOL] = {};
    struct ParseSwitchCase switch_pool[MAX_POOL] = {};
    uint32_t lt_pool[MAX_POOL] = {};
    uint32_t msg_pool[MAX_POOL] = {};
    uint32_t scr_pool[MAX_POOL] = {};

    struct Output out = {};
    size_t at = 0;

    while (at < file.len) {
        uint8_t tag = file[at];
        ++at;
        if (at < file.len && (file[at] == ' ' || file[at] == '\n')) ++at;

        if (tag == (uint8_t)'C') {
            bool has_data = read_u64(file, &at) != 0;
            size_t len = (size_t)read_u64(file, &at);
            enum ParseTokKind last_kind = (enum ParseTokKind)read_u64(file, &at);
            size_t pos = (size_t)read_u64(file, &at);
            size_t offset = (size_t)read_u64(file, &at);
            put_text(&out, "C ");
            put_u64(&out, parse_stream_valid(has_data, len, last_kind) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_peek_idx(len, pos));
            put(&out, ' ');
            put_u64(&out, parse_peek_at_idx(len, pos, offset));
            put(&out, ' ');
            put_u64(&out, parse_advance_idx(len, pos));
            put(&out, '\n');
        } else if (tag == (uint8_t)'T') {
            size_t n = (size_t)read_u64(file, &at);
            size_t check_len = (size_t)read_u64(file, &at);
            if (n > MAX_LIST) return 11;
            for (size_t i = 0; i < n; ++i) kind_buf[i] = (enum ParseTokKind)read_u64(file, &at);
            put_text(&out, "T ");
            put_u64(&out, parse_check_stream_tail(kind_buf[..n], check_len) ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'B') {
            uint32_t off = (uint32_t)read_u64(file, &at);
            uint32_t len = (uint32_t)read_u64(file, &at);
            uint64_t fval = read_u64(file, &at);
            size_t pos = (size_t)read_u64(file, &at);
            size_t hc = (size_t)read_u64(file, &at);
            struct ParseRBracketSplit s = parse_split_rbracket(off, len, fval, pos, hc);
            put_text(&out, "B ");
            put_u64(&out, s.span_offset);
            put(&out, ' ');
            put_u64(&out, s.span_len);
            put(&out, ' ');
            put_u64(&out, s.next_half_closed);
            put(&out, ' ');
            put_u64(&out, s.advance ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'G') {
            size_t cap = (size_t)read_u64(file, &at);
            size_t esz = (size_t)read_u64(file, &at);
            size_t init = (size_t)read_u64(file, &at);
            struct ParseGrowPlan g = parse_plan_grow(cap, esz, init);
            put_text(&out, "G ");
            put_u64(&out, g.ok ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, g.new_cap);
            put(&out, ' ');
            put_u64(&out, g.bytes);
            put(&out, '\n');
        } else if (tag == (uint8_t)'O') {
            enum ParseTokKind k = (enum ParseTokKind)read_u64(file, &at);
            put_text(&out, "O ");
            put_i64(&out, (int64_t)parse_binop_prec(k));
            put(&out, ' ');
            put_u64(&out, parse_is_assign_tok(k) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_is_unary_prefix_tok(k) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_starts_type_tok(k) ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'N') {
            size_t len = (size_t)read_u64(file, &at);
            const uint8_t[_Slice] name = file[at..at + len];
            at += len;
            struct ParsePrimResult bp = parse_builtin_type_name(name);
            put_text(&out, "N ");
            put_u64(&out, bp.found ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, (uint64_t)bp.prim);
            put(&out, ' ');
            put_u64(&out, parse_builtin_typedef_name(name) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_starts_string_prefix(name) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, (uint64_t)parse_attr_arguments(name));
            put(&out, ' ');
            put_u64(&out, (uint64_t)parse_sc_attr_kind(name));
            put(&out, ' ');
            put_u64(&out, (uint64_t)parse_special_ident_kind(name));
            put(&out, '\n');
        } else if (tag == (uint8_t)'P') {
            struct ParsePrimFlags pf = {
                .long_count = (uint8_t)read_u64(file, &at),
                .saw_void = read_u64(file, &at) != 0,
                .saw_bool = read_u64(file, &at) != 0,
                .saw_float = read_u64(file, &at) != 0,
                .saw_double = read_u64(file, &at) != 0,
                .saw_char = read_u64(file, &at) != 0,
                .saw_short = read_u64(file, &at) != 0,
                .saw_int = read_u64(file, &at) != 0,
                .saw_signed = read_u64(file, &at) != 0,
                .saw_unsigned = read_u64(file, &at) != 0,
            };
            struct ParsePrimResult r = parse_resolve_prim(pf);
            put_text(&out, "P ");
            put_u64(&out, r.found ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, (uint64_t)r.prim);
            put(&out, '\n');
        } else if (tag == (uint8_t)'W') {
            uint64_t width = read_u64(file, &at);
            bool is_u = read_u64(file, &at) != 0;
            put_text(&out, "W ");
            put_u64(&out, parse_bitint_valid(width, is_u) ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'M') {
            bool hc = read_u64(file, &at) != 0;
            bool hg = read_u64(file, &at) != 0;
            uint8_t rlc = (uint8_t)read_u64(file, &at);
            bool hf = read_u64(file, &at) != 0;
            bool ac = read_u64(file, &at) != 0;
            bool ag = read_u64(file, &at) != 0;
            bool ar = read_u64(file, &at) != 0;
            bool af = read_u64(file, &at) != 0;
            size_t ltc = (size_t)read_u64(file, &at);
            put_text(&out, "M ");
            put_u64(&out, (uint64_t)parse_check_misplaced_attrs(hc, hg, rlc, hf, ac, ag, ar, af));
            put(&out, ' ');
            put_u64(&out, parse_check_lock_limit(rlc) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_check_lifetime_limit(ltc) ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'L') {
            uint32_t sym = (uint32_t)read_u64(file, &at);
            size_t n = (size_t)read_u64(file, &at);
            size_t cnt = (size_t)read_u64(file, &at);
            if (n > MAX_LIST) return 12;
            for (size_t i = 0; i < n; ++i) list_buf[i] = (uint32_t)read_u64(file, &at);
            put_text(&out, "L ");
            put_u64(&out, parse_lock_list_contains(list_buf[..n], (uint8_t)cnt, sym) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_typedef_list_contains(list_buf[..n], cnt, sym) ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'E') {
            uint64_t mag = read_u64(file, &at);
            bool neg = read_u64(file, &at) != 0;
            uint64_t rmag = read_u64(file, &at);
            bool rneg = read_u64(file, &at) != 0;
            uint8_t llc = (uint8_t)read_u64(file, &at);
            bool lu = read_u64(file, &at) != 0;
            uint8_t rlc = (uint8_t)read_u64(file, &at);
            bool ru = read_u64(file, &at) != 0;
            struct ParseEnumVal lv = parse_enum_literal_val(mag, neg);
            struct ParseEnumVal rv = parse_enum_literal_val(rmag, rneg);
            struct ParseEnumVal dv = { .value = 0, .ok = false };
            struct ParseEnumVal nv = { .value = 0, .ok = false };
            if (lv.ok && rv.ok) {
                dv = parse_enum_diff_val(lv.value, mag, llc, lu, rv.value, rmag, rlc, ru);
            }
            if (lv.ok) {
                nv = parse_enum_next_val(lv.value);
            }
            put_text(&out, "E ");
            put_u64(&out, lv.ok ? 1 : 0);
            put(&out, ' ');
            put_i64(&out, lv.value);
            put(&out, ' ');
            put_u64(&out, dv.ok ? 1 : 0);
            put(&out, ' ');
            put_i64(&out, dv.value);
            put(&out, ' ');
            put_u64(&out, nv.ok ? 1 : 0);
            put(&out, ' ');
            put_i64(&out, nv.value);
            put(&out, '\n');
        } else if (tag == (uint8_t)'D') {
            enum ParseTokKind t0 = (enum ParseTokKind)read_u64(file, &at);
            enum ParseTokKind t1 = (enum ParseTokKind)read_u64(file, &at);
            enum ParseTokKind t2 = (enum ParseTokKind)read_u64(file, &at);
            enum ParseTokKind t3 = (enum ParseTokKind)read_u64(file, &at);
            bool is_call = read_u64(file, &at) != 0;
            bool is_init = read_u64(file, &at) != 0;
            bool has_cast = read_u64(file, &at) != 0;
            bool c = read_u64(file, &at) != 0;
            bool p = read_u64(file, &at) != 0;
            bool tb = read_u64(file, &at) != 0;
            bool df = read_u64(file, &at) != 0;
            bool dpf = read_u64(file, &at) != 0;
            size_t lt = (size_t)read_u64(file, &at);
            put_text(&out, "D ");
            put_u64(&out, (uint64_t)parse_check_trailing_comma(t0, is_call));
            put(&out, ' ');
            put_u64(&out, parse_generic_bare_init_rejected(is_init, has_cast) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_is_local_record_fwd(t0, t1, t2) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_is_top_record_start(t0, t1, t2, t3) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_record_fwd_attrs_ok(c, p, tb, df, dpf, lt) ? 1 : 0);
            put(&out, ' ');
            put_u64(&out, parse_is_standalone_enum_start(t0, t1, t2) ? 1 : 0);
            put(&out, '\n');
        } else if (tag == (uint8_t)'F') {
            size_t cap = (size_t)read_u64(file, &at);
            uint32_t fid = (uint32_t)read_u64(file, &at);
            size_t cnt = (size_t)read_u64(file, &at);
            if (cap > MAX_BUF) return 13;
            struct ParseFormatResult r = parse_format_local_tag(fid, cnt, work_buf[..cap]);
            put_text(&out, "F ");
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
        } else if (tag == (uint8_t)'X') {
            uint32_t mode = (uint32_t)read_u64(file, &at);
            size_t c_ty = (size_t)read_u64(file, &at);
            size_t c_ex = (size_t)read_u64(file, &at);
            size_t c_st = (size_t)read_u64(file, &at);
            size_t c_dc = (size_t)read_u64(file, &at);
            size_t c_tid = (size_t)read_u64(file, &at);
            size_t c_eid = (size_t)read_u64(file, &at);
            size_t c_sid = (size_t)read_u64(file, &at);
            size_t c_did = (size_t)read_u64(file, &at);
            size_t c_par = (size_t)read_u64(file, &at);
            size_t c_ini = (size_t)read_u64(file, &at);
            size_t c_gen = (size_t)read_u64(file, &at);
            size_t c_fld = (size_t)read_u64(file, &at);
            size_t c_ev = (size_t)read_u64(file, &at);
            size_t c_sw = (size_t)read_u64(file, &at);
            size_t c_lt = (size_t)read_u64(file, &at);
            size_t c_msg = (size_t)read_u64(file, &at);
            size_t c_scr = (size_t)read_u64(file, &at);
            size_t c_td = (size_t)read_u64(file, &at);
            size_t c_ltg = (size_t)read_u64(file, &at);
            size_t pos = (size_t)read_u64(file, &at);
            size_t hc = (size_t)read_u64(file, &at);
            uint32_t rdepth = (uint32_t)read_u64(file, &at);
            uint32_t rlim = (uint32_t)read_u64(file, &at);
            bool preset = read_u64(file, &at) != 0;
            size_t ntoks = (size_t)read_u64(file, &at);
            size_t ntdefs = (size_t)read_u64(file, &at);
            if (c_ty > MAX_POOL || c_ex > MAX_POOL || c_st > MAX_POOL || c_dc > MAX_POOL ||
                c_tid > MAX_POOL || c_eid > MAX_POOL || c_sid > MAX_POOL || c_did > MAX_POOL ||
                c_par > MAX_POOL || c_ini > MAX_POOL || c_gen > MAX_POOL || c_fld > MAX_POOL ||
                c_ev > MAX_POOL || c_sw > MAX_POOL || c_lt > MAX_POOL || c_msg > MAX_POOL ||
                c_scr > MAX_POOL || c_td > MAX_POOL || c_ltg > MAX_POOL ||
                ntoks > MAX_TOKS || ntdefs > MAX_POOL) {
                return 15;
            }
            for (size_t i = 0; i < ntoks; ++i) {
                enum ParseTokKind tk = (enum ParseTokKind)read_u64(file, &at);
                uint32_t fid = (uint32_t)read_u64(file, &at);
                uint32_t off = (uint32_t)read_u64(file, &at);
                uint32_t slen = (uint32_t)read_u64(file, &at);
                uint32_t sym = (uint32_t)read_u64(file, &at);
                uint64_t ival = read_u64(file, &at);
                uint8_t flags = (uint8_t)read_u64(file, &at);
                uint8_t ilc = (uint8_t)read_u64(file, &at);
                enum ParsePrimKind bprim = (enum ParsePrimKind)read_u64(file, &at);
                enum ParseAttrArgs sarg = (enum ParseAttrArgs)read_u64(file, &at);
                enum ParseScAttrKind scak = (enum ParseScAttrKind)read_u64(file, &at);
                enum ParseSpecialIdent spid = (enum ParseSpecialIdent)read_u64(file, &at);
                tok_buf[i] = (struct ParseTok){
                    .span = { .file_id = fid, .offset = off, .len = slen, .macro_origin = 0U },
                    .int_val = ival,
                    .sym = sym,
                    .kind = tk,
                    .int_long_count = ilc,
                    .builtin_prim = bprim,
                    .std_attr_args = sarg,
                    .sc_attr_kind = scak,
                    .special_ident = spid,
                    .int_is_unsigned = (flags & 1U) != 0U,
                    .int_is_decimal = (flags & 2U) != 0U,
                    .has_leading_space = (flags & 4U) != 0U,
                    .is_builtin_type = (flags & 8U) != 0U,
                    .is_builtin_typedef = (flags & 16U) != 0U,
                    .is_string_prefix = (flags & 32U) != 0U,
                };
            }
            for (size_t i = 0; i < ntdefs; ++i) tdef_buf[i] = (uint32_t)read_u64(file, &at);
            struct ParsePools pools = {
                .toks = tok_buf[..ntoks],
                .types = type_pool[..c_ty],
                .exprs = expr_pool[..c_ex],
                .stmts = stmt_pool[..c_st],
                .decls = decl_pool[..c_dc],
                .type_ids = tid_pool[..c_tid],
                .expr_ids = eid_pool[..c_eid],
                .stmt_ids = sid_pool[..c_sid],
                .decl_ids = did_pool[..c_did],
                .params = param_pool[..c_par],
                .init_items = init_pool[..c_ini],
                .generic_assocs = gen_pool[..c_gen],
                .fields = field_pool[..c_fld],
                .enum_variants = enum_pool[..c_ev],
                .switch_cases = switch_pool[..c_sw],
                .lifetimes = lt_pool[..c_lt],
                .msg_parts = msg_pool[..c_msg],
                .scratch_ids = scr_pool[..c_scr],
                .typedefs = tdef_buf[..c_td],
                .local_tags = ltag_buf[..c_ltg],
            };
            struct ParseInput in = {
                .pos = pos,
                .half_closed = hc,
                .recursion_depth = rdepth,
                .recursion_limit = rlim,
                .preset_exceeded = preset,
            };
            put_text(&out, "X ");
            if (mode == 0U) {
                struct ParseResult r = parse_translation_unit(&pools, in);
                put_res_summary(&out, r);
                if (r.status == PARSE_OK) {
                    for (uint32_t i = 0U; i < r.decl_ids_used; ++i) {
                        uint32_t did = did_pool[(size_t)i];
                        struct ParseDeclNode d = parse_decl_node_at(decl_pool[..r.decls_used], did);
                        put(&out, ' ');
                        put_u64(&out, (uint64_t)d.kind);
                        put(&out, ':');
                        put_u64(&out, d.name);
                        put(&out, ':');
                        put_u64(&out, d.tok_start);
                        put(&out, ':');
                        put_u64(&out, d.tok_len);
                        put(&out, ':');
                        put_u64(&out, d.list_count);
                    }
                    if (r.stmts_used > 0U) {
                        struct ParseStmtNode s0 = parse_stmt_node_at(stmt_pool[..r.stmts_used], r.stmts_used - 1U);
                        put(&out, ' ');
                        put_u64(&out, (uint64_t)s0.kind);
                    }
                    if (r.fields_used > 0U) {
                        struct ParseFieldDecl f0 = parse_field_decl_at(field_pool[..r.fields_used], 0U);
                        put(&out, ' ');
                        put_u64(&out, f0.name);
                    }
                    if (r.enum_variants_used > 0U) {
                        struct ParseEnumVariant ev0 = parse_enum_variant_at(enum_pool[..r.enum_variants_used], 0U);
                        put(&out, ' ');
                        put_i64(&out, ev0.value);
                    }
                    if (r.switch_cases_used > 0U) {
                        struct ParseSwitchCase sw0 = parse_switch_case_at(switch_pool[..r.switch_cases_used], 0U);
                        put(&out, ' ');
                        put_u64(&out, sw0.fallthrough ? 1 : 0);
                    }
                    if (r.types_used > 0U) {
                        struct ParseTypeNode t0 = parse_type_node_at(type_pool[..r.types_used], 0U);
                        put(&out, ' ');
                        put_u64(&out, (uint64_t)t0.kind);
                    }
                    if (r.exprs_used > 0U) {
                        struct ParseExprNode e0 = parse_expr_node_at(expr_pool[..r.exprs_used], 0U);
                        put(&out, ' ');
                        put_u64(&out, (uint64_t)e0.kind);
                    }
                }
            } else if (mode == 1U) {
                struct ParseResult r = parse_message_parts(&pools, in);
                put_res_summary(&out, r);
                for (uint32_t i = 0U; r.status == PARSE_OK && i < r.msg_parts_used; ++i) {
                    put(&out, ' ');
                    put_u64(&out, msg_pool[(size_t)i]);
                }
            } else if (mode == 2U) {
                bool st = parse_starts_type_at(tok_buf[..ntoks], pos, tdef_buf[..ntdefs], ntdefs);
                put_u64(&out, st ? 1 : 0);
            } else {
                return 16;
            }
            put(&out, '\n');
        } else {
            return 14;
        }
    }

    flush(&out);
    return 0;
}

/*
 * Runs src/mir/lower.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1] exercising all 36 exported functions
 * (22 Stage 18a + 14 Stage 18b Tier 2 Ranks #1-#6).
 *
 * With a second argument (16 OOB slice-trap probes), prints "past " and
 * executes a deliberate out-of-bounds slice access inside lower.sc that must
 * trap identically on both backends.
 */
#include "mir/lower.sc"

static constexpr size_t MAX_FILE = 524288U;
static constexpr size_t MAX_BLOCKS = 128U;
static constexpr size_t MAX_ENUMS = 128U;
static constexpr size_t MAX_FIELDS = 128U;
static constexpr size_t MAX_STEPS = 64U;
static constexpr size_t MAX_NODES = 128U;
static constexpr size_t MAX_ARGS = 128U;
static constexpr size_t MAX_DECLS = 128U;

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

static struct MirPlaceCore read_place(const uint8_t[_Slice] file, size_t *at) {
    struct MirPlaceCore p = {};
    p.local = (uint32_t)read_u64(file, at);
    p.field_depth = (uint8_t)read_u64(file, at);
    p.overlap_at = (uint8_t)read_u64(file, at);
    p.has_deref = read_u64(file, at) != 0ULL;
    p.has_index = read_u64(file, at) != 0ULL;
    for (size_t i = 0U; i < 8U; ++i) {
        p.fields[i] = (uint32_t)read_u64(file, at);
    }
    return p;
}

static int run_trap(const uint8_t[_Slice] name) {
    sc_print("past ");
    if (same_word(name, "bfs_short_seen")) {
        struct MirTermDesc terms[2] = {
            { .kind = MIR_TERM_GOTO, .target = 1U, .false_target = 0U },
            { .kind = MIR_TERM_RETURN, .target = 0U, .false_target = 0U },
        };
        uint8_t seen[1] = {};
        uint32_t queue[2] = {};
        sc_print_u64((uint64_t)mir_check_fallthrough_bfs(terms[..2], 0U, seen[..1], queue[..2]));
        return 5;
    }
    if (same_word(name, "bfs_short_queue")) {
        struct MirTermDesc terms[2] = {
            { .kind = MIR_TERM_GOTO, .target = 1U, .false_target = 0U },
            { .kind = MIR_TERM_RETURN, .target = 0U, .false_target = 0U },
        };
        uint8_t seen[2] = {};
        uint32_t queue[1] = {};
        sc_print_u64((uint64_t)mir_check_fallthrough_bfs(terms[..2], 0U, seen[..2], queue[..1]));
        return 6;
    }
    if (same_word(name, "borrow_short_place")) {
        const struct MirBorrowThroughIn in = {
            .local_count = 4U,
            .storage_local = 1U,
            .storage_has_deref = true,
            .place_local = 0U,
            .place_field_depth = 3U,
            .place_overlap_at = 0U,
            .place_has_index = false,
            .has_holder = true,
            .holder_kind = MIR_EXPR_MEMBER,
            .holder_extracted = true,
            .holder_field_depth = 1U,
        };
        const uint32_t place_fields[2] = { 10U, 20U };
        uint32_t out_fields[8] = {};
        const struct MirBorrowThroughOut r = mir_borrow_through_project(in, place_fields[..2], out_fields[..8]);
        sc_print_u64((uint64_t)r.field_depth);
        return 7;
    }
    if (same_word(name, "borrow_short_out")) {
        const struct MirBorrowThroughIn in = {
            .local_count = 4U,
            .storage_local = 1U,
            .storage_has_deref = true,
            .place_local = 0U,
            .place_field_depth = 4U,
            .place_overlap_at = 0U,
            .place_has_index = false,
            .has_holder = true,
            .holder_kind = MIR_EXPR_MEMBER,
            .holder_extracted = true,
            .holder_field_depth = 1U,
        };
        const uint32_t place_fields[8] = { 1U, 2U, 3U, 4U, 0U, 0U, 0U, 0U };
        uint32_t out_fields[2] = {};
        const struct MirBorrowThroughOut r = mir_borrow_through_project(in, place_fields[..8], out_fields[..2]);
        sc_print_u64((uint64_t)r.field_depth);
        return 8;
    }
    if (same_word(name, "enum_short_slice")) {
        const struct MirEnumValDesc vals[1] = { { .name_sym = 1U, .value = 7 } };
        const struct MirEnumLookupOut r = mir_lookup_enum_val(vals[..1], 2U, 99U);
        sc_print_u64(r.found ? 1ULL : 0ULL);
        return 9;
    }
    if (same_word(name, "variant_short_slice")) {
        const struct MirVariantDesc fields[1] = { { .name_sym = 1U, .is_union_variant = true } };
        sc_print_u64((uint64_t)mir_find_variant_idx(fields[..1], 2U, 99U));
        return 10;
    }
    if (same_word(name, "move_short_steps")) {
        const struct MirPlaceStep steps[1] = {
            { .kind = MIR_EXPR_INDEX, .is_array_param = false, .is_arrow = false,
              .unary_op = MIR_TOK_EOF, .index_base_ty_kind = MIR_TY_ARRAY },
        };
        sc_print_u64((uint64_t)mir_reject_move_plan(true, false, true, true, steps[..1], 2U));
        return 11;
    }
    if (same_word(name, "rewrite_short_visited")) {
        const struct MirRewriteNode nodes[2] = {
            { .kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQ, .place_base_idx = MIR_NONE_VAL,
              .child_start = 0U, .child_count = 1U, .aux_idx = 1U },
            { .kind = MIR_EXPR_IDENT, .op = MIR_TOK_EOF, .ident_sym = 5U,
              .place_base_idx = MIR_NONE_VAL, .aux_idx = MIR_NONE_VAL },
        };
        const struct MirRewriteArg args[1] = { { .node_idx = 1U } };
        uint32_t wl[2] = {};
        uint8_t vis[1] = {};
        sc_print_u64(mir_may_rewrite_worklist(nodes[..2], args[..1], 0U, 99U, false, wl[..2], vis[..1]) ? 1ULL : 0ULL);
        return 13;
    }
    if (same_word(name, "rewrite_short_worklist")) {
        const struct MirRewriteNode nodes[2] = {
            { .kind = MIR_EXPR_BINARY, .op = MIR_TOK_EQEQ, .place_base_idx = MIR_NONE_VAL,
              .child_start = 0U, .child_count = 1U, .aux_idx = 1U },
            { .kind = MIR_EXPR_IDENT, .op = MIR_TOK_EOF, .ident_sym = 5U,
              .place_base_idx = MIR_NONE_VAL, .aux_idx = MIR_NONE_VAL },
        };
        const struct MirRewriteArg args[1] = { { .node_idx = 1U } };
        uint32_t wl[1] = {};
        uint8_t vis[2] = {};
        sc_print_u64(mir_may_rewrite_worklist(nodes[..2], args[..1], 0U, 99U, false, wl[..1], vis[..2]) ? 1ULL : 0ULL);
        return 14;
    }
    if (same_word(name, "owner_short_stack")) {
        const struct MirOwnerNode nodes[3] = {
            { .kind = MIR_EXPR_TERNARY, .has_temporary = false, .first_idx = 1U, .second_idx = 2U },
            { .kind = MIR_EXPR_IDENT, .has_temporary = false, .first_idx = MIR_NONE_VAL, .second_idx = MIR_NONE_VAL },
            { .kind = MIR_EXPR_IDENT, .has_temporary = true, .first_idx = MIR_NONE_VAL, .second_idx = MIR_NONE_VAL },
        };
        uint32_t stack[1] = {};
        sc_print_u64((uint64_t)mir_selected_owner_idx(nodes[..3], 0U, stack[..1]));
        return 15;
    }
    if (same_word(name, "drop_short_steps")) {
        const struct MirDropLevel levels[1] = { { .field_start = 0U, .field_count = 3U, .moved_sym = 1U } };
        const struct MirDropField fields[3] = {
            { .name_sym = 1U, .is_owned = true },
            { .name_sym = 2U, .is_owned = true },
            { .name_sym = 3U, .is_owned = true },
        };
        struct MirDropStep steps[1] = {};
        sc_print_u64((uint64_t)mir_drop_beside_plan(levels[..1], fields[..3], steps[..1]));
        return 16;
    }
    if (same_word(name, "collect_short_out")) {
        const struct MirSelectNode nodes[3] = {
            { .kind = MIR_EXPR_TERNARY, .expr_ty_kind = MIR_TY_ARRAY, .base_idx = MIR_NONE_VAL,
              .then_idx = 1U, .else_idx = 2U },
            { .kind = MIR_EXPR_TERNARY, .expr_ty_kind = MIR_TY_ARRAY, .base_idx = MIR_NONE_VAL,
              .then_idx = MIR_NONE_VAL, .else_idx = MIR_NONE_VAL },
            { .kind = MIR_EXPR_IDENT, .expr_ty_kind = MIR_TY_ARRAY, .base_idx = MIR_NONE_VAL,
              .then_idx = MIR_NONE_VAL, .else_idx = MIR_NONE_VAL },
        };
        uint32_t wl[3] = {};
        uint32_t sel[1] = {};
        sc_print_u64((uint64_t)mir_collect_selects_plan(nodes[..3], 0U, wl[..3], sel[..1]));
        return 17;
    }
    if (same_word(name, "borrow_sel_short_out")) {
        const struct MirBorrowBlockDesc blks[2] = {
            { .block_id = 1U, .stmt_start = 0U, .stmt_count = 1U },
            { .block_id = 2U, .stmt_start = 1U, .stmt_count = 1U },
        };
        const struct MirBorrowStmtDesc stmts[2] = {
            { .is_ref_address = true, .dst_local = 5U, .src_local = 1U, .span = { 1U, 10U, 2U } },
            { .is_ref_address = true, .dst_local = 5U, .src_local = 2U, .span = { 1U, 20U, 2U } },
        };
        struct MirBorrowEmitPlan out[1] = {};
        sc_print_u64((uint64_t)mir_borrow_selected_plan(
            blks[..2], stmts[..2], 5U, 10U,
            (struct MirSpanCore){ 1U, 10U, 2U }, (struct MirSpanCore){ 1U, 20U, 2U }, out[..1]));
        return 18;
    }
    if (same_word(name, "hold_short_out")) {
        const struct MirHoldOwnerCand cands[2] = {
            { .ty_kind = MIR_TY_PTR, .is_owned = true, .value_may_rewrite = true, .place_extracted = true },
            { .ty_kind = MIR_TY_SLICE, .is_owned = true, .value_may_rewrite = true, .place_extracted = true },
        };
        uint32_t out[1] = {};
        sc_print_u64((uint64_t)mir_hold_owners_plan(cands[..2], out[..1]));
        return 19;
    }
    if (same_word(name, "finish_short_out")) {
        const struct MirFinishMemberCand chain[2] = {
            { .kind = MIR_EXPR_MEMBER, .rhs_may_rewrite_root = true },
            { .kind = MIR_EXPR_MEMBER, .rhs_may_rewrite_root = true },
        };
        uint32_t out[1] = {};
        const struct MirFinishValueOut r = mir_finish_value_plan(false, false, chain[..2], out[..1]);
        sc_print_u64((uint64_t)r.check_count);
        return 20;
    }
    if (same_word(name, "tu_short_plans")) {
        const struct MirDeclDesc decls[2] = {
            { .kind = MIR_DECL_FUNC, .has_body = true, .emitted_name = 1U },
            { .kind = MIR_DECL_FUNC, .has_body = true, .emitted_name = 2U },
        };
        struct MirFuncPlanOut out[1] = {};
        const struct MirTuPlanSummary r = mir_plan_tu_funcs(decls[..2], out[..1]);
        sc_print_u64((uint64_t)r.func_count);
        return 21;
    }
    return 12;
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
            /* BFS: count entry [kind target false_target]* */
            const size_t count = (size_t)read_u64(file, &at);
            const uint32_t entry = (uint32_t)read_u64(file, &at);
            struct MirTermDesc terms[MAX_BLOCKS] = {};
            for (size_t i = 0U; i < count; ++i) {
                terms[i].kind = (enum MirTermKind)read_u64(file, &at);
                terms[i].target = (uint32_t)read_u64(file, &at);
                terms[i].false_target = (uint32_t)read_u64(file, &at);
            }
            uint8_t seen[MAX_BLOCKS] = {};
            uint32_t queue[MAX_BLOCKS] = {};
            const size_t reach = mir_check_fallthrough_bfs(
                terms[..count], entry, seen[..count], queue[..count]);
            put_u64(&out, (uint64_t)reach);
            for (size_t i = 0U; i < count; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)seen[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'N') {
            /* Null cmp plan */
            const struct MirNullCmpIn in = {
                .has_cond = read_u64(file, &at) != 0ULL,
                .cond_kind = (enum MirExprKind)read_u64(file, &at),
                .op = (enum MirTokKind)read_u64(file, &at),
                .lhs_kind = (enum MirExprKind)read_u64(file, &at),
                .lhs_local = (uint32_t)read_u64(file, &at),
                .rhs_kind = (enum MirExprKind)read_u64(file, &at),
                .rhs_local = (uint32_t)read_u64(file, &at),
            };
            const struct MirNullCmpOut r = mir_match_null_cmp_plan(in);
            put_bool(&out, r.matched);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.local);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.is_neq);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'S') {
            /* Tag test subject ok */
            const struct MirTagSubjectIn in = {
                .expr_kind = (enum MirExprKind)read_u64(file, &at),
                .base_kind = (enum MirExprKind)read_u64(file, &at),
                .is_arrow = read_u64(file, &at) != 0ULL,
                .has_base_type = read_u64(file, &at) != 0ULL,
                .base_type_kind = (enum MirTypeKind)read_u64(file, &at),
                .has_deref_type = read_u64(file, &at) != 0ULL,
                .deref_type_kind = (enum MirTypeKind)read_u64(file, &at),
                .is_tagged_union = read_u64(file, &at) != 0ULL,
                .field_sym = (uint32_t)read_u64(file, &at),
                .tagged_by_sym = (uint32_t)read_u64(file, &at),
            };
            put_bool(&out, mir_tag_test_subject_ok(in));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'E') {
            /* Enum lookup */
            const size_t count = (size_t)read_u64(file, &at);
            const uint32_t sym = (uint32_t)read_u64(file, &at);
            struct MirEnumValDesc vals[MAX_ENUMS] = {};
            for (size_t i = 0U; i < count; ++i) {
                vals[i].name_sym = (uint32_t)read_u64(file, &at);
                vals[i].value = (int64_t)read_u64(file, &at);
            }
            const struct MirEnumLookupOut r = mir_lookup_enum_val(vals[..count], count, sym);
            put_bool(&out, r.found);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.value);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'T') {
            /* Tag cmp plan */
            const struct MirTagCmpIn in = {
                .has_cond = read_u64(file, &at) != 0ULL,
                .cond_kind = (enum MirExprKind)read_u64(file, &at),
                .op = (enum MirTokKind)read_u64(file, &at),
                .subject_local = (uint32_t)read_u64(file, &at),
                .rhs_kind = (enum MirExprKind)read_u64(file, &at),
                .rhs_int_bits = read_u64(file, &at),
                .rhs_ident_sym = (uint32_t)read_u64(file, &at),
            };
            const size_t count = (size_t)read_u64(file, &at);
            struct MirEnumValDesc vals[MAX_ENUMS] = {};
            for (size_t i = 0U; i < count; ++i) {
                vals[i].name_sym = (uint32_t)read_u64(file, &at);
                vals[i].value = (int64_t)read_u64(file, &at);
            }
            const struct MirTagCmpOut r = mir_match_tag_cmp_plan(in, vals[..count], count);
            put_bool(&out, r.matched);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.local);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.tag_val);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'O') {
            /* Variant owner ok */
            const bool is_arrow = read_u64(file, &at) != 0ULL;
            const bool has_base = read_u64(file, &at) != 0ULL;
            const enum MirTypeKind bk = (enum MirTypeKind)read_u64(file, &at);
            const bool has_deref = read_u64(file, &at) != 0ULL;
            const enum MirTypeKind dk = (enum MirTypeKind)read_u64(file, &at);
            const bool tagged = read_u64(file, &at) != 0ULL;
            put_bool(&out, mir_variant_owner_ok(is_arrow, has_base, bk, has_deref, dk, tagged));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'V') {
            /* Find variant idx */
            const size_t count = (size_t)read_u64(file, &at);
            const uint32_t name_sym = (uint32_t)read_u64(file, &at);
            struct MirVariantDesc fields[MAX_FIELDS] = {};
            for (size_t i = 0U; i < count; ++i) {
                fields[i].name_sym = (uint32_t)read_u64(file, &at);
                fields[i].is_union_variant = read_u64(file, &at) != 0ULL;
            }
            put_u64(&out, (uint64_t)mir_find_variant_idx(fields[..count], count, name_sym));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'K') {
            /* Check variant plan */
            const bool has_var = read_u64(file, &at) != 0ULL;
            const bool skip = read_u64(file, &at) != 0ULL;
            const enum MirExprKind bk = (enum MirExprKind)read_u64(file, &at);
            const uint32_t bl = (uint32_t)read_u64(file, &at);
            const struct MirCheckVariantOut r = mir_check_variant_plan(has_var, skip, bk, bl);
            put_bool(&out, r.emit);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.subject);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'P') {
            /* Reject move behind ptr plan */
            const bool am = read_u64(file, &at) != 0ULL;
            const bool iu = read_u64(file, &at) != 0ULL;
            const bool io = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)mir_reject_move_behind_ptr_plan(am, iu, io));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'M') {
            /* Reject move plan */
            const bool am = read_u64(file, &at) != 0ULL;
            const bool iu = read_u64(file, &at) != 0ULL;
            const bool io = read_u64(file, &at) != 0ULL;
            const bool hi = read_u64(file, &at) != 0ULL;
            const size_t count = (size_t)read_u64(file, &at);
            struct MirPlaceStep steps[MAX_STEPS] = {};
            for (size_t i = 0U; i < count; ++i) {
                steps[i].kind = (enum MirExprKind)read_u64(file, &at);
                steps[i].is_array_param = read_u64(file, &at) != 0ULL;
                steps[i].is_arrow = read_u64(file, &at) != 0ULL;
                steps[i].unary_op = (enum MirTokKind)read_u64(file, &at);
                steps[i].index_base_ty_kind = (enum MirTypeKind)read_u64(file, &at);
            }
            put_u64(&out, (uint64_t)mir_reject_move_plan(am, iu, io, hi, steps[..count], count));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'A') {
            /* Same span */
            const struct MirSpanCore a = {
                .file_id = (uint32_t)read_u64(file, &at),
                .offset = (uint32_t)read_u64(file, &at),
                .len = (uint32_t)read_u64(file, &at),
            };
            const struct MirSpanCore b = {
                .file_id = (uint32_t)read_u64(file, &at),
                .offset = (uint32_t)read_u64(file, &at),
                .len = (uint32_t)read_u64(file, &at),
            };
            put_bool(&out, mir_same_span(a, b));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'C') {
            /* Computed place */
            const struct MirPlaceCore s = read_place(file, &at);
            const struct MirPlaceCore r = mir_computed_place(s);
            put_u64(&out, (uint64_t)r.local);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.field_depth);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.overlap_at);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.has_deref);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.has_index);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'R') {
            /* Borrow through project */
            const struct MirBorrowThroughIn in = {
                .local_count = (uint32_t)read_u64(file, &at),
                .storage_local = (uint32_t)read_u64(file, &at),
                .storage_has_deref = read_u64(file, &at) != 0ULL,
                .place_local = (uint32_t)read_u64(file, &at),
                .place_field_depth = (uint8_t)read_u64(file, &at),
                .place_overlap_at = (uint8_t)read_u64(file, &at),
                .place_has_index = read_u64(file, &at) != 0ULL,
                .has_holder = read_u64(file, &at) != 0ULL,
                .holder_kind = (enum MirExprKind)read_u64(file, &at),
                .holder_extracted = read_u64(file, &at) != 0ULL,
                .holder_field_depth = (uint8_t)read_u64(file, &at),
            };
            uint32_t pf[8] = {};
            for (size_t i = 0U; i < 8U; ++i) pf[i] = (uint32_t)read_u64(file, &at);
            uint32_t of[8] = {};
            const struct MirBorrowThroughOut r = mir_borrow_through_project(in, pf[..8], of[..8]);
            put_bool(&out, r.valid);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.local);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.field_depth);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.overlap_at);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.has_deref);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.has_index);
            for (size_t i = 0U; i < (size_t)r.field_depth; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)of[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'I') {
            /* Is compound assign */
            const enum MirTokKind op = (enum MirTokKind)read_u64(file, &at);
            put_bool(&out, mir_is_compound_assign(op));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'G') {
            /* Guarded root peel */
            const enum MirExprKind ek = (enum MirExprKind)read_u64(file, &at);
            const bool is_arrow = read_u64(file, &at) != 0ULL;
            const enum MirTypeKind bk = (enum MirTypeKind)read_u64(file, &at);
            put_bool(&out, mir_guarded_root_peel(ek, is_arrow, bk));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'H') {
            /* Guarded root ok */
            const enum MirExprKind rk = (enum MirExprKind)read_u64(file, &at);
            const uint32_t rg = (uint32_t)read_u64(file, &at);
            const uint32_t lid = (uint32_t)read_u64(file, &at);
            put_bool(&out, mir_guarded_root_ok(rk, rg, lid));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'L') {
            /* Lock call plan */
            const struct MirLockCallIn in = {
                .builtin = (enum MirBuiltinKind)read_u64(file, &at),
                .has_arg0 = read_u64(file, &at) != 0ULL,
                .arg0_kind = (enum MirExprKind)read_u64(file, &at),
                .arg0_unary_op = (enum MirTokKind)read_u64(file, &at),
                .has_mutex_expr = read_u64(file, &at) != 0ULL,
                .mutex_kind = (enum MirExprKind)read_u64(file, &at),
                .mutex_sym = (uint32_t)read_u64(file, &at),
                .mutex_local = (uint32_t)read_u64(file, &at),
            };
            const struct MirLockCallOut r = mir_lock_call_plan(in);
            put_bool(&out, r.emit);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.kind);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.mutex_sym);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'D') {
            /* Lock steps plan */
            const struct MirLockStepsIn in = {
                .expr_kind = (enum MirExprKind)read_u64(file, &at),
                .op = (enum MirTokKind)read_u64(file, &at),
                .lhs_kind = (enum MirExprKind)read_u64(file, &at),
                .lhs_local = (uint32_t)read_u64(file, &at),
            };
            const struct MirLockStepsOut r = mir_lock_steps_plan(in);
            put_u64(&out, (uint64_t)r.action);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.assign_needs_give);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.is_compound_assign);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.compound_pre_need_ident);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'X') {
            /* Expect selects plan */
            const struct MirExpectSelectsIn in = {
                .expr_kind = (enum MirExprKind)read_u64(file, &at),
                .unary_op = (enum MirTokKind)read_u64(file, &at),
                .expr_ty_kind = (enum MirTypeKind)read_u64(file, &at),
                .expr_ptr_inner_const = read_u64(file, &at) != 0ULL,
                .expr_slice_const_elem = read_u64(file, &at) != 0ULL,
                .has_expected_ty = read_u64(file, &at) != 0ULL,
                .expected_ty_kind = (enum MirTypeKind)read_u64(file, &at),
                .expected_ptr_inner_const = read_u64(file, &at) != 0ULL,
                .expected_slice_const_elem = read_u64(file, &at) != 0ULL,
            };
            put_u64(&out, (uint64_t)mir_expect_selects_plan(in));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'W') {
            /* Rewrites place plan */
            const enum MirExprKind pk = (enum MirExprKind)read_u64(file, &at);
            const uint32_t pi = (uint32_t)read_u64(file, &at);
            const uint32_t rv = (uint32_t)read_u64(file, &at);
            const uint32_t tr = (uint32_t)read_u64(file, &at);
            const bool whole = read_u64(file, &at) != 0ULL;
            put_bool(&out, mir_rewrites_place_plan(pk, pi, rv, tr, whole));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'F') {
            /* Place conflicts core */
            const struct MirPlaceCore a = read_place(file, &at);
            const struct MirPlaceCore b = read_place(file, &at);
            put_bool(&out, mir_place_conflicts_core(a, b));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'J') {
            /* Loan object core */
            const uint32_t loc = (uint32_t)read_u64(file, &at);
            const bool earlier = read_u64(file, &at) != 0ULL;
            put_u64(&out, (uint64_t)mir_loan_object_core(loc, earlier));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'r') {
            /* mir_root_variable_idx */
            const size_t ncount = (size_t)read_u64(file, &at);
            const uint32_t start = (uint32_t)read_u64(file, &at);
            struct MirRewriteNode nodes[MAX_NODES] = {};
            for (size_t i = 0U; i < ncount; ++i) {
                nodes[i].kind = (enum MirExprKind)read_u64(file, &at);
                nodes[i].ident_sym = (uint32_t)read_u64(file, &at);
                nodes[i].place_base_idx = (uint32_t)read_u64(file, &at);
            }
            put_u64(&out, (uint64_t)mir_root_variable_idx(nodes[..ncount], start));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'m') {
            /* mir_may_rewrite_worklist */
            const size_t ncount = (size_t)read_u64(file, &at);
            const size_t acount = (size_t)read_u64(file, &at);
            const uint32_t root = (uint32_t)read_u64(file, &at);
            const uint32_t target = (uint32_t)read_u64(file, &at);
            const bool whole = read_u64(file, &at) != 0ULL;
            struct MirRewriteNode nodes[MAX_NODES] = {};
            for (size_t i = 0U; i < ncount; ++i) {
                nodes[i].kind = (enum MirExprKind)read_u64(file, &at);
                nodes[i].op = (enum MirTokKind)read_u64(file, &at);
                nodes[i].ident_sym = (uint32_t)read_u64(file, &at);
                nodes[i].amp_inner_const = read_u64(file, &at) != 0ULL;
                nodes[i].place_base_idx = (uint32_t)read_u64(file, &at);
                nodes[i].child_start = (uint32_t)read_u64(file, &at);
                nodes[i].child_count = (uint32_t)read_u64(file, &at);
                nodes[i].aux_idx = (uint32_t)read_u64(file, &at);
            }
            struct MirRewriteArg args[MAX_ARGS] = {};
            for (size_t i = 0U; i < acount; ++i) {
                args[i].node_idx = (uint32_t)read_u64(file, &at);
                args[i].is_mut_borrow = read_u64(file, &at) != 0ULL;
                args[i].is_shared_borrow = read_u64(file, &at) != 0ULL;
            }
            uint32_t wl[MAX_NODES] = {};
            uint8_t vis[MAX_NODES] = {};
            put_bool(&out, mir_may_rewrite_worklist(
                nodes[..ncount], args[..acount], root, target, whole, wl[..ncount], vis[..ncount]));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'o') {
            /* mir_selected_owner_idx */
            const size_t ncount = (size_t)read_u64(file, &at);
            const uint32_t root = (uint32_t)read_u64(file, &at);
            struct MirOwnerNode nodes[MAX_NODES] = {};
            for (size_t i = 0U; i < ncount; ++i) {
                nodes[i].kind = (enum MirExprKind)read_u64(file, &at);
                nodes[i].has_temporary = read_u64(file, &at) != 0ULL;
                nodes[i].first_idx = (uint32_t)read_u64(file, &at);
                nodes[i].second_idx = (uint32_t)read_u64(file, &at);
            }
            uint32_t stack[MAX_NODES] = {};
            put_u64(&out, (uint64_t)mir_selected_owner_idx(nodes[..ncount], root, stack[..ncount]));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'k') {
            /* mir_keep_owner_ok */
            const uint32_t loc = (uint32_t)read_u64(file, &at);
            const bool ht = read_u64(file, &at) != 0ULL;
            const bool io = read_u64(file, &at) != 0ULL;
            const bool hp = read_u64(file, &at) != 0ULL;
            put_bool(&out, mir_keep_owner_ok(loc, ht, io, hp));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'d') {
            /* mir_drop_beside_plan */
            const size_t lcount = (size_t)read_u64(file, &at);
            const size_t fcount = (size_t)read_u64(file, &at);
            struct MirDropLevel levels[16] = {};
            for (size_t i = 0U; i < lcount; ++i) {
                levels[i].field_start = (uint32_t)read_u64(file, &at);
                levels[i].field_count = (uint32_t)read_u64(file, &at);
                levels[i].moved_sym = (uint32_t)read_u64(file, &at);
            }
            struct MirDropField fields[MAX_FIELDS] = {};
            for (size_t i = 0U; i < fcount; ++i) {
                fields[i].name_sym = (uint32_t)read_u64(file, &at);
                fields[i].is_owned = read_u64(file, &at) != 0ULL;
            }
            struct MirDropStep steps[MAX_FIELDS] = {};
            const size_t n = mir_drop_beside_plan(levels[..lcount], fields[..fcount], steps[..fcount]);
            put_u64(&out, (uint64_t)n);
            for (size_t i = 0U; i < n; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)steps[i].level);
                put(&out, (uint8_t)':');
                put_u64(&out, (uint64_t)steps[i].field_idx);
                put(&out, (uint8_t)':');
                put_u64(&out, (uint64_t)steps[i].flat_idx);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'p') {
            /* mir_place_select_idx */
            const size_t ncount = (size_t)read_u64(file, &at);
            const uint32_t start = (uint32_t)read_u64(file, &at);
            struct MirSelectNode nodes[MAX_NODES] = {};
            for (size_t i = 0U; i < ncount; ++i) {
                nodes[i].kind = (enum MirExprKind)read_u64(file, &at);
                nodes[i].is_arrow = read_u64(file, &at) != 0ULL;
                nodes[i].expr_ty_kind = (enum MirTypeKind)read_u64(file, &at);
                nodes[i].base_ty_kind = (enum MirTypeKind)read_u64(file, &at);
                nodes[i].base_idx = (uint32_t)read_u64(file, &at);
                nodes[i].then_idx = (uint32_t)read_u64(file, &at);
                nodes[i].else_idx = (uint32_t)read_u64(file, &at);
            }
            put_u64(&out, (uint64_t)mir_place_select_idx(nodes[..ncount], start));
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'c') {
            /* mir_collect_selects_plan */
            const size_t ncount = (size_t)read_u64(file, &at);
            const uint32_t root = (uint32_t)read_u64(file, &at);
            struct MirSelectNode nodes[MAX_NODES] = {};
            for (size_t i = 0U; i < ncount; ++i) {
                nodes[i].kind = (enum MirExprKind)read_u64(file, &at);
                nodes[i].is_arrow = read_u64(file, &at) != 0ULL;
                nodes[i].expr_ty_kind = (enum MirTypeKind)read_u64(file, &at);
                nodes[i].base_ty_kind = (enum MirTypeKind)read_u64(file, &at);
                nodes[i].base_idx = (uint32_t)read_u64(file, &at);
                nodes[i].then_idx = (uint32_t)read_u64(file, &at);
                nodes[i].else_idx = (uint32_t)read_u64(file, &at);
            }
            uint32_t wl[MAX_NODES] = {};
            uint32_t sel[MAX_NODES] = {};
            const size_t n = mir_collect_selects_plan(nodes[..ncount], root, wl[..ncount], sel[..ncount]);
            put_u64(&out, (uint64_t)n);
            for (size_t i = 0U; i < n; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)sel[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'b') {
            /* mir_borrow_selected_plan */
            const size_t bcount = (size_t)read_u64(file, &at);
            const size_t scount = (size_t)read_u64(file, &at);
            const uint32_t res_loc = (uint32_t)read_u64(file, &at);
            const uint32_t loc_cnt = (uint32_t)read_u64(file, &at);
            const struct MirSpanCore ts = {
                .file_id = (uint32_t)read_u64(file, &at),
                .offset = (uint32_t)read_u64(file, &at),
                .len = (uint32_t)read_u64(file, &at),
            };
            const struct MirSpanCore es = {
                .file_id = (uint32_t)read_u64(file, &at),
                .offset = (uint32_t)read_u64(file, &at),
                .len = (uint32_t)read_u64(file, &at),
            };
            struct MirBorrowBlockDesc blks[MAX_BLOCKS] = {};
            for (size_t i = 0U; i < bcount; ++i) {
                blks[i].block_id = (uint32_t)read_u64(file, &at);
                blks[i].stmt_start = (uint32_t)read_u64(file, &at);
                blks[i].stmt_count = (uint32_t)read_u64(file, &at);
            }
            struct MirBorrowStmtDesc stmts[MAX_ARGS] = {};
            for (size_t i = 0U; i < scount; ++i) {
                stmts[i].is_ref_address = read_u64(file, &at) != 0ULL;
                stmts[i].dst_local = (uint32_t)read_u64(file, &at);
                stmts[i].src_local = (uint32_t)read_u64(file, &at);
                stmts[i].src_has_deref = read_u64(file, &at) != 0ULL;
                stmts[i].src_has_index = read_u64(file, &at) != 0ULL;
                stmts[i].span.file_id = (uint32_t)read_u64(file, &at);
                stmts[i].span.offset = (uint32_t)read_u64(file, &at);
                stmts[i].span.len = (uint32_t)read_u64(file, &at);
            }
            struct MirBorrowEmitPlan emits[MAX_BLOCKS] = {};
            const size_t n = mir_borrow_selected_plan(
                blks[..bcount], stmts[..scount], res_loc, loc_cnt, ts, es, emits[..bcount]);
            put_u64(&out, (uint64_t)n);
            for (size_t i = 0U; i < n; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)emits[i].block_id);
                put(&out, (uint8_t)':');
                put_u64(&out, (uint64_t)emits[i].storage_local);
                put(&out, (uint8_t)':');
                put_bool(&out, emits[i].storage_has_deref);
                put_bool(&out, emits[i].storage_has_index);
                put_bool(&out, emits[i].known_arm);
                put_bool(&out, emits[i].is_then);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'h') {
            /* mir_hold_owners_plan */
            const size_t ccount = (size_t)read_u64(file, &at);
            struct MirHoldOwnerCand cands[MAX_STEPS] = {};
            for (size_t i = 0U; i < ccount; ++i) {
                cands[i].ty_kind = (enum MirTypeKind)read_u64(file, &at);
                cands[i].is_owned = read_u64(file, &at) != 0ULL;
                cands[i].value_may_rewrite = read_u64(file, &at) != 0ULL;
                cands[i].place_extracted = read_u64(file, &at) != 0ULL;
            }
            uint32_t out_idx[MAX_STEPS] = {};
            const size_t n = mir_hold_owners_plan(cands[..ccount], out_idx[..ccount]);
            put_u64(&out, (uint64_t)n);
            for (size_t i = 0U; i < n; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)out_idx[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'f') {
            /* mir_finish_value_plan */
            const bool retarget = read_u64(file, &at) != 0ULL;
            const bool rhs_rew = read_u64(file, &at) != 0ULL;
            const size_t ccount = (size_t)read_u64(file, &at);
            struct MirFinishMemberCand chain[MAX_STEPS] = {};
            for (size_t i = 0U; i < ccount; ++i) {
                chain[i].kind = (enum MirExprKind)read_u64(file, &at);
                chain[i].rhs_may_rewrite_root = read_u64(file, &at) != 0ULL;
            }
            uint32_t checks[MAX_STEPS] = {};
            const struct MirFinishValueOut r = mir_finish_value_plan(
                retarget, rhs_rew, chain[..ccount], checks[..ccount]);
            put_bool(&out, r.retarget);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.skip_variant_checks);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.check_count);
            for (size_t i = 0U; i < r.check_count; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)checks[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'e') {
            /* mir_check_evaluated_plan */
            const struct MirCheckEvalIn in = {
                .expr_kind = (enum MirExprKind)read_u64(file, &at),
                .base_ty_kind = (enum MirTypeKind)read_u64(file, &at),
                .index_has_effects = read_u64(file, &at) != 0ULL,
                .base_place_extracted = read_u64(file, &at) != 0ULL,
                .has_select = read_u64(file, &at) != 0ULL,
                .select_place_extracted = read_u64(file, &at) != 0ULL,
            };
            const struct MirCheckEvalOut r = mir_check_evaluated_plan(in);
            put_bool(&out, r.emit_read_place);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.select_emit);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'n') {
            /* mir_lower_expr_entry_plan */
            const struct MirLowerExprEntryIn in = {
                .is_value = read_u64(file, &at) != 0ULL,
                .outer_retarget = read_u64(file, &at) != 0ULL,
                .outer_expr_kind = (enum MirExprKind)read_u64(file, &at),
                .outer_op = (enum MirTokKind)read_u64(file, &at),
                .expr_kind = (enum MirExprKind)read_u64(file, &at),
                .op = (enum MirTokKind)read_u64(file, &at),
                .lhs_kind = (enum MirExprKind)read_u64(file, &at),
                .call_through_pointer = read_u64(file, &at) != 0ULL,
                .has_overwrite = read_u64(file, &at) != 0ULL,
                .lhs_has_select = read_u64(file, &at) != 0ULL,
                .lhs_has_effects = read_u64(file, &at) != 0ULL,
                .assign_value_first = read_u64(file, &at) != 0ULL,
            };
            const struct MirLowerExprEntryOut r = mir_lower_expr_entry_plan(in);
            put_bool(&out, r.hold_outer_owners);
            put_bool(&out, r.lock_need_outer_lhs);
            put_bool(&out, r.lock_need_self_lhs);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.mode);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.set_assign);
            put_bool(&out, r.assign_retarget);
            put_bool(&out, r.expect_lhs_mut);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'x') {
            /* mir_lower_expr_exit_plan */
            const struct MirLowerExprExitIn in = {
                .expr_kind = (enum MirExprKind)read_u64(file, &at),
                .op = (enum MirTokKind)read_u64(file, &at),
                .has_type = read_u64(file, &at) != 0ULL,
                .ty_kind = (enum MirTypeKind)read_u64(file, &at),
                .is_callee = read_u64(file, &at) != 0ULL,
                .result_local = (uint32_t)read_u64(file, &at),
                .is_value = read_u64(file, &at) != 0ULL,
                .assign_retarget = read_u64(file, &at) != 0ULL,
                .lhs_contains_ref = read_u64(file, &at) != 0ULL,
                .index_has_crt_argc = read_u64(file, &at) != 0ULL,
                .expr_depth_after = (uint32_t)read_u64(file, &at),
            };
            const struct MirLowerExprExitOut r = mir_lower_expr_exit_plan(in);
            put_bool(&out, r.borrow_selected);
            put_bool(&out, r.emit_callee_null_check);
            put_bool(&out, r.finish_outer_value);
            put_bool(&out, r.emit_retarget_ref_store);
            put_bool(&out, r.clear_selects);
            put_bool(&out, r.emit_argv_ref_addr);
            put_bool(&out, r.end_full_expr);
            put(&out, (uint8_t)'\n');
        } else if (tag == (uint8_t)'t') {
            /* mir_plan_tu_funcs */
            const size_t dcount = (size_t)read_u64(file, &at);
            struct MirDeclDesc decls[MAX_DECLS] = {};
            for (size_t i = 0U; i < dcount; ++i) {
                decls[i].kind = (enum MirDeclKind)read_u64(file, &at);
                decls[i].has_body = read_u64(file, &at) != 0ULL;
                decls[i].is_static = read_u64(file, &at) != 0ULL;
                decls[i].is_main_name = read_u64(file, &at) != 0ULL;
                decls[i].sig_address_taken = read_u64(file, &at) != 0ULL;
                decls[i].emitted_name = (uint32_t)read_u64(file, &at);
            }
            struct MirFuncPlanOut plans[MAX_DECLS] = {};
            const struct MirTuPlanSummary s = mir_plan_tu_funcs(decls[..dcount], plans[..dcount]);
            put_u64(&out, (uint64_t)s.func_count);
            put(&out, (uint8_t)' ');
            put_bool(&out, s.is_complete);
            for (size_t i = 0U; i < s.func_count; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)plans[i].decl_index);
                put(&out, (uint8_t)':');
                put_u64(&out, (uint64_t)plans[i].emitted_name);
                put(&out, (uint8_t)':');
                put_bool(&out, plans[i].address_taken);
            }
            put(&out, (uint8_t)'\n');
        } else {
            return 4;
        }
    }
    flush(&out);
    return 0;
}

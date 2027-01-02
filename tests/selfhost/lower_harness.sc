/*
 * Runs src/mir/lower.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1] exercising all 22 exported functions.
 *
 * With a second argument (7 OOB slice-trap probes), prints "past " and
 * executes a deliberate out-of-bounds slice access inside lower.sc that must
 * trap identically on both backends.
 */
#include "mir/lower.sc"

static constexpr size_t MAX_FILE = 524288U;
static constexpr size_t MAX_BLOCKS = 128U;
static constexpr size_t MAX_ENUMS = 128U;
static constexpr size_t MAX_FIELDS = 128U;
static constexpr size_t MAX_STEPS = 64U;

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
        } else {
            return 4;
        }
    }
    flush(&out);
    return 0;
}

/*
 * Runs src/sema/exits.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1]:
 *   L <base_len>
 *   F <len> <b0 b1 ...>
 *   D <ret owns ov full nat ty_kind ty_owned drop_fn in_kind in_dptr in_drop>
 *   G <count> <cap> <elem_size>
 *   P <depth> <len> <k0 d0 k1 d1 ...>
 *   O <target_depth> <with_arenas> <len> <k0 d0 k1 d1 ...>
 *
 * With a second argument ("format_short_prefix", "format_short_body",
 * "order_short_out", or "order_short_out_no_arena"), prints "past " and
 * executes a deliberate out-of-bounds slice access inside exits.sc that must
 * trap identically on both backends.
 */
#include "sema/exits.sc"

static constexpr size_t MAX_FILE = 262144;
static constexpr size_t MAX_BYTES = 512;
static constexpr size_t MAX_ENTRIES = 256;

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
    uint8_t base[4] = { 97U, 98U, 99U, 100U };
    uint8_t dst[16] = {};
    struct ExEntry entries[3] = {
        { .kind = EX_DROP, .depth = 1U },
        { .kind = EX_DEFER, .depth = 1U },
        { .kind = EX_ARENA, .depth = 1U },
    };
    uint32_t out_idx[2] = {};

    sc_print("past ");
    if (same_word(mode, "format_short_prefix")) {
        const size_t n = ex_format_drop_flag(base[..0], dst[..8]);
        sc_print_u64((uint64_t)n);
        return 5;
    }
    if (same_word(mode, "format_short_body")) {
        const size_t n = ex_format_drop_flag(base[..4], dst[..12]);
        sc_print_u64((uint64_t)n);
        return 6;
    }
    if (same_word(mode, "order_short_out")) {
        const uint32_t n = ex_plan_order(entries[..3], 0U, true, out_idx[..2]);
        sc_print_u64((uint64_t)n);
        return 7;
    }
    if (same_word(mode, "order_short_out_no_arena")) {
        const uint32_t n = ex_plan_order(entries[..3], 0U, false, out_idx[..1]);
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
    uint8_t src_bytes[MAX_BYTES] = {};
    uint8_t dst_bytes[MAX_BYTES + 16U] = {};
    struct ExEntry entries[MAX_ENTRIES] = {};
    uint32_t out_indices[MAX_ENTRIES] = {};
    size_t at = 0U;

    while (at < file.len) {
        skip_ws(file, &at);
        if (at >= file.len) break;
        const uint8_t op = file[at];
        ++at;

        if (op == (uint8_t)'L') {
            const size_t base_len = (size_t)read_u64(file, &at);
            const struct ExLenPlan lp = ex_drop_flag_len(base_len);
            put_bool(&out, lp.ok);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)lp.len);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'F') {
            const size_t len = (size_t)read_u64(file, &at);
            if (len > MAX_BYTES) return 10;
            for (size_t i = 0U; i < len; ++i) {
                src_bytes[i] = (uint8_t)read_u64(file, &at);
            }
            const size_t written = ex_format_drop_flag(src_bytes[..len], dst_bytes[..len + 9U]);
            put_u64(&out, (uint64_t)written);
            for (size_t i = 0U; i < written; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)dst_bytes[i]);
            }
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'D') {
            const struct ExDropIn in = {
                .returned = read_u64(file, &at) != 0ULL,
                .owns = (enum ExOwns)read_u64(file, &at),
                .overwrite = read_u64(file, &at) != 0ULL,
                .has_full_body = read_u64(file, &at) != 0ULL,
                .has_native_call = read_u64(file, &at) != 0ULL,
                .ty_kind = (enum ExTypeKind)read_u64(file, &at),
                .ty_owned = read_u64(file, &at) != 0ULL,
                .has_drop_fn = read_u64(file, &at) != 0ULL,
                .inner_kind = (enum ExTypeKind)read_u64(file, &at),
                .inner_has_drop_ptr_fn = read_u64(file, &at) != 0ULL,
                .inner_has_drop_fn = read_u64(file, &at) != 0ULL,
            };
            const struct ExDropOut r = ex_drop_plan(in);
            put_u64(&out, (uint64_t)r.guard);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.use_overwrite_guard);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.want_native_nonnull);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.short_drop);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.use_inner_drop_ptr);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.use_inner_drop);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.use_record_drop);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'G') {
            const size_t count = (size_t)read_u64(file, &at);
            const size_t cap = (size_t)read_u64(file, &at);
            const size_t elem_size = (size_t)read_u64(file, &at);
            const struct ExGrowPlan g = ex_plan_grow(count, cap, elem_size);
            put_bool(&out, g.ok);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)g.new_cap);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)g.bytes);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'P') {
            const uint32_t depth = (uint32_t)read_u64(file, &at);
            const size_t len = (size_t)read_u64(file, &at);
            if (len > MAX_ENTRIES) return 11;
            for (size_t i = 0U; i < len; ++i) {
                entries[i] = (struct ExEntry){
                    .kind = (enum ExKind)read_u64(file, &at),
                    .depth = (uint32_t)read_u64(file, &at),
                };
            }
            const size_t kept = ex_pop_count(entries[..len], depth);
            put_u64(&out, (uint64_t)kept);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'O') {
            const uint32_t target_depth = (uint32_t)read_u64(file, &at);
            const bool with_arenas = read_u64(file, &at) != 0ULL;
            const size_t len = (size_t)read_u64(file, &at);
            if (len > MAX_ENTRIES) return 12;
            for (size_t i = 0U; i < len; ++i) {
                entries[i] = (struct ExEntry){
                    .kind = (enum ExKind)read_u64(file, &at),
                    .depth = (uint32_t)read_u64(file, &at),
                };
            }
            const size_t first = ex_plan_first(entries[..len], target_depth);
            const uint32_t cnt = ex_plan_order(entries[..len], first, with_arenas, out_indices[..len]);
            put_u64(&out, (uint64_t)first);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)cnt);
            for (uint32_t i = 0U; i < cnt; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, (uint64_t)out_indices[i]);
            }
            put(&out, (uint8_t)'\n');
        } else {
            return 13;
        }
    }

    flush(&out);
    return 0;
}

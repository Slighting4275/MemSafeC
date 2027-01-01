/*
 * Runs src/sema/layout.sc itself on both --backend=filcc and --backend=native.
 * Reads query records from argv[1]:
 *   P <arch> <os> <ps> <pa> <ls> <la> <lls> <lla> <prim>\n
 *   B <bits>\n
 *   X <arch> <os> <ps> <pa> <ls> <la> <lls> <lla>\n
 *   A <esize> <ealign> <epad> <len>\n
 *   R <arch> <os> <ps> <pa> <ls> <la> <lls> <lla> <exp_align> <packed> <is_union> <is_tagged> <n>\n
 *     followed by <n> field lines:
 *     <size> <align> <bw> <pad> <is_bf> <is_uv> <has_name> <bc_ok>\n
 *
 * With a second argument ("rec_out_empty", "rec_out_short", "bf_out_empty",
 * "bf_out_short", "ms_bf_out_short", or "tagged_out_short"), prints "past "
 * and executes a deliberate out-of-bounds slice access inside layout.sc that
 * must trap identically on both backends.
 */
#include "sema/layout.sc"

static constexpr size_t MAX_FILE = 262144;
static constexpr size_t MAX_FIELDS = 128;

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

static struct LayTarget read_target(const uint8_t[_Slice] file, size_t *at) {
    enum LayArch arch = (enum LayArch)read_u64(file, at);
    enum LayOs os = (enum LayOs)read_u64(file, at);
    uint32_t ptr_size = (uint32_t)read_u64(file, at);
    uint32_t ptr_align = (uint32_t)read_u64(file, at);
    uint32_t long_size = (uint32_t)read_u64(file, at);
    uint32_t long_align = (uint32_t)read_u64(file, at);
    uint32_t llong_size = (uint32_t)read_u64(file, at);
    uint32_t llong_align = (uint32_t)read_u64(file, at);
    return (struct LayTarget){
        .arch = arch,
        .os = os,
        .ptr_size = ptr_size,
        .ptr_align = ptr_align,
        .long_size = long_size,
        .long_align = long_align,
        .llong_size = llong_size,
        .llong_align = llong_align,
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
    struct LayTarget lin = {
        .arch = LAY_ARCH_X86_64, .os = LAY_OS_LINUX,
        .ptr_size = 8, .ptr_align = 8, .long_size = 8, .long_align = 8, .llong_size = 8, .llong_align = 8,
    };
    struct LayTarget win = {
        .arch = LAY_ARCH_X86_64, .os = LAY_OS_WINDOWS,
        .ptr_size = 8, .ptr_align = 8, .long_size = 4, .long_align = 4, .llong_size = 8, .llong_align = 8,
    };
    struct LayRecordFlags plain = {};
    struct LayRecordFlags tagged = { .is_tagged_union = true };
    struct LayFieldIn in[3] = {
        { .size = 4, .align = 4, .bit_width = 3, .has_name = true, .bit_cast_ok = true },
        { .size = 4, .align = 4, .bit_width = 5, .has_name = true, .bit_cast_ok = true },
        { .size = 8, .align = 8, .bit_width = 0, .has_name = true, .bit_cast_ok = true },
    };
    struct LayFieldOut out[3] = {};

    sc_print("past ");
    if (same_word(mode, "rec_out_empty")) {
        struct LayResult r = lay_record(lin, plain, in[..1], out[..0]);
        sc_print_u64(r.size);
        return 5;
    }
    if (same_word(mode, "rec_out_short")) {
        struct LayResult r = lay_record(lin, plain, in[..2], out[..1]);
        sc_print_u64(r.size);
        return 6;
    }
    if (same_word(mode, "bf_out_empty")) {
        in[0].is_bitfield = true;
        struct LayResult r = lay_record(lin, plain, in[..1], out[..0]);
        sc_print_u64(r.size);
        return 7;
    }
    if (same_word(mode, "bf_out_short")) {
        in[0].is_bitfield = true;
        in[1].is_bitfield = true;
        struct LayResult r = lay_record(lin, plain, in[..2], out[..1]);
        sc_print_u64(r.size);
        return 8;
    }
    if (same_word(mode, "ms_bf_out_short")) {
        in[0].is_bitfield = true;
        in[1].is_bitfield = true;
        struct LayResult r = lay_record(win, plain, in[..2], out[..1]);
        sc_print_u64(r.size);
        return 9;
    }
    if (same_word(mode, "tagged_out_short")) {
        in[1].is_union_variant = true;
        in[2].is_union_variant = true;
        struct LayResult r = lay_record(lin, tagged, in[..3], out[..1]);
        sc_print_u64(r.size);
        return 10;
    }
    return 11;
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
    struct LayFieldIn fields_in[MAX_FIELDS] = {};
    struct LayFieldOut fields_out[MAX_FIELDS] = {};
    size_t at = 0;

    while (at < file.len) {
        skip_ws(file, &at);
        if (at >= file.len) break;
        uint8_t op = file[at];
        ++at;

        if (op == (uint8_t)'P') {
            struct LayTarget t = read_target(file, &at);
            enum LayPrimKind prim = (enum LayPrimKind)read_u64(file, &at);
            struct LayResult r = lay_prim(t, prim);
            bool bc = lay_prim_bit_cast_valid(prim);
            put_u64(&out, r.size);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.align);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.has_padding);
            put(&out, (uint8_t)' ');
            put_bool(&out, bc);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'B') {
            uint32_t bits = (uint32_t)read_u64(file, &at);
            struct LayResult r = lay_bitint(bits);
            put_u64(&out, r.size);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.align);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.has_padding);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'X') {
            struct LayTarget t = read_target(file, &at);
            struct LayResult p = lay_ptr(t);
            struct LayResult s = lay_slice(t);
            put_u64(&out, p.size);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)p.align);
            put(&out, (uint8_t)' ');
            put_bool(&out, p.has_padding);
            put(&out, (uint8_t)' ');
            put_u64(&out, s.size);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)s.align);
            put(&out, (uint8_t)' ');
            put_bool(&out, s.has_padding);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'A') {
            struct LayResult el = {
                .size = read_u64(file, &at),
                .align = (uint32_t)read_u64(file, &at),
                .has_padding = read_u64(file, &at) != 0ULL,
            };
            uint64_t len = read_u64(file, &at);
            struct LayResult r = lay_array(el, len);
            put_u64(&out, r.size);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.align);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.has_padding);
            put(&out, (uint8_t)'\n');
        } else if (op == (uint8_t)'R') {
            struct LayTarget t = read_target(file, &at);
            struct LayRecordFlags flags = {
                .explicit_align = (uint32_t)read_u64(file, &at),
                .is_packed = read_u64(file, &at) != 0ULL,
                .is_union = read_u64(file, &at) != 0ULL,
                .is_tagged_union = read_u64(file, &at) != 0ULL,
            };
            size_t n = (size_t)read_u64(file, &at);
            if (n > MAX_FIELDS) return 12;
            for (size_t i = 0; i < n; ++i) {
                fields_in[i] = (struct LayFieldIn){
                    .size = read_u64(file, &at),
                    .align = (uint32_t)read_u64(file, &at),
                    .bit_width = (uint8_t)read_u64(file, &at),
                    .has_padding = read_u64(file, &at) != 0ULL,
                    .is_bitfield = read_u64(file, &at) != 0ULL,
                    .is_union_variant = read_u64(file, &at) != 0ULL,
                    .has_name = read_u64(file, &at) != 0ULL,
                    .bit_cast_ok = read_u64(file, &at) != 0ULL,
                };
            }
            struct LayResult r = lay_record(t, flags, fields_in[..n], fields_out[..n]);
            bool bc = lay_record_bit_cast_valid(flags, r, fields_in[..n]);
            put_u64(&out, r.size);
            put(&out, (uint8_t)' ');
            put_u64(&out, (uint64_t)r.align);
            put(&out, (uint8_t)' ');
            put_bool(&out, r.has_padding);
            put(&out, (uint8_t)' ');
            put_bool(&out, bc);
            for (size_t i = 0; i < n; ++i) {
                put(&out, (uint8_t)' ');
                put_u64(&out, fields_out[i].byte_offset);
                put(&out, (uint8_t)':');
                put_u64(&out, fields_out[i].bit_offset);
            }
            put(&out, (uint8_t)'\n');
        } else {
            return 13;
        }
    }

    flush(&out);
    return 0;
}

/*
 * Runs src/common/target.sc itself and prints
 *   LENGTH TRIPLE LAST FACTS...   each target: the length of its triple with the
 *                                 terminator, the triple, the value of its last
 *                                 byte and the fields of TgInfo in order
 *   LENGTH TEXT LAST              the help text in the same way
 *   TARGET                        for each name in the file, the target found or '-'
 * The file has the length of each name, a line end and the name.
 *
 * With a second argument, "info" or "triple", it asks for that of a target past the
 * last, which must trap.
 */
#include "common/target.sc"

static constexpr size_t MAX_FILE = 131072;

static void print_bytes(const uint8_t[_Slice] text) {
    if (text.len > 0) (void)sc_write_stdout(&text[0], text.len);
}

static void print_string(const uint8_t[_Slice] text) {
    sc_print_u64(text.len);
    sc_print(" ");
    print_bytes(text[..text.len - 1]);
    sc_print(" ");
    sc_print_u64(text[text.len - 1]);
}

static void print_fact(uint64_t value) {
    sc_print(" ");
    sc_print_u64(value);
}

static void print_target(enum TgTarget target) {
    print_string(sc_target_core_triple(target));
    const struct TgInfo t = sc_target_core_info(target);
    print_fact((uint64_t)t.arch);
    print_fact((uint64_t)t.os);
    print_fact((uint64_t)t.obj_fmt);
    print_fact((uint64_t)t.call_conv);
    print_fact(t.ptr_size);
    print_fact(t.ptr_align);
    print_fact(t.long_size);
    print_fact(t.long_align);
    print_fact(t.llong_size);
    print_fact(t.llong_align);
    print_fact(t.wchar_size);
    print_fact(t.page_size);
    print_fact(t.shadow_space);
    print_fact(t.stack_probe_size);
    print_fact(t.char_is_signed ? 1 : 0);
    print_fact(t.pie_mandatory ? 1 : 0);
    print_fact(t.slice_uses_hidden_ptr ? 1 : 0);
    sc_print("\n");
}

static size_t parse_length(const uint8_t[_Slice] file, size_t *at) {
    size_t length = 0;
    while (file[*at] != '\n') {
        length = length * 10 + (size_t)(file[*at] - '0');
        ++*at;
    }
    ++*at;
    return length;
}

int main(int argc, char *argv[]) {
    if (argc < 2) return 2;
    if (argc > 2) {
        enum TgTarget past = (enum TgTarget)TG_COUNT;
        sc_print("past ");
        if (same(sc_bytes(argv[2]), "info")) print_fact(sc_target_core_info(past).ptr_size);
        else print_string(sc_target_core_triple(past));
        return 5;
    }
    int fd = sc_open_read(argv[1]);
    if (fd < 0) return 3;
    uint8_t buffer[MAX_FILE] = {};
    int64_t got = sc_read_fd(fd, &buffer[0], sizeof(buffer));
    if (sc_close_fd(fd) != 0 || got <= 0 || (size_t)got >= sizeof(buffer)) return 4;
    const uint8_t[_Slice] file = buffer[..(size_t)got];

    for (size_t i = 0; i < TG_COUNT; ++i) print_target((enum TgTarget)i);
    print_string(sc_target_core_help());
    sc_print("\n");

    size_t at = 0;
    while (at < file.len) {
        size_t length = parse_length(file, &at);
        enum TgTarget found = TG_X86_64_LINUX_GNU;
        if (sc_target_core_find(file[at..at + length], &found)) sc_print_u64((uint64_t)found);
        else sc_print("-");
        sc_print("\n");
        at += length;
    }
    return 0;
}

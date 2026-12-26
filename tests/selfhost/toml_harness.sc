/*
 * Runs src/pkg/toml.sc itself on the documents in a file and prints one line for
 * each. The file holds "KIND LENGTH\n" and then LENGTH bytes, once per document:
 *   d  the tree, or "!STATUS LINE" and what the status is about
 *   n  the number of values in the tree, or the same for a failure
 *   r  "room" if every smaller array of nodes or bytes gives TM_NO_ROOM and the
 *      smallest that do not give the same tree
 *   z  "nul bytes rejected" if the text parses, and replacing any one byte of it
 *      with a NUL gives TM_NUL_BYTE
 * Trees print as t{...} for a table that only longer headers mention, h{...} for
 * one with its own header, i{...} for an inline table, a[...] for an array of
 * tables and [...] for other arrays. Bytes outside ASCII print as \xx.
 *
 * With a second argument it follows a tree through one node too few, which must trap.
 */
#include "pkg/toml.sc"

static constexpr size_t MAX_FILE = 400000;
static constexpr size_t MAX_TEXT = 48000;
static constexpr size_t MAX_NODES = MAX_TEXT / 2 + TM_MAX_DEPTH;

static void print_quoted(const uint8_t[_Slice] text) {
    const uint8_t[_Slice] digits = "0123456789abcdef";
    sc_print("\"");
    for (size_t i = 0; i < text.len; ++i) {
        uint8_t c = text[i];
        if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') {
            (void)sc_write_stdout(&c, 1);
        } else {
            uint8_t escaped[3] = { '\\', digits[c >> 4], digits[c & 15] };
            (void)sc_write_stdout(&escaped[0], sizeof(escaped));
        }
    }
    sc_print("\"");
}

static void print_span(const uint8_t[_Slice] bytes, struct TmSpan s) {
    print_quoted(bytes[s.at..s.at + s.len]);
}

static void print_node(const struct TmNode[_Slice] nodes, const uint8_t[_Slice] bytes, size_t n) {
    const struct TmNode *node = &nodes[n];
    switch (node->kind) {
        case TM_STRING: print_span(bytes, node->text); return;
        case TM_BOOL: sc_print(node->boolean ? "true" : "false"); return;
        case TM_INT: sc_print_i64(node->integer); return;
        case TM_ARRAY: sc_print(node->is_aot ? "a[" : "["); break;
        case TM_TABLE: sc_print(node->inline_closed ? "i{" : node->explicit_header ? "h{" : "t{"); break;
    }
    bool table = node->kind == TM_TABLE;
    for (size_t child = node->first; child != 0; child = nodes[child].next) {
        if (child != node->first) sc_print(",");
        if (table) {
            print_span(bytes, nodes[child].key);
            sc_print("=");
        }
        print_node(nodes, bytes, child);
    }
    sc_print(table ? "}" : "]");
}

static size_t count_values(const struct TmNode[_Slice] nodes, size_t n) {
    size_t total = 1;
    size_t children = 0;
    for (size_t child = nodes[n].first; child != 0; child = nodes[child].next) {
        total += count_values(nodes, child);
        ++children;
    }
    return children == nodes[n].count ? total : 0;
}

static void print_failure(const uint8_t[_Slice] bytes, enum TmStatus status, const struct TmReport *r) {
    sc_print("!");
    sc_print_u64((uint64_t)status);
    sc_print(" ");
    sc_print_u64(r->line);
    if (r->byte != 0) {
        uint8_t byte[1] = { r->byte };
        sc_print(" ");
        print_quoted(byte[..]);
    }
    if (r->name.len > 0) {
        sc_print(" ");
        print_span(bytes, r->name);
    }
}

/* The fewest nodes, or bytes, that text parses in, if all smaller counts fail
 * as they should; otherwise the whole array and one more. */
static size_t least(const uint8_t[_Slice] text, struct TmNode[_Slice] nodes, uint8_t[_Slice] bytes, bool of_nodes) {
    struct TmReport r = {};
    size_t most = of_nodes ? nodes.len : bytes.len;
    for (size_t n = 0; n <= most; ++n) {
        enum TmStatus status = of_nodes ? sc_toml_core_parse(text, nodes[..n], bytes, &r)
                                        : sc_toml_core_parse(text, nodes, bytes[..n], &r);
        if (status == TM_OK) return n;
        if (status != TM_NO_ROOM) break;
    }
    return most + 1;
}

static bool needs_room(const uint8_t[_Slice] text, struct TmNode[_Slice] nodes, uint8_t[_Slice] bytes) {
    size_t node_count = least(text, nodes, bytes, true);
    size_t byte_count = least(text, nodes, bytes, false);
    if (node_count > nodes.len || byte_count > bytes.len) return false;
    struct TmReport r = {};
    return sc_toml_core_parse(text, nodes[..node_count], bytes[..byte_count], &r) == TM_OK &&
           count_values(nodes[..node_count], 0) == node_count;
}

static bool rejects_nul_bytes(const uint8_t[_Slice] text, struct TmNode[_Slice] nodes, uint8_t[_Slice] bytes) {
    uint8_t buffer[256] = {};
    if (text.len > sizeof(buffer)) return false;
    uint8_t[_Slice] copy = buffer[..text.len];
    for (size_t i = 0; i < text.len; ++i) copy[i] = text[i];
    struct TmReport r = {};
    if (sc_toml_core_parse(copy, nodes, bytes, &r) != TM_OK) return false;
    for (size_t i = 0; i < text.len; ++i) {
        copy[i] = 0;
        if (sc_toml_core_parse(copy, nodes, bytes, &r) != TM_NUL_BYTE) return false;
        copy[i] = text[i];
    }
    return true;
}

static size_t parse_length(const uint8_t[_Slice] file, size_t *at) {
    size_t length = 0;
    while (*at < file.len && file[*at] != '\n') {
        length = length * 10 + (size_t)(file[*at] - '0');
        ++*at;
    }
    ++*at;
    return length;
}

int main(int argc, char *argv[]) {
    if (argc < 2) return 2;
    int fd = sc_open_read(argv[1]);
    if (fd < 0) return 3;
    uint8_t buffer[MAX_FILE] = {};
    int64_t got = sc_read_fd(fd, &buffer[0], sizeof(buffer));
    if (sc_close_fd(fd) != 0 || got <= 0 || (size_t)got >= sizeof(buffer)) return 4;
    const uint8_t[_Slice] file = buffer[..(size_t)got];

    struct TmNode node_buffer[MAX_NODES] = {};
    uint8_t byte_buffer[MAX_TEXT] = {};
    size_t at = 0;
    while (at < file.len) {
        uint8_t kind = file[at];
        at += 2;
        size_t length = parse_length(file, &at);
        if (length > MAX_TEXT || (kind != 'd' && kind != 'n' && kind != 'r' && kind != 'z')) return 5;
        const uint8_t[_Slice] text = file[at..at + length];
        at += length;

        struct TmNode[_Slice] nodes = node_buffer[..length / 2 + TM_MAX_DEPTH];
        uint8_t[_Slice] bytes = byte_buffer[..length];
        if (kind == 'r') {
            sc_print(needs_room(text, nodes, bytes) ? "room\n" : "bad\n");
            continue;
        }
        if (kind == 'z') {
            sc_print(rejects_nul_bytes(text, nodes, bytes) ? "nul bytes rejected\n" : "bad\n");
            continue;
        }
        struct TmReport r = {};
        enum TmStatus status = sc_toml_core_parse(text, nodes, bytes, &r);
        if (argc > 2) {
            size_t count = count_values(nodes, 0);
            print_node(nodes[..count - 1], bytes, 0);
            return 6;
        }
        if (status != TM_OK) print_failure(bytes, status, &r);
        else if (kind == 'd') print_node(nodes, bytes, 0);
        else sc_print_u64(count_values(nodes, 0));
        sc_print("\n");
    }
    return 0;
}

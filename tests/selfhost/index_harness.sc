/*
 * Runs src/pkg/index.sc itself on the texts in a file and prints an answer for
 * each. The file holds "KIND LENGTH\n" and then LENGTH bytes, once per text:
 *   j    the tree of a JSON text
 *   n    how many values the tree has
 *   r    "room" if every smaller array of nodes or bytes gives IX_NO_ROOM and the
 *        smallest that do not give a tree of as many values
 *   c C  the download template of a config.json; C allows file:// URLs
 *   p    the entries of a package file of "demo", one a line
 *   l    how many lines that are not blank a package file has
 *   u U  the index that a URL names; U allows file:// URLs
 *   b    the path of a package's file
 *   d D  the archive URL for "TEMPLATE\nNAME\nVERSION"; D allows file:// URLs
 *   e h  the ETag in a cached file, and in a header line
 * A failure prints as "!STATUS", with the offset for JSON and the message for a
 * dependency. b and d also require IX_NO_ROOM for every smaller output. Strings
 * print in quotes, and bytes outside ASCII as \xx.
 *
 * With a second argument it follows a tree, or for p the only dependency of an entry,
 * through one node too few, which must trap.
 */
#include "pkg/index.sc"

static constexpr size_t MAX_FILE = 1500000;
static constexpr size_t MAX_TEXT = 140000;
static constexpr size_t MAX_NODES = 16400;
static constexpr size_t MAX_OUT = 256;

static void print_bytes(const uint8_t[_Slice] text) {
    if (text.len > 0) (void)sc_write_stdout(&text[0], text.len);
}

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

static void print_span(const uint8_t[_Slice] bytes, struct IxSpan s) {
    print_quoted(bytes[s.at..s.at + s.len]);
}

static void print_node(const struct IxNode[_Slice] nodes, const uint8_t[_Slice] bytes, size_t n) {
    const struct IxNode *node = &nodes[n];
    switch (node->kind) {
        case IX_NULL: sc_print("null"); return;
        case IX_BOOL: sc_print(node->boolean ? "true" : "false"); return;
        case IX_INT: sc_print_i64(node->integer); return;
        case IX_STRING: print_span(bytes, node->text); return;
        case IX_ARRAY: sc_print("["); break;
        case IX_OBJECT: sc_print("{"); break;
    }
    bool object = node->kind == IX_OBJECT;
    for (size_t child = node->first; child != 0; child = nodes[child].next) {
        if (child != node->first) sc_print(",");
        if (object) {
            print_span(bytes, nodes[child].key);
            sc_print(":");
        }
        print_node(nodes, bytes, child);
    }
    sc_print(object ? "}" : "]");
}

static size_t count_values(const struct IxNode[_Slice] nodes, size_t n) {
    size_t total = 1;
    size_t children = 0;
    for (size_t child = nodes[n].first; child != 0; child = nodes[child].next) {
        total += count_values(nodes, child);
        ++children;
    }
    return children == nodes[n].count ? total : 0;
}

static void print_failure(enum IxStatus status) {
    sc_print("!");
    sc_print_u64((uint64_t)status);
}

/* The fewest nodes, or bytes, that text parses in, if all smaller counts fail
 * as they should; otherwise the whole array and one more. */
static size_t least(const uint8_t[_Slice] text, struct IxNode[_Slice] nodes, uint8_t[_Slice] bytes, bool of_nodes) {
    size_t offset = 0;
    size_t most = of_nodes ? nodes.len : bytes.len;
    for (size_t n = 0; n <= most; ++n) {
        enum IxStatus status = of_nodes ? sc_index_core_parse(text, nodes[..n], bytes, &offset)
                                        : sc_index_core_parse(text, nodes, bytes[..n], &offset);
        if (status == IX_OK) return n;
        if (status != IX_NO_ROOM) break;
    }
    return most + 1;
}

static bool needs_room(const uint8_t[_Slice] text, struct IxNode[_Slice] nodes, uint8_t[_Slice] bytes) {
    size_t node_count = least(text, nodes, bytes, true);
    size_t byte_count = least(text, nodes, bytes, false);
    if (node_count > nodes.len || byte_count > bytes.len) return false;
    size_t offset = 0;
    return sc_index_core_parse(text, nodes[..node_count], bytes[..byte_count], &offset) == IX_OK &&
           count_values(nodes[..node_count], 0) == node_count;
}

static void print_entry(const uint8_t[_Slice] line, struct IxNode[_Slice] node_buffer, uint8_t[_Slice] byte_buffer) {
    struct IxNode[_Slice] nodes = node_buffer[..sc_index_core_nodes(line)];
    uint8_t[_Slice] bytes = byte_buffer[..line.len];
    size_t offset = 0;
    enum IxStatus status = sc_index_core_parse(line, nodes, bytes, &offset);
    if (status != IX_OK) {
        print_failure(status);
        sc_print(" ");
        sc_print_u64(offset);
        return;
    }
    struct IxEntry e = {};
    status = sc_index_core_entry(nodes, bytes, "demo", &e);
    if (status != IX_OK) {
        print_failure(status);
        return;
    }
    print_span(bytes, e.version);
    sc_print(" ");
    print_span(bytes, e.checksum);
    sc_print(" ");
    print_span(bytes, e.tree_checksum);
    sc_print(e.tier == IX_FILC_C ? " filc-c " : " pure ");
    if (e.has_min_compiler) print_span(bytes, e.min_compiler);
    sc_print(e.yanked ? " yanked [" : " [");
    size_t at = e.first_dep;
    for (size_t i = 0; i < e.dep_count; ++i) {
        struct IxDep d = {};
        status = sc_index_core_dep(nodes, bytes, &at, &d);
        if (status != IX_OK) {
            print_failure(status);
            sc_print(" ");
            print_bytes(sc_index_core_dep_error(status));
            return;
        }
        if (i > 0) sc_print(", ");
        print_span(bytes, d.name);
        sc_print(" ");
        print_span(bytes, d.requirement);
        sc_print(" ");
        if (d.has_kind) print_span(bytes, d.kind);
        else sc_print("\"normal\"");
    }
    sc_print(at == 0 ? "]" : "] and more");
}

/* The status of the only dependency of an entry, read without the last node of the tree. */
static void print_short_dep(const uint8_t[_Slice] line, struct IxNode[_Slice] nodes, uint8_t[_Slice] bytes) {
    size_t offset = 0;
    struct IxEntry e = {};
    struct IxDep d = {};
    if (sc_index_core_parse(line, nodes, bytes, &offset) != IX_OK) return;
    if (sc_index_core_entry(nodes, bytes, "demo", &e) != IX_OK || e.dep_count != 1) return;
    size_t at = e.first_dep;
    sc_print("dep ");
    print_failure(sc_index_core_dep(nodes[..count_values(nodes, 0) - 1], bytes, &at, &d));
}

/* The entries of a package file, or with `count` only how many lines it has. */
static void print_lines(const uint8_t[_Slice] text, struct IxNode[_Slice] nodes, uint8_t[_Slice] bytes, bool count) {
    struct IxLines lines = {};
    for (;;) {
        struct IxSpan line = {};
        enum IxStatus status = sc_index_core_next_line(text, 0, &lines, &line);
        if (status == IX_NO_MORE_LINES) break;
        if (status != IX_OK) {
            print_failure(status);
            return;
        }
        if (count) continue;
        if (lines.count > 1) sc_print("\n");
        print_entry(text[line.at..line.at + line.len], nodes, bytes);
    }
    if (count) sc_print_u64(lines.count);
}

static void print_bucket_path(const uint8_t[_Slice] name) {
    uint8_t buffer[MAX_OUT] = {};
    size_t len = 0;
    enum IxStatus status = sc_index_core_bucket_path(name, buffer[..], &len);
    size_t need = len;
    for (size_t n = 0; n < need; ++n) {
        if (sc_index_core_bucket_path(name, buffer[..n], &len) != IX_NO_ROOM) sc_print("bad room ");
    }
    if (status == IX_OK) status = sc_index_core_bucket_path(name, buffer[..need], &len);
    if (status == IX_OK) print_bytes(buffer[..len]);
    else print_failure(status);
}

static size_t line_end(const uint8_t[_Slice] text, size_t at) {
    while (at < text.len && text[at] != '\n') ++at;
    return at;
}

static void print_download_url(const uint8_t[_Slice] text, bool files) {
    size_t a = line_end(text, 0);
    size_t b = line_end(text, a + 1);
    const uint8_t[_Slice] template = text[..a];
    const uint8_t[_Slice] name = text[a + 1..b];
    const uint8_t[_Slice] version = text[b + 1..];
    uint8_t buffer[MAX_OUT] = {};
    size_t len = 0;
    enum IxStatus status = sc_index_core_download_url(template, name, version, files, buffer[..], &len);
    size_t need = len;
    for (size_t n = 0; n < need; ++n) {
        if (sc_index_core_download_url(template, name, version, files, buffer[..n], &len) != IX_NO_ROOM) sc_print("bad room ");
    }
    if (need > 0) status = sc_index_core_download_url(template, name, version, files, buffer[..need], &len);
    if (status == IX_OK) print_bytes(buffer[..len]);
    else print_failure(status);
}

static void print_config(const uint8_t[_Slice] text, struct IxNode[_Slice] nodes, uint8_t[_Slice] bytes, bool files) {
    size_t offset = 0;
    enum IxStatus status = sc_index_core_parse(text, nodes, bytes, &offset);
    struct IxSpan template = {};
    if (status == IX_OK) status = sc_index_core_config(nodes, bytes, files, &template);
    if (status == IX_OK) print_span(bytes, template);
    else print_failure(status);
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

    struct IxNode node_buffer[MAX_NODES] = {};
    uint8_t byte_buffer[MAX_TEXT] = {};
    size_t at = 0;
    while (at < file.len) {
        uint8_t kind = file[at];
        at += 2;
        size_t length = parse_length(file, &at);
        if (length > MAX_TEXT) return 5;
        const uint8_t[_Slice] text = file[at..at + length];
        at += length;

        struct IxNode[_Slice] nodes = node_buffer[..sc_index_core_nodes(text)];
        uint8_t[_Slice] bytes = byte_buffer[..length];
        size_t offset = 0;
        struct IxSpan found = {};
        enum IxStatus status = IX_OK;
        switch (kind) {
            case 'j':
            case 'n':
                status = sc_index_core_parse(text, nodes, bytes, &offset);
                if (argc > 2) {
                    size_t count = count_values(nodes, 0);
                    print_node(nodes[..count - 1], bytes, 0);
                    return 6;
                }
                if (status != IX_OK) {
                    print_failure(status);
                    sc_print(" ");
                    sc_print_u64(offset);
                } else if (kind == 'j') {
                    print_node(nodes, bytes, 0);
                } else {
                    sc_print_u64(count_values(nodes, 0));
                }
                break;
            case 'r': sc_print(needs_room(text, nodes, bytes) ? "room" : "bad"); break;
            case 'c': print_config(text, nodes, bytes, false); break;
            case 'C': print_config(text, nodes, bytes, true); break;
            case 'p':
                if (argc > 2) {
                    print_short_dep(text, nodes, bytes);
                    return 6;
                }
                print_lines(text, node_buffer[..], byte_buffer[..], false);
                break;
            case 'l': print_lines(text, node_buffer[..], byte_buffer[..], true); break;
            case 'u':
            case 'U':
                status = sc_index_core_base_url(text, kind == 'U', &found);
                if (status == IX_OK) print_span(text, found);
                else print_failure(status);
                break;
            case 'b': print_bucket_path(text); break;
            case 'd': print_download_url(text, false); break;
            case 'D': print_download_url(text, true); break;
            case 'e': print_span(text, sc_index_core_cached_etag(text)); break;
            case 'h': print_span(text, sc_index_core_header_etag(text)); break;
            default: return 5;
        }
        sc_print("\n");
    }
    return 0;
}

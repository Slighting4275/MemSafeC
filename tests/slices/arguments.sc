/* `argv[i]` as `const uint8_t[_Slice]`: the argument's own bytes, without its NUL. */
#include "safec23.h"

struct Options { const uint8_t[_Slice] last; };

void keep(const uint8_t[_Slice] text, struct Options *out) { out->last = text; }

bool write_bracketed(const uint8_t[_Slice] text) {
    bool ok = sc_write_stdout("[", 1) == 1;
    if (text.len > 0) ok = sc_write_stdout(&text[0], text.len) == (int64_t)text.len && ok;
    return sc_write_stdout("]", 1) == 1 && ok;
}

int main(int argc, char **argv) {
    if (sc_bytes(argv[0]).len == 0) return 1;
    struct Options local = {};
    for (int i = 1; i < argc; ++i) {
        const uint8_t[_Slice] text = argv[i];
        keep(argv[i], &local);
        if (!write_bracketed(argv[i]) || local.last.len != text.len) return 2;
        if (text.len > 0 && (sc_bytes(argv[i])[0] != text[0] || sc_bytes(argv[i])[1..].len != text.len - 1)) return 3;
    }
    /* The arguments outlive main, like a literal. */
    local.last = argc > 1 ? argv[argc - 1] : "none";
    if (!write_bracketed(local.last)) return 4;
    sc_print(argc > 1 ? "yes" : "no");
    return 0;
}

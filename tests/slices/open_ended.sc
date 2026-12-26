/* `s[n..]`, `s[..m]` and `s[..]` mean `s[n..s.len]`, `s[0..m]` and `s[0..s.len]`. */
#include "safec23.h"

struct Holder { const uint8_t[_Slice] text; uint32_t words[3]; };

const uint8_t[_Slice] pick(const uint8_t[_Slice] s, uint32_t *calls) { *calls += 1; return s; }
const uint8_t[_Slice] tail(const uint8_t[_Slice] s, size_t n) { return s[n..]; }

int main(int argc, char **argv) {
    (void)argv;
    uint8_t bytes[5] = {1, 2, 3, 4, 5};
    uint8_t zeros[5] = {};
    /* The array's length is known here, so these need no runtime check. */
    if (zeros[2..].len != 3 || zeros[5..].len != 0) return 1;

    uint8_t[_Slice] m = bytes[..];
    if (m.len != 5) return 2;
    m[1..][0] = 9;
    if (m[1] != 9) return 3;

    const uint8_t[_Slice] c = m;
    if (c[0..].len != 5 || c[c.len..].len != 0) return 4;
    if (c[1..][1..].len != 3 || c[1..][1..][0] != 3) return 5;
    if (tail(c, 1).len != 4 || tail(c, 5).len != 0 || tail("abc", 1)[0] != 'b') return 6;

    /* The base and the bound are each evaluated once. */
    uint32_t calls = 0;
    if (pick(c, &calls)[2..].len != 3) return 7;
    if (calls != 1) return 8;
    size_t i = 0;
    if (c[i++..].len != 5) return 9;
    if (i != 1) return 10;

    struct Holder h = { .text = "hello", .words = {7, 8, 9} };
    if (h.text[1..][0] != 'e' || h.words[1..].len != 2 || h.words[1..][1] != 9 || h.words[..2].len != 2) return 11;
    if (sc_bytes("abcd")[2..].len != 2) return 12;

    /* `]]` after an open end closes both subscripts. */
    size_t index[2] = {1, 2};
    const size_t[_Slice] ix = index[..];
    if (c[ix[1..][0]] != 3 || c[ix[0]..][ix[1]] != 4) return 13;

    const uint8_t[_Slice] rest = c[(size_t)argc..];
    size_t sum = 0;
    for (size_t k = 0; k < rest.len; ++k) sum += rest[k];
    if (rest.len != 4 || sum != 9 + 3 + 4 + 5) return 14;
    sc_print("open-ended slices ok");
    return 0;
}

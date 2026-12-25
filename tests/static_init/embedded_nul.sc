#include <stddef.h>
#include <stdint.h>

/* A string literal keeps the bytes after an embedded NUL wherever it is used.
 * The test compares the output byte for byte: a literal cut short at its first
 * NUL would write the bytes of the next literal instead. Bytes that only a
 * pointer names are out of reach here, so the test looks for them in the image. */

struct Array { char text[8]; int x; };

static const struct Array file_array = { "op\0qr", 1 };

static int64_t literals(void) {
    int64_t n = sc_write_stdout("ab\0cd", 5);
    n += sc_write_stdout("ef\0gh", 6); /* With its own NUL. */
    n += sc_write_stdout("\0", 1);
    n += sc_write_stdout("\0\0x", 3);
    n += sc_write_stdout("y\0\x31;", 4); /* A digit after the NUL. */
    n += sc_write_stdout("z\0", 3);
    return n;
}

static int64_t arrays(void) {
    static const struct Array local_array = { "st\0uv", 1 };
    struct Array array = { "wx\0yz", 1 };
    int64_t n = sc_write_stdout(array.text, 8);
    array = file_array;
    n += sc_write_stdout(array.text, 8);
    array = local_array;
    return n + sc_write_stdout(array.text, 8);
}

static int64_t slices(void) {
    const uint8_t[_Slice] slice = "AB\0CD";
    if (slice.len != 5) return -1;
    return sc_write_stdout(&slice[0], slice.len);
}

int main(void) {
    if (sizeof("ab\0cd") != 6 || sc_strlen("ab\0cd") != 2) return 1;
    if (literals() != 22) return 2;
    if (arrays() != 24) return 3;
    if (slices() != 5) return 4;
    return 0;
}

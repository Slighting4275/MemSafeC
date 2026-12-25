/*
 * Runs src/backend/sha256.sc itself and prints one line per message:
 *   DIGEST               each NIST example, written as a string literal
 *   DIGEST               1,000,000 'a' bytes, streamed
 *   LENGTH DIGEST COUNT  a padding-boundary length of the pattern i * 7 + 3,
 *                        and how many ways of splitting it gave that digest
 * With an argument it asks for a digest in 31 bytes, which must trap.
 */
#include "backend/sha256.sc"

static constexpr size_t LONGEST = 128;

static void print_hex(const uint8_t[_Slice] bytes) {
    const uint8_t[_Slice] digits = "0123456789abcdef";
    for (size_t i = 0; i < bytes.len; ++i) {
        uint8_t pair[2] = { digits[bytes[i] >> 4], digits[bytes[i] & 15] };
        (void)sc_write_stdout(&pair[0], sizeof(pair));
    }
}

static void print_digest(const uint8_t[_Slice] message) {
    uint8_t digest[SHA_DIGEST] = {};
    sc_sha256_core_digest(message, digest[0..SHA_DIGEST]);
    print_hex(digest[0..SHA_DIGEST]);
    sc_print("\n");
}

static bool same(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

/* Whether message hashes to expected in pieces: `first` bytes, then `step` at a time. */
static bool streams_to(const uint8_t[_Slice] message, size_t first, size_t step, const uint8_t[_Slice] expected) {
    struct ShaState s = {};
    sc_sha256_core_init(&s);
    sc_sha256_core_update(&s, message[0..first]);
    size_t at = first;
    while (at < message.len) {
        size_t end = message.len - at > step ? at + step : message.len;
        sc_sha256_core_update(&s, message[at..end]);
        at = end;
    }
    sc_sha256_core_update(&s, "");
    uint8_t digest[SHA_DIGEST] = {};
    sc_sha256_core_final(&s, digest[0..SHA_DIGEST]);
    return same(digest[0..SHA_DIGEST], expected);
}

static void print_boundary(const uint8_t[_Slice] message) {
    static const size_t steps[6] = { 1, 3, 55, 63, 64, 65 };
    uint8_t digest[SHA_DIGEST] = {};
    sc_sha256_core_digest(message, digest[0..SHA_DIGEST]);
    uint64_t matches = 0;
    for (size_t first = 0; first <= message.len; ++first) {
        for (size_t i = 0; i < 6; ++i) {
            if (streams_to(message, first, steps[i], digest[0..SHA_DIGEST])) ++matches;
        }
    }
    sc_print_u64(message.len);
    sc_print(" ");
    print_hex(digest[0..SHA_DIGEST]);
    sc_print(" ");
    sc_print_u64(matches);
    sc_print("\n");
}

static void print_million(void) {
    uint8_t chunk[1000] = {};
    for (size_t i = 0; i < 1000; ++i) chunk[i] = 'a';
    struct ShaState s = {};
    sc_sha256_core_init(&s);
    for (size_t i = 0; i < 1000; ++i) sc_sha256_core_update(&s, chunk[0..1000]);
    uint8_t digest[SHA_DIGEST] = {};
    sc_sha256_core_final(&s, digest[0..SHA_DIGEST]);
    print_hex(digest[0..SHA_DIGEST]);
    sc_print("\n");
}

int main(int argc, char *argv[]) {
    (void)argv;
    print_digest("");
    print_digest("abc");
    print_digest(sc_bytes("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"));
    print_million();

    static const size_t lengths[8] = { 55, 56, 63, 64, 65, 119, 120, 128 };
    uint8_t pattern[LONGEST] = {};
    for (size_t i = 0; i < LONGEST; ++i) pattern[i] = (uint8_t)(i * 7 + 3);
    for (size_t i = 0; i < 8; ++i) {
        size_t length = lengths[i];
        print_boundary(pattern[0..length]);
    }

    if (argc > 1) {
        uint8_t digest[SHA_DIGEST] = {};
        sc_sha256_core_digest("abc", digest[0..SHA_DIGEST - 1]);
    }
    return 0;
}

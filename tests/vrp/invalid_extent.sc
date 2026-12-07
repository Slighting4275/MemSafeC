#include <stdint.h>
#include <stddef.h>

static void enlarge(size_t *n) { *n = 64; }

void unguarded_join(size_t n, bool check) {
    uint8_t a[8] = {};
    if (check && n > sizeof(a)) return;
    sc_memset(a, 0, n);
}

void stale_alias(size_t n) {
    uint8_t a[8] = {};
    if (n > sizeof(a)) return;
    enlarge(&n);
    sc_memset(a, 0, n);
}

void signed_wrap(int n) {
    uint8_t a[8] = {};
    if (n > 8) return;
    sc_memset(a, 0, (size_t)n);
}

void narrowed_addition(void) {
    uint8_t a[8] = {};
    uint8_t n = 255;
    n += 10;
    sc_memset(a, 0, n);
}

void wrong_operand_extent(size_t n) {
    uint8_t a[8] = {};
    uint8_t b[4] = {};
    if (n > sizeof(a)) return;
    sc_memcpy(a, b, n);
}

void remaining_extent(size_t offset, size_t n) {
    uint8_t a[8] = {};
    if (offset >= sizeof(a) || n > sizeof(a)) return;
    sc_memset(&a[offset], 0, n);
}

void reassigned_offset(size_t offset, size_t n) {
    uint8_t a[8] = {};
    if (offset >= sizeof(a) || n > sizeof(a) - offset) return;
    offset = 7;
    sc_memset(&a[offset], 0, n);
}

void promoted_sizeof(void) {
    uint8_t a[1] = {};
    uint8_t n = 0;
    sc_memset(a, 0, sizeof(n + 1));
}

void array_parameter(uint8_t a[8], size_t n) {
    if (n > 8) return;
    sc_memset(a, 0, n);
}

void expanded_argument(const uint8_t[_Slice] s) {
    uint8_t a[8] = {};
    sc_memset(a, s, 0);
}

void argument_side_effect(size_t n) {
    uint8_t a[8] = {};
    if (n > sizeof(a)) return;
    sc_memset(a, (uint8_t)(n = 64), n);
}

void conditional_array(bool large, size_t n) {
    uint8_t a[8] = {};
    uint8_t b[2] = {};
    if (n > sizeof(a)) return;
    sc_memset(large ? a : b, 0, n);
}

struct Flag { unsigned int bit : 1; };

void bitfield_promotion(struct Flag f) {
    uint8_t a[8] = {};
    size_t n = 4;
    int negative = -1;
    if (negative < f.bit) n = 64;
    sc_memset(a, 0, n);
}

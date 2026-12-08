#include <stddef.h>
#include <stdint.h>

#define INDEX_MAX ((size_t)-1)
#define SIGNED_MIN32 (-2147483647 - 1)
#define SIGNED_MIN16 (-32768)

uint32_t pair_sum(const uint8_t[_Slice] data, size_t count) {
    if (count > INDEX_MAX / 2 || count * 2 > data.len) return 0;
    uint32_t sum = 0;
    for (size_t i = 0; i < count; ++i) {
        sum += (uint32_t)data[(size_t)2 * i] + (uint32_t)data[(size_t)2 * i + 1];
    }
    return sum;
}

uint32_t complete_pairs(const uint8_t[_Slice] data) {
    size_t count = data.len / 2;
    uint32_t sum = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t pos = i * 2;
        sum += (uint32_t)data[pos] + (uint32_t)data[pos + 1];
    }
    return sum;
}

uint32_t guarded_pairs(const uint8_t[_Slice] data, size_t count) {
    size_t complete = data.len / 2;
    if (count > complete) return 0;
    uint32_t sum = 0;
    for (size_t i = 0; i < count; ++i) sum += (uint32_t)data[i * 2 + 1];
    return sum;
}

uint32_t cached_pair(const uint8_t[_Slice] data, size_t start, size_t end) {
    if (start > end || end > data.len) return 0;
    if (start == end) return 0;
    const uint8_t[_Slice] window = data[start..end];
    return complete_pairs(window);
}

uint32_t moving_slice(const uint8_t[_Slice] data) {
    const uint8_t[_Slice] rest = data;
    uint32_t sum = 0;
    while (rest.len != 0) {
        sum += (uint32_t)rest[0];
        rest = rest[1..rest.len];
    }
    return sum;
}

uint32_t checked_pair(const uint8_t[_Slice] data, size_t i, size_t count) {
    uint32_t sum = 0;
    for (; i < count; ++i) {
        sc_print("before\n");
        sum += (uint32_t)data[(size_t)2 * i + 1];
        sc_print("after\n");
    }
    return sum;
}

int32_t signed_min(int32_t a, int32_t b) { return a < b ? a : b; }
uint32_t unsigned_max(uint32_t a, uint32_t b) { return b < a ? a : b; }
int32_t int_abs(int32_t x) { return x < 0 ? -x : x; }
int32_t narrow_abs(int16_t x) { return x < 0 ? -x : x; }

float minimum(float a, float b) { return a < b ? a : b; }
float maximum(float a, float b) { return b < a ? a : b; }
float magnitude(float x) { return x < 0 ? -x : x; }
float clamp(float x, float lo, float hi) {
    float lower = x < lo ? lo : x;
    return lower > hi ? hi : lower;
}

/* Copy the object representation without a numeric conversion. */
static float float_from_bits(uint32_t bits) {
    float value = (float)0;
    __unsafe {
        sc_memcpy((uint8_t *)&value, (const uint8_t *)&bits, sizeof(bits));
    }
    return value;
}

static uint32_t float_bits(float value) {
    uint32_t bits = 0;
    __unsafe {
        sc_memcpy((uint8_t *)&bits, (const uint8_t *)&value, sizeof(bits));
    }
    return bits;
}

static bool float_edges(void) {
    float nz = float_from_bits(0x80000000U);
    float pz = float_from_bits(0x00000000U);
    float a = float_from_bits(0x7fc00123U);
    float b = float_from_bits(0xffc00456U);
    float minus_two = (float)-2;
    float plus_two = (float)2;
    if (float_bits(minimum(nz, pz)) != 0x00000000U) return false;
    if (float_bits(minimum(pz, nz)) != 0x80000000U) return false;
    if (float_bits(maximum(nz, pz)) != 0x00000000U) return false;
    if (float_bits(maximum(pz, nz)) != 0x80000000U) return false;
    if (float_bits(minimum(a, nz)) != 0x80000000U) return false;
    if (float_bits(minimum(nz, a)) != 0x7fc00123U) return false;
    if (float_bits(maximum(a, b)) != 0xffc00456U) return false;
    if (float_bits(maximum(b, a)) != 0x7fc00123U) return false;
    if (float_bits(magnitude(nz)) != 0x80000000U) return false;
    if (float_bits(magnitude(pz)) != 0x00000000U) return false;
    if (float_bits(magnitude(b)) != 0xffc00456U) return false;
    if (magnitude(minus_two) != plus_two || magnitude(plus_two) != plus_two) return false;
    if (float_bits(clamp(nz, minus_two, plus_two)) != 0x80000000U) return false;
    if (float_bits(clamp(a, minus_two, plus_two)) != 0x7fc00123U) return false;
    return clamp((float)-3, minus_two, plus_two) == minus_two &&
           clamp((float)3, minus_two, plus_two) == plus_two;
}

int main(int argc, char **argv) {
    uint8_t data[5] = { 1, 2, 3, 4, 5 };
    if (argc == 2) {
        char mode = argv[1][0];
        if (mode == 'u') return (int)checked_pair(data[0..1], 0, 1);
        if (mode == 'w') return (int)checked_pair(data[0..1], INDEX_MAX / 2 + 1, INDEX_MAX / 2 + 2);
        if (mode == 'z') return (int)checked_pair(data[0..0], INDEX_MAX, INDEX_MAX);
        if (mode == 'c') return checked_pair(data[0..2], INDEX_MAX / 2 + 1, INDEX_MAX / 2 + 2) == 2 ? 0 : 1;
        if (mode == 'o') {
            sc_print("before\n");
            return int_abs(SIGNED_MIN32);
        }
        return 2;
    }
    if (pair_sum(data[0..5], 2) != 10 || pair_sum(data[0..5], 3) != 0 ||
        pair_sum(data[0..0], 0) != 0 || complete_pairs(data[0..5]) != 10 ||
        guarded_pairs(data[0..5], 2) != 6 || guarded_pairs(data[0..5], 3) != 0 ||
        cached_pair(data[0..5], 1, 5) != 14 || cached_pair(data[0..5], 5, 5) != 0 ||
        moving_slice(data[0..5]) != 15 || moving_slice(data[0..0]) != 0) return 3;
    int16_t narrow = SIGNED_MIN16;
    if (signed_min(SIGNED_MIN32, narrow) != SIGNED_MIN32 || unsigned_max(0x80000000U, 1U) != 0x80000000U ||
        narrow_abs(narrow) != 32768 || int_abs(SIGNED_MIN32) != SIGNED_MIN32) return 4;
    if (!float_edges()) return 5;
    sc_print("scalar hardening passed\n");
    return 0;
}

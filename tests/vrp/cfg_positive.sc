#include <stdint.h>
#include <stddef.h>

typedef uint8_t Byte;

static void reset_index(size_t *idx) {
    *idx = 2;
}

int joined_index(bool first) {
    int a[4] = { 1, 7, 3, 4 };
    size_t i;
    if (first) i = 1;
    else i = 3;
    return a[i];
}

int joined_relation(const int[_Slice] s, size_t i, bool first) {
    if (first) {
        if (i >= s.len) return 0;
    } else {
        if (!(i < s.len)) return 0;
    }
    return s[i];
}

int short_circuit(const int[_Slice] s, size_t i) {
    return i < s.len && s[i] == 7;
}

int copied_loop_bound(const int[_Slice] s) {
    size_t end = s.len;
    size_t i = 0;
    int sum = 0;
    while (i < end) {
        if (i == 1) {
            i += 1;
            continue;
        }
        sum += s[i];
        ++i;
    }
    return sum;
}

int loop_exit(void) {
    int a[4] = { 1, 7, 3, 4 };
    size_t i = 0;
    while (i < 3) ++i;
    return a[i];
}

int refreshed_after_alias(const int[_Slice] s, size_t i) {
    reset_index(&i);
    if (i >= s.len) return 0;
    return s[i];
}

int dynamic_remaining(size_t at, size_t len) {
    uint8_t a[8] = {};
    if (at >= sizeof(a) || len > sizeof(a) - at) return 0;
    sc_memset(&a[at], 42, len);
    return a[at];
}

int signed_length(int len) {
    uint8_t a[8] = {};
    if (len < 0 || len > 8) return 0;
    sc_memset(a, 42, (size_t)len);
    return a[0];
}

int dynamic_copy(size_t len) {
    uint8_t a[8] = {};
    uint8_t b[4] = { 42, 7, 3, 4 };
    if (len > sizeof(a) || len > sizeof(b)) return 0;
    sc_memcpy(a, b, len);
    return a[0];
}

int converted_length(uint16_t count) {
    uint8_t a[4] = {};
    uint8_t len = (uint8_t)count;
    if (len > 4 * sizeof(Byte)) return 0;
    sc_memset(a, 42, len);
    return a[0];
}

int main(void) {
    int a[4] = { 1, 7, 3, 4 };
    const int[_Slice] s = a[0..4];
    if (joined_index(true) != 7 || joined_index(false) != 4) return 1;
    if (joined_relation(s, 1, true) != 7 || joined_relation(s, 4, false) != 0) return 2;
    if (short_circuit(s, 4) != 0 || short_circuit(s, 1) != 1) return 3;
    if (copied_loop_bound(s) != 8 || loop_exit() != 4) return 4;
    if (refreshed_after_alias(s, 99) != 3) return 5;
    if (dynamic_remaining(3, 5) != 42 || dynamic_remaining(3, 6) != 0) return 6;
    if (signed_length(8) != 42 || signed_length(-1) != 0) return 7;
    if (dynamic_copy(4) != 42 || dynamic_copy(5) != 0) return 8;
    if (converted_length(260) != 42 || converted_length(261) != 0) return 9;
    return 0;
}

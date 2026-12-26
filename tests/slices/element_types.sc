/* Slices of every element whose C type is not a single word: integers spelled with several
 * words, two enums, `_BitInt` of two widths and both signs, pointers and slices.
 *
 * Without arguments the program prints what it reads back. With n arguments it prints
 * "before" and makes the n-th out-of-bounds access, which must trap. */
#include "safec23.h"

enum Shade : uint8_t { DARK, DIM, LIGHT };
enum Level : uint32_t { LOW = 7, MIDDLE = 70000, HIGH = 4000000000 };

typedef const uint8_t[_Slice] Text;

#define ELEMENT(T, NAME)                                                                      \
    T NAME##_get(const T[_Slice] s, size_t i) { return s[i]; }                                \
    void NAME##_set(T[_Slice] s, size_t i, T value) { s[i] = value; }                         \
    const T[_Slice] NAME##_tail(const T[_Slice] s, size_t from) { return s[from..]; }         \
    T[_Slice] NAME##_rest(T[_Slice] s) { return s[1..]; }                                     \
    /* Writes through a sub-slice change one element and leave its neighbors alone. */        \
    bool NAME##_ok(T low, T middle, T high) {                                                 \
        T a[4] = { low, low, low, low };                                                      \
        T[_Slice] all = a[..];                                                                \
        T[_Slice] rest = NAME##_rest(all);                                                    \
        rest[0] = high;                                                                       \
        NAME##_set(all, 2, middle);                                                           \
        const T[_Slice] view = all;                                                           \
        const T[_Slice] tail = NAME##_tail(view, 1);                                          \
        return view.len == 4 && rest.len == 3 && tail.len == 3 && tail[1..].len == 2 &&       \
               NAME##_get(view, 0) == low && NAME##_get(all, 1) == high && tail[0] == high && \
               tail[1..][0] == middle && view[3] == low && NAME##_tail(view, 4).len == 0;     \
    }                                                                                         \
    /* `past` is 4, one more than the last index, and nothing in range is accessed. */        \
    void NAME##_trap(int kind, size_t past, T value) {                                        \
        T a[4] = { value, value, value, value };                                              \
        if (kind == 0) { if (NAME##_get(a[..], past) == value) sc_print("read"); }            \
        else if (kind == 1) { NAME##_set(a[..], past, value); sc_print("written"); }          \
        else { if (NAME##_tail(a[..], past + 1).len > 0) sc_print("sliced"); }                \
    }

ELEMENT(unsigned long, ulong)
ELEMENT(long long, llong)
ELEMENT(unsigned long long, ullong)
ELEMENT(signed char, schar)
ELEMENT(unsigned char, uchar)
ELEMENT(unsigned short, ushort)
ELEMENT(unsigned int, uint)
ELEMENT(enum Shade, shade)
ELEMENT(enum Level, level)
ELEMENT(_BitInt(17), bit17)
ELEMENT(unsigned _BitInt(17), ubit17)
ELEMENT(unsigned _BitInt(40), ubit40)

int32_t number_at(const int32_t *v[_Slice], size_t i) { return *v[i]; }
uint8_t byte_at(const uint8_t *v[_Slice], size_t i) { return *v[i]; }
uint8_t letter_at(const Text[_Slice] v, size_t i, size_t j) { return v[i][j]; }

/* The number of the element, with `!` if a check failed. */
void show(bool ok, uint64_t value) {
    sc_print_u64(value);
    sc_print(ok ? " " : "! ");
}

int values(void) {
    show(ulong_ok(1, 2, 4294967295), 1);
    show(llong_ok(-9223372036854775807LL - 1, -1, 9223372036854775807LL), 2);
    show(ullong_ok(0, 1, 18446744073709551615ULL), 3);
    show(schar_ok(-128, -1, 127), 4);
    show(uchar_ok(0, 128, 255), 5);
    show(ushort_ok(0, 32768, 65535), 6);
    show(uint_ok(0, 2147483648, 4294967295), 7);
    show(shade_ok(DARK, DIM, LIGHT), 8);
    show(level_ok(LOW, MIDDLE, HIGH), 9);
    show(bit17_ok(-65536, -1, 65535), 10);
    show(ubit17_ok(0, 65536, 131071), 11);
    show(ubit40_ok(0, 1, 1099511627775), 12);

    /* The values themselves, with two enums and two widths in one function. */
    enum Shade shades[3] = { DARK, LIGHT, DIM };
    const enum Level levels[2] = { MIDDLE, HIGH };
    const enum Shade[_Slice] s = shades[1..];
    const enum Level[_Slice] l = levels[..];
    sc_print_u64((uint64_t)s[0]); sc_print(" ");
    sc_print_u64((uint64_t)l[1]); sc_print(" ");
    _BitInt(17) narrow[2] = { -65536, 65535 };
    unsigned _BitInt(40) wide[2] = { 1099511627775, 5 };
    sc_print_i64((int64_t)bit17_get(narrow[..], 0)); sc_print(" ");
    sc_print_u64((uint64_t)ubit40_get(wide[..], 0)); sc_print(" ");
    unsigned long long big[2] = { 3, 18446744073709551615ULL };
    sc_print_u64(ullong_tail(big[..], 1)[0]); sc_print(" ");

    int32_t one = 11;
    int32_t two = 22;
    uint8_t byte = 33;
    const int32_t *numbers[2] = { &one, &two };
    const uint8_t *bytes[1] = { &byte };
    Text words[2] = { "ab", "cde" };
    sc_print_i64(number_at(numbers[..], 1)); sc_print(" ");
    sc_print_u64(byte_at(bytes[..], 0)); sc_print(" ");
    sc_print_u64(letter_at(words[..], 1, 2));
    return 0;
}

int main(int argc, char **argv) {
    (void)argv;
    if (argc == 1) return values();
    int n = argc - 2;
    int kind = n % 3;
    size_t past = argc > 100 ? 0 : 4; /* Not known when compiling. */
    sc_print("before");
    switch (n / 3) {
        case 0: ulong_trap(kind, past, 1); break;
        case 1: llong_trap(kind, past, 1); break;
        case 2: ullong_trap(kind, past, 1); break;
        case 3: schar_trap(kind, past, 1); break;
        case 4: uchar_trap(kind, past, 1); break;
        case 5: ushort_trap(kind, past, 1); break;
        case 6: uint_trap(kind, past, 1); break;
        case 7: shade_trap(kind, past, LIGHT); break;
        case 8: level_trap(kind, past, HIGH); break;
        case 9: bit17_trap(kind, past, 1); break;
        case 10: ubit17_trap(kind, past, 1); break;
        case 11: ubit40_trap(kind, past, 1); break;
        default: return 9; /* There is no such access. */
    }
    return 8;
}

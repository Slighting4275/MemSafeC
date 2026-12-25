/*
 * String literals as const uint8_t[_Slice] values. With no arguments it prints
 * one line per value, its length and then its bytes in decimal. With N
 * arguments it makes the Nth out-of-bounds access, which must trap.
 */
#include <stddef.h>
#include <stdint.h>

struct Names {
    const uint8_t[_Slice] first;
    const uint8_t[_Slice] second;
};

static void show(const uint8_t[_Slice] s) {
    sc_print_u64((uint64_t)s.len);
    for (size_t i = 0; i < s.len; ++i) {
        sc_print(" ");
        sc_print_u64((uint64_t)s[i]);
    }
    sc_print("\n");
}

static uint8_t at(const uint8_t[_Slice] s, size_t i) { return s[i]; }

static size_t cut(const uint8_t[_Slice] s, size_t from, size_t to) { return s[from..to].len; }

static const uint8_t[_Slice] nth(uint32_t n) {
    if (n == 0) return "";
    const uint8_t[_Slice] local = "xa\0b";
    return n == 1 ? "abc" : local[1..local.len];
}

static struct Names names(void) {
    struct Names n = { .first = "one", .second = "2" };
    n.second = "two";
    return n;
}

static void values(void) {
    const uint8_t[_Slice] s = "";
    show(s);
    s = "abc";
    show(s);
    show("\n\t\r\"\\");
    show("a\0b");
    show("\x00\x7f\xff");
    show("line1\n");
    show("\a\b\f\v\?\'");
    for (uint32_t i = 0; i < 3; ++i) show(nth(i));

    struct Names n = names();
    show(n.first);
    show(n.second);
    const uint8_t[_Slice] list[2] = { "p", "qr" };
    show(list[1]);

    s = "0123456789";
    show(s[2..5]);
    show(s[10..10]);
    uint8_t local[2] = { 1, 2 };
    bool yes = s.len == 10;
    show(yes ? "yes" : "no");
    show(yes ? "text" : local[0..2]);
    show(yes ? local[0..2] : "text");
}

static size_t traced(size_t n) {
    sc_print_u64((uint64_t)n);
    sc_print(" ");
    return n;
}

/* A sub-slice or conditional is evaluated before the index applied to it. */
static void order(void) {
    const uint8_t[_Slice] s = "abcdef";
    sc_print_u64((uint64_t)s[traced(1)..traced(5)][traced(2)]);
    sc_print("\n");
    sc_print_u64((uint64_t)(traced(3) == 3 ? s : "zz")[traced(0)]);
    sc_print("\n");
}

static void explicit_values(void) {
    auto t = sc_bytes("auto");
    show(t);
    show(sc_bytes("hello")[1..3]);
    sc_print_u64((uint64_t)sc_bytes("a\0b").len);
    sc_print(" ");
    sc_print_u64((uint64_t)sc_bytes("").len);
    sc_print("\n");
    sc_print_u64((uint64_t)sc_bytes("abc")[0]);
    sc_print("\n");
    /* The operand's type decides: a slice, or C's array of four characters. */
    sc_print_u64((uint64_t)(sizeof(sc_bytes("abc")) == sizeof(const uint8_t[_Slice]) && sizeof("abc") == 4));
    sc_print("\n");
}

int main(int argc, char *argv[]) {
    const uint8_t[_Slice] s = "abc";
    if (argc == 2) return (int)at(s, s.len);
    if (argc == 3) return (int)at("", 0);
    if (argc == 4) return (int)cut("abc", 1, 4);
    if (argc == 5) return (int)cut("abc", 2, 1);
    values();
    explicit_values();
    order();
    return 0;
}

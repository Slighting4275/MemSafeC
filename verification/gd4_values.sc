int compare(double x, double y) {
    return (x < y) + 2*(x <= y) + 4*(x == y) + 8*(x != y) + 16*(x >= y) + 32*(x > y) + 64*(!x);
}
int narrow(int8_t x, uint8_t y) { return x < y; }
int main(void) {
    uint64_t bits[10]={0,0x8000000000000000ULL,1,0x8000000000000001ULL,
        0x3ff0000000000000ULL,0xbff0000000000000ULL,0x7ff0000000000000ULL,
        0xfff0000000000000ULL,0x7ff8000000000001ULL,0xfff8000000000002ULL};
    for (size_t i=0;i<10;i++) {
        for (size_t j=0;j<10;j++) {
            sc_print_i64(compare(sc_bit_cast(double,bits[i]),sc_bit_cast(double,bits[j])));
            sc_print_i64(999);
        }
    }
    for (int i=-128;i<128;i++) {
        for (int j=0;j<256;j++) {
            if (narrow((int8_t)i,(uint8_t)j) != (i < j)) { return 1; }
        }
    }
    return 0;
}

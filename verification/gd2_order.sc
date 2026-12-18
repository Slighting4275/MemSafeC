int mark(int a, int b) { sc_print_i64(a); return b; }
int main(void) {
    int a[2]={1,2};
    a[(size_t)sc_bit_cast(uint32_t,mark(1,0))]=mark(2,3);
    sc_print_i64(a[0]);
    return 0;
}

int mark(int a, int b) { sc_print_i64(a); return b; }
int main(void) {
    int a[2]={1,2};
    a[(size_t)mark(1,0)]=mark(2,3);
    sc_print_i64(a[0]);
    a[(size_t)mark(4,1)]+=mark(5,4);
    sc_print_i64(a[1]);
    return 0;
}

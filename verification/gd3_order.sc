int mark(int a, int b) { sc_print_i64(a); return b; }
struct Id { int v; };
int main(void) {
    int a[2]={1,2};
    a[(size_t)((struct Id){mark(1,0)}).v]=mark(2,3);
    sc_print_i64(a[0]);
    return 0;
}

int mark(int a, int b) { sc_print_i64(a); return b; }
struct Cell { int value; };
int main(void) {
    int a[2]={1,2};
    a[(size_t)(mark(1,0)+1)]=mark(2,3);
    sc_print_i64(a[1]);
    struct Cell cells[2]={{0},{0}};
    cells[(size_t)mark(4,1)].value=mark(5,6);
    sc_print_i64(cells[1].value);
    int i=1;
    a[(size_t)(i ? mark(7,0) : mark(0,1))]=mark(8,9);
    sc_print_i64(a[0]);
    return 0;
}

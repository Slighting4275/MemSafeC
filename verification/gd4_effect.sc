int mark(int x) { sc_print_i64(x); return x; }
int both(int x, int y) { if (mark(x) && mark(y)) { return 1; } else { return 0; } }
int either(int x, int y) { if (mark(x) || mark(y)) { return 1; } else { return 0; } }
int down(int x) { if (x > 0) { sc_print_i64(x); return down(x - 1); } else { return 7; } }
int main(void) {
    sc_print_i64(both(0,1));
    sc_print_i64(both(1,0));
    sc_print_i64(both(1,1));
    sc_print_i64(either(1,0));
    sc_print_i64(either(0,0));
    sc_print_i64(either(0,1));
    return down(4);
}

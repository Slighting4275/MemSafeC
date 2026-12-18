[[sc::drop(finish)]] struct Token { int value; };
void finish(struct Token *p) { sc_print_i64(p->value); }
int mark(int x) { sc_print_i64(x); return x; }
int nested(void) {
    int x = 1;
    defer { sc_print_i64(x); }
    defer { x += 1; }
    x = 2;
    {
        int x = mark(4);
        defer { sc_print_i64(x); }
        {
            struct Token x = {5};
            return 0;
        }
    }
}
int main(void) {
    int x = 6;
    defer { sc_print_i64(x); }
    for (int x = mark(7); ; ) { break; }
    for (int i = 0; i < 2; ++i) {
        if (i == 1) {
            defer { sc_print_i64(x); }
            int x = mark(8);
        }
    }
    return nested();
}

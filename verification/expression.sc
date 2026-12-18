unsigned mark(unsigned n, unsigned v) { sc_print_i64(n); return v; }
[[sc::drop(finish)]] struct Token { int code; };
void finish(struct Token *t) { sc_print_i64(t->code); }
void replace(void) {
    struct Token a = {6};
    a = (struct Token){7};
    sc_print_i64(a.code);
}
unsigned stop(void) { sc_print_i64(8); sc_exit(37); return 0; }
int main(int argc, char **argv) {
    int a[5] = {11,22,33,44,55};
    if (argc > 1) {
        int[_Slice] never = a[stop()..4][mark(9,0)..1];
        return never[0];
    }
    int[_Slice] s = a[mark(1,1)..mark(2,5)][mark(3,1)..mark(4,3)];
    sc_print_i64(s[0]);
    sc_print_i64(s[1]);
    replace();
    return 0;
}

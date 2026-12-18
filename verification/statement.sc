[[sc::drop(finish)]] struct Token { int code; };
void finish(struct Token *p) { sc_print_i64(p->code); }
int shadow(void) {
    int x = 3;
    defer { sc_print_i64(x); }
    { int x = 4; return x; }
}
int route(int n) {
    arena A {
        struct Token a = {1};
        defer { sc_print_i64(2); }
        for (int i = 0; i < 3; ++i) {
            arena B {
                struct Token b = {3};
                defer { sc_print_i64(4); }
                if (i == 0) continue;
                if (n == 1) break;
                if (n == 2) goto done;
                if (n == 3) return i;
                if (n == 4) sc_exit(37);
            }
        }
        sc_print_i64(5);
    }
done: return n;
}
int main(int argc, char **argv) {
    sc_print_i64(shadow());
    sc_print_i64(route(argc - 1));
    return 0;
}

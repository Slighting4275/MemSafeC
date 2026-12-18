[[sc::drop(finish)]] struct Token { int code; };
void finish(struct Token *t) { sc_print_i64(t->code); }
struct Token make_token(int n) { sc_print_i64(1); return (struct Token){n}; }
struct Token *slot(struct Token *p) { sc_print_i64(2); return p; }
int main(void) {
    struct Token t = {3};
    *slot(&t) = make_token(4);
    sc_print_i64(t.code);
    return 0;
}

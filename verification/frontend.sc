int combine(int a, int b) { return a + b; }

int route(int n) {
    int x = 1;
    {
        int x = 7;
        x &= 3;
        x |= 4;
        x ^= 1;
        x <<= 1;
        x >>= 1;
    }
    while (n) {
        defer { x += 1; }
        if ((n & 1) && (n & 2)) { x ^= 3; }
        if ((n & 4) || (n & 2)) { x |= 1; }
        n -= 1;
        if (n & 4) { continue; }
        if (n & 8) { break; }
    }
    return n ? combine(x, n) : combine(n, x);
}

int main(void) { return route(3); }

[[sc::drop(finish)]] struct Token { int value; };
void finish(struct Token *v) { sc_print_i64(v->value); }
void observe(int v) { sc_print_i64(v); }
int cleanup(int n) {
    arena A {
        struct Token a = {1};
        defer { observe(n); }
        struct Token b = {2};
        defer { observe(3); }
        return n;
    }
}

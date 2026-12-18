[[sc::drop(finish)]] struct Token { int id; };
struct Pair { struct Token left; struct Token right; };
static void note(int n) { sc_print_i64(n); sc_print(" "); }
static void finish(struct Token *t) {
    note(t->id);
    if (t->id == 90) sc_exit(23);
    if (t->id > 100) { int a[2] = {1,2}; note(a[(unsigned)t->id]); }
}
static void sink(struct Token value) { note(30); }
static struct Pair pair(void) { return (struct Pair){{7},{8}}; }
static void route(int n) {
    struct Token a = {1};
    int marker = 10;
    defer { note(marker); }
    defer { note(12); }
    marker = 11;
    {
        struct Token b = {2};
        if (n == 1) sink(b);
        b = (struct Token){3};
        defer { note(13); }
        if (n == 2) return;
        if (n == 3) goto done;
        struct Token array[2] = {{4},{5}};
    }
    { struct Token part = pair().left;
    note(14); }
done:
    note(15);
}
int main(int argc, char **argv) {
    (void)argv;
    if (argc == 4) {
        struct Token reserve = {96};
        struct Token bad = {100+argc};
        defer { note(97); }
        return 0;
    }
    if (argc == 2) {
        struct Token reserve = {91};
        struct Token stop = {90};
        defer { note(92); }
        return 0;
    }
    if (argc == 3) {
        struct Token reserve = {93};
        defer { note(94); }
        defer { note(95); sc_exit(24); }
        return 0;
    }
    for (int i = 0; i < 4; ++i) route(i);
    for (int j = 0; j < 3; ++j) {
        struct Token step = {20+j};
        defer { note(25); }
        if (j == 0) continue;
        if (j == 2) break;
        switch(j) {
            case 1: {struct Token arm = {26};} [[fallthrough]];
            default: note(27); break;
        }
    }
    arena A {
        int *p = arena_alloc(A,int);
        *p = 28;
        struct Token dependent = {29};
        defer { note(*p); }
    }
    return 0;
}

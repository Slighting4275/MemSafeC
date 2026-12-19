struct Cell { const int *ref; const int *other; };
[[sc::drop(commit)]] struct Job { int enabled; struct Cell *target; };
void commit(struct Job *j) {
    if (j->enabled) { j->target->ref = j->target->other; }
}
int run(int choose, int enabled) {
    int x = 3;
    int y = 5;
    int z = 7;
    struct Cell a = {&x,&z};
    struct Cell b = {&y,&z};
    {
        struct Cell *dest = &a;
        if (choose) { dest = &b; }
        struct Job task = {enabled, dest};
    }
    z = 9;
    return *a.ref * 10 + *b.ref;
}
int main(void) {
    sc_print_i64(run(0,0));
    sc_print_i64(run(0,1));
    sc_print_i64(run(1,0));
    sc_print_i64(run(1,1));
    return 0;
}

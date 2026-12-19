struct Links { const int *keep; const int *replacement; const int *untouched; };
[[sc::drop(update)]] struct Guard { int active; struct Links *slot; };
void update(struct Guard *g) {
    if (g->active) { g->slot->keep = g->slot->replacement; }
}
int carry(int n) {
    int x=3; int y=7; int z=5;
    struct Links a={&x,&y,&z};
    while (n>0) {
        arena A {
            int *p=arena_alloc(A,int);
            *p=n;
            struct Guard guard={*p==2,&a};
        }
        z=n;
        n=n-1;
    }
    y=9;
    return *a.keep;
}
int main(void) {
    sc_print_i64(carry(0));
    sc_print_i64(carry(1));
    sc_print_i64(carry(4));
    return 0;
}

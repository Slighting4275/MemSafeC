struct Pair { const int *x; const int *y; };
[[sc::drop(show)]] struct Watch { const int *ref; };
void show(struct Watch *w) { sc_print_i64(*w->ref); }
int run(int n) {
    arena a {
        int z=9;
        int i=0;
        while(i<n) {
            int *p=arena_alloc(a,int);
            *p=i+1;
            struct Pair h={p,&z};
            {
                defer { sc_print_i64(*h.x); }
                struct Watch w={h.x};
            }
            h.x=h.y;
            arena reset a;
            sc_print_i64(*h.x);
            i=i+1;
        }
        return i;
    }
}
int main(void) { return run(3)-3; }

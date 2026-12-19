struct Cell { const int *ref; };
struct Set { struct Cell one; struct Cell many[2]; };
struct Heap { int *_Owned _Nullable first; int *_Owned _Nullable other; };
[[sc::drop(observe)]] struct Watch { const int *ref; };
void observe(struct Watch *w) { sc_print_i64(*w->ref); }
int visit(struct Heap heap, uint64_t n, uint64_t cut) {
    int x = 3;
    int y = 7;
    int *p = &x;
    struct Set h = {{&*p},{{&*p},{&*p}}};
    while (n > 0) {
        h.one.ref = &*p;
        h.many[n & 1].ref = h.one.ref;
        if (n < cut) {
            struct Cell *dst = &h.one;
            if (n == 2) { dst = &h.many[1]; }
            dst->ref = &y;
            int *_Owned _Nullable t = _Take(heap.first);
            heap.first = t;
        }
        arena A {
            int *scratch = arena_alloc(A, int);
            *scratch = *h.one.ref;
            struct Watch temp = {&*scratch};
        }
        struct Watch guard = {h.many[0].ref};
        defer { sc_print_i64(*h.one.ref); }
        n = n - 1;
        if (n == 2) { continue; }
        if (n == 1) { break; }
    }
    int a = *h.many[1].ref;
    *p = a;
    return x;
}
int main(void) { return visit((struct Heap){nullptr,nullptr},4,3); }

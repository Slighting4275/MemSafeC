struct Cell { const int *ref; };
struct Set { struct Cell one; struct Cell many[2]; };
struct Heap { int *_Owned _Nullable first; int *_Owned _Nullable other; };
[[sc::drop(observe)]] struct Watch { const int *ref; };
void observe(struct Watch *w) { sc_print_i64(*w->ref); }
int main(void) {
    int x = 1;
    int *p = &x;
    struct Watch guard = {&*p};
    *p = 9;
    return 0;
}

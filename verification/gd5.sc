[[sc::drop(show)]] struct Box { int value; };
void show(struct Box *p) { sc_print_i64(p->value); }
struct Pair { struct Box left; struct Box right; };
void consume(struct Pair v) { sc_print_i64(8); }
struct Slots { int *_Owned _Nullable a; int *_Owned _Nullable b; };
int walk(uint64_t x, uint64_t end, uint64_t cut, uint64_t stop) {
    struct Box outer = {9};
    int n = 0;
    int *p = &n;
    while (x < end) {
        struct Pair item = {{1},{2}};
        struct Slots slots = {nullptr,nullptr};
        if (x < cut) {
            int *c = &*p;
            *c = 3;
            int *_Owned _Nullable t = _Take(slots.a);
            (void)t;
            consume(item);
            if (x == 0) { item = (struct Pair){{5},{6}}; }
        }
        *p = 4;
        x = x + 1;
        if (x == stop) { break; }
        if (x == 5) { return *p; }
        if (x < cut) { continue; }
        sc_print_i64(7);
    }
    return *p;
}
int main(void) {
    walk(4,6,6,0);
    walk(0,0,1,0);
    walk(0,4,2,0);
    walk(0,4,3,1);
    return walk(0,4,0,2);
}

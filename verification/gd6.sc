[[sc::drop(show)]] struct Box { int value; };
void show(struct Box *p) { sc_print_i64(p->value); }
struct Token { struct Box payload; int *ref; };
struct Pair { struct Token left; struct Box right; };
struct Cell { int tag; int n; };
struct Root { int pad; struct Cell cell; };
void transfer(struct Token v) { *v.ref = 2; }
void sink(struct Box b) { sc_print_i64(8); }
int carry(uint64_t x, uint64_t end, uint64_t cut, uint64_t stop) {
    struct Root r = {7,{6,0}};
    int *p = &r.cell.n;
    int *c = &*p;
    struct Box owner = {9};
    arena A {
        while (x < end) {
            int *q = arena_alloc(A, int);
            *q = 4;
            *c = *q;
            if (x < cut) {
                transfer(((struct Pair){{{1},&*c},{2}}).left);
                sink(owner);
                owner = (struct Box){5};
            }
            arena reset A;
            x = x + 1;
            if (x == stop) { break; }
            if (x < cut) { continue; }
            *c = 3;
        }
        int out = *c;
        *p = out;
        return *p;
    }
}
int main(void) {
    carry(0,0,1,0);
    carry(0,4,3,2);
    return carry(0,3,1,0);
}

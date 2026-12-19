[[sc::drop(show)]] struct Box { int value; };
void show(struct Box *p) { sc_print_i64(p->value); }
struct Slot { int *_Owned _Nullable first; int *_Owned _Nullable other; };
struct Record { int tag; struct Slot pair; };
int *_Owned _Nullable extract(struct Record r, uint64_t x, uint64_t limit) {
    while (x < limit) {
        int *_Owned _Nullable local = _Take(r.pair.first);
        if (x == 1) { return local; }
        r.pair.first = local;
        x = x + 1;
    }
    return _Take(r.pair.other);
}
void forward(struct Box b, uint64_t n) {
    if (n == 0) { return; }
    forward(b,n - 1);
}
int main(void) {
    forward((struct Box){7},4);
    int *_Owned _Nullable t = extract((struct Record){3,{nullptr,nullptr}},0,3);
    return t == nullptr ? 0 : 1;
}

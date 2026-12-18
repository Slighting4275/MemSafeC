[[sc::drop(show)]] struct Box { int value; };
void show(struct Box *p) { sc_print_i64(p->value); }
struct Pair { struct Box left; struct Box right; };
void consume(struct Pair v) { sc_print_i64(8); sc_print_i64(v.left.value); }
void choose(int x, int y) {
    struct Pair a = {{1},{2}};
    struct Pair b = {{3},{4}};
    if (x < y) { consume(a); } else { consume(b); }
    sc_print_i64(9);
}
struct Slots { int *_Owned _Nullable a; int *_Owned _Nullable b; };
void empty(struct Slots s, int flag) {
    if (flag) { int *_Owned _Nullable t = _Take(s.a); (void)t; }
    else { int *_Owned _Nullable t = _Take(s.b); (void)t; }
}
int loans(int flag) {
    int x=4;
    int *p=&x;
    int y=0;
    if (flag) { int *c=&*p; y=*c; } else { y=*p; }
    *p=y;
    return *p;
}
int main(void) {
    choose(1,2);
    choose(2,1);
    empty((struct Slots){nullptr,nullptr},1);
    empty((struct Slots){nullptr,nullptr},0);
    return loans(1)+loans(0);
}

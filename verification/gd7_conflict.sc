struct Slot { int *_Owned _Nullable first; int *_Owned _Nullable other; };
struct Record { int tag; struct Slot pair; };
struct Links { const int *older; const int *latest; };
int collect(struct Record r, uint64_t x, uint64_t end, uint64_t cut) {
    int *p = &r.tag;
    struct Links h = {&*p,&*p};
    while (x < end) {
        h.older = h.latest;
        h.latest = &*p;
        arena A {
            int *scratch = arena_alloc(A, int);
            *scratch = *h.latest;
            arena reset A;
        }
        if (x < cut) {
            int *_Owned _Nullable local = _Take(r.pair.first);
            r.pair.first = local;
        }
        x = x + 1;
    }
    int a = *h.older;
    *p = 2;
    int b = *h.latest;
    *p = a;
    return b;
}
int main(void) {
    return collect((struct Record){3,{nullptr,nullptr}},0,4,3);
}

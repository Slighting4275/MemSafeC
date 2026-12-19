struct Slot { const int * _Nullable ref; const int * _Nullable sibling; };
int run(int count) {
    int x = 7;
    int y = 9;
    arena a {
        struct Slot * _Nullable first = nullptr;
        int i = 0;
        while (i < count) {
            struct Slot *current = arena_alloc(a, struct Slot);
            current->ref = &x;
            current->sibling = &y;
            if (i == 0) first = current;
            i = i + 1;
        }
        if (first != nullptr) {
            const int * _Nullable old = first->ref;
            if (old != nullptr) return *old;
        }
    }
    return 0;
}
int main(void) { return run(3) - 7; }

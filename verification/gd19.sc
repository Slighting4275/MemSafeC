struct Cell { const int *ref; const int *other; };
struct Link { struct Cell *cell; };
[[sc::drop(show)]] struct Watch { const int *ref; struct Link * _Nullable target; };
struct Box { struct Watch watch; };
const int *read_other(struct Cell *c) { return c->other; }
void copy_other(struct Cell *c) { c->ref = read_other(c); }
void show(struct Watch *w) {
    sc_print_i64(*w->ref);
    struct Link * _Nullable dest = w->target;
    if (dest != nullptr) {
        copy_other(dest->cell);
    }
}
int run(int n) {
    arena a {
        int outside = 9;
        int i = 0;
        while (i < n) {
            int *p = arena_alloc(a, int);
            *p = i + 1;
            {
                struct Cell cell = {p, &outside};
                struct Link link = {&cell};
                struct Box box = {{p, &link}};
                struct Box *dest = &box;
                dest->watch = (struct Watch){&outside, nullptr};
                sc_print_i64(*cell.ref);
            }
            arena reset a;
            i = i + 1;
        }
        return i;
    }
}
int main(void) { return run(3) - 3; }

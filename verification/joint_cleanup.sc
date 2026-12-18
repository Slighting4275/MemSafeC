[[sc::drop(show)]] struct Box { int value; };
void show(struct Box *p) { sc_print_i64(p->value); }
void observe(struct Box b) { sc_print_i64(b.value); }
void run(int stop) {
    int data[3] = {7,8,9};
    int other = 8;
    int *p = &other;
    arena A {
        defer { sc_print_i64(1); }
        for (int i = 0; i < 2; ++i) {
            struct Box x = {2};
            x = (struct Box){3};
            if (i == 0) {
                int[_Slice] s = data[0..2];
                sc_print_i64(s[0]);
                continue;
            }
            switch (i) {
                case 1: { struct Box y = {4}; }
                    [[fallthrough]];
                default: sc_print_i64(*p); break;
            }
            arena B {
                defer { sc_print_i64(6); if (stop) sc_exit(37); }
                observe((struct Box){5});
                return;
            }
        }
    }
}
int main(int argc,char **argv) { run(argc-1); return 0; }

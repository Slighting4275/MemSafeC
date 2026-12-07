[[sc::guarded_by(g_mtx)]]
static int g_counter = 0;

[[sc::requires_lock(g_mtx)]]
static int inc_counter(int delta) {
    g_counter += delta;
    return g_counter;
}

int main(void) {
    int v = inc_counter(7);
    if (v == 7) {
        return 0;
    }
    return 1;
}

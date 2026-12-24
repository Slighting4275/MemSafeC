static const int g_mtx = 0;

[[sc::guarded_by(g_mtx)]]
static int g_counter = 0;

[[sc::requires_lock(g_mtx)]]
static int inc_counter(int delta) {
    g_counter += delta;
    return g_counter;
}

[[sc::requires_lock(g_mtx)]]
static int inc_twice(int delta) {
    (void)inc_counter(delta);
    return inc_counter(delta);
}

int main(void) {
    int local = 7;
    if (local == 7) {
        return 0;
    }
    return 1;
}

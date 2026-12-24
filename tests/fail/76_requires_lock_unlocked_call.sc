// EXPECT: SC0703
static const int g_mtx = 0;

[[sc::guarded_by(g_mtx)]]
static int g_counter = 0;

[[sc::requires_lock(g_mtx)]]
static int inc_counter(int delta) {
    g_counter += delta;
    return g_counter;
}

int main(void) {
    return inc_counter(7);
}

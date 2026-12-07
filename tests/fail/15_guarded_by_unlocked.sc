// EXPECT: SC0703
[[sc::guarded_by(g_mtx)]]
static int g_secret = 42;

int main(void) {
    return g_secret;
}

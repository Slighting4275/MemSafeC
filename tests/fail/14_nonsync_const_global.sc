// EXPECT: SC0702
[[sc::cell]]
struct BadCell {
    int x;
};

static const struct BadCell g_bad = { .x = 1 };

int main(void) {
    return g_bad.x;
}

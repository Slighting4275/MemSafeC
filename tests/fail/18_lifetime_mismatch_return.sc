// EXPECT: SC0404
static const int *'a bad_pick(const int *'a a, const int *'b b) {
    (void)a;
    return b;
}

int main(void) {
    int x = 1;
    int y = 2;
    const int *p = bad_pick(&x, &y);
    return *p;
}

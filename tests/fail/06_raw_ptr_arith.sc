// EXPECT: SC0202
int main(void) {
    int x = 1;
    int *p = &x;
    int *q = p + 1;
    return *q;
}

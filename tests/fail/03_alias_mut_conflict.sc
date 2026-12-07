// EXPECT: SC0401
int main(void) {
    int x = 10;
    const int *p = &x;
    x = 20;
    return *p;
}

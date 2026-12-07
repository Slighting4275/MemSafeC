// EXPECT: SC0403
int main(void) {
    int dummy = 0;
    int *escaped = &dummy;
    arena A {
        int *p = arena_alloc(A, int);
        *p = 42;
        escaped = p;
    }
    return *escaped;
}

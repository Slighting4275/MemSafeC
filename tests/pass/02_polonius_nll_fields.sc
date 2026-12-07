struct Point {
    int x;
    int y;
};

static void add_in_place(int *dst, const int *src) {
    *dst += *src;
}

int main(void) {
    /* NLL sequential mutable borrows */
    int v = 10;
    int *p = &v;
    *p = 15;
    int *q = &v;
    *q = 20;

    /* Disjoint struct field mutable borrows */
    struct Point pt = { .x = 3, .y = 4 };
    int *px = &pt.x;
    int *py = &pt.y;
    *px = 30;
    *py = 40;

    add_in_place(&v, &pt.x);
    if (v == 50 && pt.y == 40) {
        return 0;
    }
    return 1;
}

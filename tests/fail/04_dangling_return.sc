// EXPECT: SC0402
static const int *bad_ref(void) {
    int local = 7;
    return &local;
}

int main(void) {
    const int *p = bad_ref();
    return *p;
}

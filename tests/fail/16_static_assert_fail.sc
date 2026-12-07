// EXPECT: SC0220
static_assert(sizeof(int) == 99, "impossible size");

int main(void) {
    return 0;
}

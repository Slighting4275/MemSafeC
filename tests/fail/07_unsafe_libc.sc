// EXPECT: SC0204
extern char *strcpy(char *dst, const char *src);

int main(void) {
    char a[4] = { 0, 0, 0, 0 };
    strcpy(&a[0], "hi");
    return 0;
}

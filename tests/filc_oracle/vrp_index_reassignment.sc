/* The checked slice is shorter than the backing array. */
int main(void) {
    int storage[4] = { 10, 20, 30, 40 };
    const int[_Slice] s = storage[0..2];
    for (size_t i = 0; i < s.len; ++i) {
        i = 2;
        return s[i];
    }
    return 1;
}

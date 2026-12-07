/* The loop guard observes the original length on the second iteration. */
int main(void) {
    int storage[4] = { 10, 20, 30, 40 };
    const int[_Slice] s = storage[0..3];
    for (size_t i = 0; i < s.len; ++i) {
        if (i != 1) continue;
        s = storage[0..1];
        return s[i];
    }
    return 1;
}

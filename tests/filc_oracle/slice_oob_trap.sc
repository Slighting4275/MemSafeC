#include <stddef.h>

int main(void) {
    int arr[4] = { 10, 20, 30, 40 };
    const int[_Slice] s = arr[0..3];
    size_t bad = 5;
    return s[bad];
}

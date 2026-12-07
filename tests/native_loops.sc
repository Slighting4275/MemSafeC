#include <stddef.h>
#include <stdint.h>

static int64_t checked_loop(const int[_Slice] s, size_t count, size_t index, int64_t divisor) {
    int64_t sum = 0;
    for (size_t i = 0; i < count; ++i) {
        if (count == 99) sc_print("loop entered\n");
        sum += s[index] + 30 / divisor;
    }
    return sum;
}

static void bump(int64_t *value) {
    *value += 1;
}

static int64_t aliased_loop(size_t count) {
    int64_t value = 5;
    int64_t sum = 0;
    for (size_t i = 0; i < count; ++i) {
        sum += value;
        bump(&value);
    }
    return sum + value;
}

static int64_t nested_loop(const int[_Slice] s, size_t count, int64_t factor) {
    int64_t acc = 0;
    for (size_t rep = 0; rep < count; ++rep) {
        for (size_t i = 0; i < s.len; ++i) {
            if (i == 1) continue;
            acc += (int64_t)s[i] * (factor + 2) + 1;
        }
    }
    return acc;
}

int main(int argc, char **argv) {
    (void)argv;
    int a[3] = { 7, 8, 9 };
    const int[_Slice] s = a[0..2];
    if (argc == 2) return (int)checked_loop(s, 99, 2, 1);
    if (argc == 3) return (int)checked_loop(s, 99, 0, 0);
    if (checked_loop(s, 0, 2, 0) != 0) return 1;
    if (checked_loop(s, 3, 1, 5) != 42) return 2;
    if (aliased_loop(3) != 26) return 3;
    if (nested_loop(s, 0, 3) != 0 || nested_loop(s, 3, 3) != 108) return 4;
    return 0;
}

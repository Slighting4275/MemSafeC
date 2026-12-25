#include <stddef.h>
#include <stdint.h>

/* The `]]` that closes two subscripts is not the end of an attribute list. */

typedef int Row[3];
static const size_t order[3] = { 1, 2, 0 };
static const size_t next[3] = { 2, 0, 1 };
static const int value[3] = { 10, 20, 30 };

static int check(int id, bool ok) {
    if (!ok) sc_print_i64(id);
    return ok ? 0 : 1;
}

[[nodiscard]] static int first(const int[_Slice] s, size_t[_Slice] at) { return s[at[0]]; }

int main(void) {
    int cells[3] = { 10, 20, 30 };
    size_t steps[3] = { 2, 0, 1 };
    const int[_Slice] all = cells[0..3];
    size_t[_Slice] at = steps[0..3];
    size_t grid[2][2] = { { 0, 1 }, { 1, 0 } };
    int bad = check(1, value[next[0]] == 30) + check(2, value[next[order[0]]] == 10) +
              check(3, value[next[order[order[0]]]] == 20) + check(4, value[next[order[order[order[0]]]]] == 30);
    bad += check(5, all[next[order[0]]] == 10) + check(6, value[at[order[0]]] == 10) +
           check(7, all[at[order[0]]] == 10) + check(8, all[at[at[0]]] == 20) + check(9, value[ next[ 0 ] ] == 30);
    bad += check(10, value[grid[grid[1][0]][grid[0][0]]] == 20) + check(11, all[at[1]..at[0]].len == 2) +
           check(12, first(all, at) == 30) + check(13, cells[0..next[0]][at[2]] == 20);
    cells[steps[order[1]]] = 7;
    bad += check(14, cells[1] == 7) + check(15, sizeof(int[sizeof(char[3])]) == 12) + check(16, sizeof(Row) == 12);
    [[maybe_unused]] size_t unused = steps[order[0]];
    (void)unused;
    switch (order[order[2]]) {
        case 1: bad += 0; [[fallthrough]];
        default: break;
    }
    if (bad != 0) return 1;
    sc_print("nested subscripts ok");
    return 0;
}

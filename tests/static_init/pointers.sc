#include <stddef.h>
#include <stdint.h>

/* Pointers in static storage: each must hold a real address, never null. */

struct Entry { int id; const char *name; const int *value; };

static const int one = 41;
static const int row[3] = { 1, 2, 3 };
static const char *const file_text = "file";
static const auto file_auto = "auto";
static const char *const empty = "";
static const char *const words[2] = { "first", "second" };
static const struct Entry table[2] = { { 1, "left", &one }, { 2, "right", &row[2] } };
static const int *const field = &table[1].id;

static int check(int id, bool ok) {
    if (!ok) sc_print_i64(id);
    return ok ? 0 : 1;
}

int main(void) {
    static const char *const local_text = "local";
    static const auto local_auto = "inner";
    static const int here = 6;
    static const int *const local_value = &here;
    int bad = check(1, *file_text == 'f') + check(2, *file_auto == 'a') + check(3, *empty == 0) +
              check(4, *words[0] == 'f' && *words[1] == 's') +
              check(5, *table[0].name == 'l' && *table[1].name == 'r') +
              check(6, *table[0].value == 41 && *table[1].value == 3) + check(7, *field == 2) +
              check(8, *local_text == 'l') + check(9, *local_auto == 'i') + check(10, *local_value == 6);
    if (bad != 0) return 1;
    sc_print("static pointers ok");
    return 0;
}

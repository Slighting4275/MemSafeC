#include "shared.h"

int main(void) {
    struct Pair pair = { .prefix = 11, .left = { .marker = 23 }, .right = { .marker = 41 } };
    return inspect_pair(&pair) == 82 ? 0 : 1;
}

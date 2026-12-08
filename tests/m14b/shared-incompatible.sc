#define SHARED_COUNT 3
#include "shared.h"

int inspect_pair(const struct Pair *pair) {
    return pair->left.marker;
}

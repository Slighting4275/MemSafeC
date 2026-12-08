#include "shared.h"

int inspect_pair(const struct Pair *pair) {
    return pair->prefix + pair->left.marker + pair->right.marker + MODE_READY;
}

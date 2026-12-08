#ifndef M14B_SHARED_H
#define M14B_SHARED_H

#ifndef SHARED_COUNT
#define SHARED_COUNT 2
#endif

enum Mode { MODE_READY = 7 };
struct Channel {
    int values[SHARED_COUNT];
    int marker;
};

struct Pair {
    int prefix;
    struct Channel left;
    struct Channel right;
};

int inspect_pair(const struct Pair *pair);

#endif

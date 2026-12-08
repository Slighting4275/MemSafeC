static const int[_Slice] trim(const int[_Slice] input) {
    return input[0..3];
}

struct Views combine(const int[_Slice] a, const int[_Slice] b) {
    return (struct Views){trim(a), trim(b)};
}

static void store(struct Views *out, const int[_Slice] first, const int[_Slice] second) {
    *out = combine(first, second);
}

void deliver(struct Views *out, const int[_Slice] first, const int[_Slice] second, bool replace) {
    if (replace) store(out, first, second);
}

const int[_Slice] read_second(const struct Views *views) {
    return views->second;
}

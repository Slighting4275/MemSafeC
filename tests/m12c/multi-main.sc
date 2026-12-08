struct Views {
    const int[_Slice] first;
    const int[_Slice] second;
};

struct Views combine(const int[_Slice] a, const int[_Slice] b);
void deliver(struct Views *out, const int[_Slice] first, const int[_Slice] second, bool replace);
const int[_Slice] read_second(const struct Views *views);

static const int fixed[3] = {34, 35, 36};

static const int[_Slice] retain(void) {
    int local[3] = {1, 2, 3};
    struct Views views = combine(local[0..3], fixed[0..3]);
    return read_second(&views);
}

int main(void) {
    const int[_Slice] second = retain();
    struct Views out = {second, second};
    int input[3] = {7, 8, 9};
    deliver(&out, input[0..3], second, false);
    sc_print("kept ");
    sc_print_i64(out.first[0]);
    deliver(&out, input[0..3], second, true);
    sc_print("\nstored ");
    sc_print_i64(out.first[1]);
    sc_print("\nreturned ");
    sc_print_i64(out.second[2]);
    sc_print("\n");
    return 0;
}

struct Pair {
    const int[_Slice] first;
    const int[_Slice] second;
};

struct Buffer { int values[4]; };

static const int stable[4] = {20, 21, 22, 23};

static const int[_Slice] descend(const int[_Slice] input, unsigned depth) {
    if (depth == 0) return input[1..3];
    return descend(input, depth - 1);
}

static struct Pair pair(const int[_Slice] first, const int[_Slice] second) {
    return (struct Pair){.first = first, .second = second};
}

static const int[_Slice] retain_second(const int[_Slice] stable_values) {
    int temporary[4] = {1, 2, 3, 4};
    struct Pair result = pair(temporary[0..4], stable_values);
    return result.second;
}

static void set_view(const int[_Slice] *out, const int[_Slice] input) {
    *out = input;
}

static void forward_view(const int[_Slice] *out, const int[_Slice] input) {
    set_view(out, input);
}

int main(void) {
    const int[_Slice] reduced = descend(stable[0..4], 3);
    const int[_Slice] second = retain_second(stable[0..4]);
    sc_print("recursive ");
    sc_print_i64(reduced[0] + reduced[1]);
    sc_print("\nfield ");
    sc_print_i64(second[3]);
    arena A {
        struct Buffer *buffer = arena_alloc(A, struct Buffer);
        const int[_Slice] view = buffer->values[0..4];
        arena reset A;
        buffer = arena_alloc(A, struct Buffer);
        buffer->values[0] = 42;
        forward_view(&view, buffer->values[0..4]);
        sc_print("\narena ");
        sc_print_i64(view[0]);
        arena free A;
    }
    sc_print("\n");
    return 0;
}

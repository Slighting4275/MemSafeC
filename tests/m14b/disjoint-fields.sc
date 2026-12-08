struct Samples { int left[2]; int right[2]; };

static void initialize(int[_Slice] left, int[_Slice] right) {
    left[0] = 12;
    right[0] = 30;
}

int main(void) {
    arena Scratch {
        struct Samples *samples = arena_alloc(Scratch, struct Samples);
        initialize(samples->left[0..2], samples->right[0..2]);
        if (samples->left[0] + samples->right[0] != 42) return 1;
    }
    return 0;
}

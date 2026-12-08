struct Samples { int left[2]; int right[2]; };

static void initialize(int[_Slice] left, int[_Slice] right) {
    left[0] = 12;
    right[0] = 30;
}

void initialize_unchecked(struct Samples *_Nullable samples) {
    initialize(samples->left[0..2], samples->right[0..2]);
}

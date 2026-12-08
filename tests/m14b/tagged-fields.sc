enum Channel { LEFT, RIGHT };

[[sc::tagged_by(tag)]]
struct Samples {
    enum Channel tag;
    union {
        [[sc::when(LEFT)]] int left[2];
        [[sc::when(RIGHT)]] int right[2];
    };
};

static void initialize(int[_Slice] left, int[_Slice] right) {
    left[0] = 12;
    right[0] = 30;
}

void initialize_both(struct Samples *samples) {
    initialize(samples->left[0..2], samples->right[0..2]);
}

static void touch_index(size_t *i) {
    *i = 0;
}

static void touch_slice(const int[_Slice] *s) {
    (void)s;
}

int index_borrow(const int[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) {
        touch_index(&i);
        return s[i];
    }
    return 0;
}

int slice_borrow(const int[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) {
        touch_slice(&s);
        return s[i];
    }
    return 0;
}

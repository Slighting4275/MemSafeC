static int consume_box(int *_Owned _Nullable b) {
    if (b != nullptr) {
        return *b;
    }
    return -1;
}

int main(void) {
    int *_Owned _Nullable p = nullptr;
    int *_Owned _Nullable q = p;
    return consume_box(q) == -1 ? 0 : 1;
}

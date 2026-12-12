int main(void) {
    int *_Owned _Nullable slot = nullptr;
    int *_Owned _Nullable taken = _Take(slot);
    return taken == nullptr && slot == nullptr ? 0 : 1;
}

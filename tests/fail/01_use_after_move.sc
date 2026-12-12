// EXPECT: SC0302

int main(void) {
    int *_Owned _Nullable p = nullptr;
    int *_Owned _Nullable q = p;
    int *_Owned _Nullable r = p;
    (void)q;
    (void)r;
    return 0;
}

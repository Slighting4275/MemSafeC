// EXPECT: SC0501

int main(void) {
    int *_Owned _Nullable p = nullptr;
    return *p;
}

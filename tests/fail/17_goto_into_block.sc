// EXPECT: SC0221
int main(void) {
    goto inner;
    {
        int x = 5;
inner:
        return x;
    }
}

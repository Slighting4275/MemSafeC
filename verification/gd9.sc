struct Pair { int *target; const int *value; };
[[sc::drop(commit)]] struct Job { int enabled; struct Pair data; };
void commit(struct Job *j) {
    if (j->enabled) { *j->data.target = *j->data.value; }
}
int run(int choose, int enabled) {
    int x = 3;
    int y = 5;
    int z = 7;
    {
        int *dest = &x;
        if (choose) { dest = &y; }
        struct Job task = {enabled, {dest, &z}};
    }
    return x * 10 + y;
}
int main(void) { return run(1,1); }

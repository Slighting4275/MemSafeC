int main(int count, char *args[]) {
    if (count < 2) return 2;
    return sc_strlen(args[1]) == 1 ? 0 : 3;
}

int main(void) {
    int status = 37;
    defer { sc_exit(status); }
    return 0;
}

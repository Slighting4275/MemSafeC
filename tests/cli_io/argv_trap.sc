int main(int argc, char **argv) {
    if (argc == 3) return argv[2][sc_strlen(argv[2])];
    // With one argument beyond the program name, test a signed negative index.
    int index = argc == 2 ? -1 : argc;
    return sc_strlen(argv[index]) == 0;
}

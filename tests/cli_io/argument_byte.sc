int main(int argc, char **argv) {
    if (argc != 2) return 1;
    const char *argument = argv[1];
    const char *text = argument;
    return text[0] == 'X' ? 0 : 2;
}
